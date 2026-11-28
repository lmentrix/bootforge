// SPDX-License-Identifier: MIT
// BlockDevice for Windows: \\.\PhysicalDriveN and regular files.
#include "win32_util.hpp"

#include <bootforge/block_device.hpp>
#include <bootforge/error.hpp>
#include <bootforge/util.hpp>

#include <algorithm>

namespace bf {
namespace {

using win32::Handle;

class Win32Device final : public BlockDevice {
public:
    Win32Device(std::string path, Handle h, std::uint64_t size, std::uint32_t sector, bool device,
                std::vector<Handle> locked)
        : path_(std::move(path)), h_(std::move(h)), size_(size), sector_(sector), device_(device),
          locked_volumes_(std::move(locked)) {}

    const std::string& path() const override { return path_; }
    std::uint64_t size() const override { return size_; }
    std::uint32_t sector_size() const override { return sector_; }
    bool is_device() const override { return device_; }

    void read_at(std::uint64_t offset, void* buffer, std::size_t size) override {
        if (device_ && !aligned(offset, buffer, size)) {
            // Raw disk I/O must be sector-aligned: bounce through an aligned buffer.
            std::uint64_t start = offset / sector_ * sector_;
            std::uint64_t end = round_up(offset + size, sector_);
            AlignedBuffer tmp(static_cast<std::size_t>(end - start), 4096);
            raw_read(start, tmp.data(), tmp.size());
            std::memcpy(buffer, tmp.data() + (offset - start), size);
            return;
        }
        raw_read(offset, buffer, size);
    }

    void write_at(std::uint64_t offset, const void* buffer, std::size_t size) override {
        if (device_ && !aligned(offset, buffer, size)) {
            std::uint64_t start = offset / sector_ * sector_;
            std::uint64_t end = round_up(offset + size, sector_);
            AlignedBuffer tmp(static_cast<std::size_t>(end - start), 4096);
            raw_read(start, tmp.data(), tmp.size());  // read-modify-write
            std::memcpy(tmp.data() + (offset - start), buffer, size);
            raw_write(start, tmp.data(), tmp.size());
            return;
        }
        raw_write(offset, buffer, size);
        if (!device_ && offset + size > size_) size_ = offset + size;
    }

    void sync() override {
        if (!FlushFileBuffers(h_.get()) && GetLastError() != ERROR_INVALID_FUNCTION)
            throw SystemError("flush failed on " + path_, static_cast<int>(GetLastError()));
    }

    void reread_partitions() override {
        if (!device_) return;
        DWORD bytes = 0;
        DeviceIoControl(h_.get(), IOCTL_DISK_UPDATE_PROPERTIES, nullptr, 0, nullptr, 0, &bytes, nullptr);
    }

private:
    bool aligned(std::uint64_t offset, const void* buffer, std::size_t size) const {
        return offset % sector_ == 0 && size % sector_ == 0 &&
               reinterpret_cast<std::uintptr_t>(buffer) % 512 == 0;
    }

    void raw_read(std::uint64_t offset, void* buffer, std::size_t size) {
        auto* p = static_cast<std::uint8_t*>(buffer);
        while (size) {
            DWORD chunk = static_cast<DWORD>(std::min<std::size_t>(size, 1u << 30));
            OVERLAPPED ov{};
            ov.Offset = static_cast<DWORD>(offset);
            ov.OffsetHigh = static_cast<DWORD>(offset >> 32);
            DWORD got = 0;
            if (!ReadFile(h_.get(), p, chunk, &got, &ov))
                throw SystemError("read failed on " + path_ + " at offset " + std::to_string(offset),
                                  static_cast<int>(GetLastError()));
            if (got == 0) throw Error("unexpected end of " + path_ + " at offset " + std::to_string(offset));
            p += got; offset += got; size -= got;
        }
    }

    void raw_write(std::uint64_t offset, const void* buffer, std::size_t size) {
        const auto* p = static_cast<const std::uint8_t*>(buffer);
        while (size) {
            DWORD chunk = static_cast<DWORD>(std::min<std::size_t>(size, 1u << 30));
            OVERLAPPED ov{};
            ov.Offset = static_cast<DWORD>(offset);
            ov.OffsetHigh = static_cast<DWORD>(offset >> 32);
            DWORD put = 0;
            if (!WriteFile(h_.get(), p, chunk, &put, &ov))
                throw SystemError("write failed on " + path_ + " at offset " + std::to_string(offset),
                                  static_cast<int>(GetLastError()));
            if (put == 0) throw Error("device full: " + path_);
            p += put; offset += put; size -= put;
        }
    }

    std::string path_;
    Handle h_;
    std::uint64_t size_;
    std::uint32_t sector_;
    bool device_;
    std::vector<Handle> locked_volumes_;  // kept locked & dismounted while we own the disk
};

/// Locks and dismounts every volume that lives on physical drive `disk`.
std::vector<Handle> lock_volumes(DWORD disk) {
    std::vector<Handle> locked;
    for (const auto& v : win32::enumerate_volumes()) {
        if (std::find(v.disks.begin(), v.disks.end(), disk) == v.disks.end()) continue;
        std::wstring p = v.guid_path;
        if (!p.empty() && p.back() == L'\\') p.pop_back();
        Handle h(CreateFileW(p.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                             nullptr, OPEN_EXISTING, 0, nullptr));
        if (!h.valid()) throw SystemError("cannot open volume on disk " + std::to_string(disk),
                                          static_cast<int>(GetLastError()));
        DWORD bytes = 0;
        bool ok = false;
        for (int attempt = 0; attempt < 20 && !ok; ++attempt) {
            ok = DeviceIoControl(h.get(), FSCTL_LOCK_VOLUME, nullptr, 0, nullptr, 0, &bytes, nullptr);
            if (!ok) Sleep(100);
        }
        if (!ok) {
            std::string mp = v.mountpoints.empty() ? win32::narrow(v.guid_path) : v.mountpoints.front();
            throw Error("cannot lock volume " + mp + " — close any programs (Explorer windows, antivirus) using it");
        }
        DeviceIoControl(h.get(), FSCTL_DISMOUNT_VOLUME, nullptr, 0, nullptr, 0, &bytes, nullptr);
        locked.push_back(std::move(h));
    }
    return locked;
}

} // namespace

std::unique_ptr<BlockDevice> BlockDevice::open(const std::string& path, const OpenOptions& options) {
    bool device = path.rfind("\\\\.\\", 0) == 0 || path.rfind("//./", 0) == 0;
    std::wstring wpath = win32::widen(path);

    std::vector<Handle> locked;
    long disk = win32::physical_drive_number(path);
    if (device && options.write && options.exclusive && disk >= 0)
        locked = lock_volumes(static_cast<DWORD>(disk));

    DWORD access = GENERIC_READ | (options.write ? GENERIC_WRITE : 0);
    DWORD disposition = (!device && options.create && options.write) ? OPEN_ALWAYS : OPEN_EXISTING;
    DWORD flags = device && options.write ? (FILE_FLAG_NO_BUFFERING | FILE_FLAG_WRITE_THROUGH) : FILE_ATTRIBUTE_NORMAL;
    Handle h(CreateFileW(wpath.c_str(), access, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, disposition, flags, nullptr));
    if (!h.valid()) {
        DWORD err = GetLastError();
        if (err == ERROR_ACCESS_DENIED)
            throw SystemError("cannot open " + path + " (run from an elevated / Administrator prompt)", static_cast<int>(err));
        throw SystemError("cannot open " + path, static_cast<int>(err));
    }

    std::uint64_t size = 0;
    std::uint32_t sector = 512;
    DWORD bytes = 0;
    if (device) {
        DeviceIoControl(h.get(), FSCTL_ALLOW_EXTENDED_DASD_IO, nullptr, 0, nullptr, 0, &bytes, nullptr);
        GET_LENGTH_INFORMATION li{};
        if (!DeviceIoControl(h.get(), IOCTL_DISK_GET_LENGTH_INFO, nullptr, 0, &li, sizeof li, &bytes, nullptr))
            throw SystemError("cannot query size of " + path, static_cast<int>(GetLastError()));
        size = static_cast<std::uint64_t>(li.Length.QuadPart);
        DISK_GEOMETRY_EX geo{};
        if (DeviceIoControl(h.get(), IOCTL_DISK_GET_DRIVE_GEOMETRY_EX, nullptr, 0, &geo, sizeof geo, &bytes, nullptr) &&
            geo.Geometry.BytesPerSector)
            sector = geo.Geometry.BytesPerSector;
    } else {
        LARGE_INTEGER sz{};
        GetFileSizeEx(h.get(), &sz);
        size = static_cast<std::uint64_t>(sz.QuadPart);
        if (options.write && options.create_size > size) {
            LARGE_INTEGER target{};
            target.QuadPart = static_cast<LONGLONG>(options.create_size);
            if (!SetFilePointerEx(h.get(), target, nullptr, FILE_BEGIN) || !SetEndOfFile(h.get()))
                throw SystemError("cannot resize " + path, static_cast<int>(GetLastError()));
            size = options.create_size;
        }
    }
    return std::make_unique<Win32Device>(path, std::move(h), size, sector, device, std::move(locked));
}

} // namespace bf
