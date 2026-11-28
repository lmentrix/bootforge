// SPDX-License-Identifier: MIT
// BlockDevice for Linux, macOS and other POSIX systems.
#include <bootforge/block_device.hpp>
#include <bootforge/error.hpp>

#include <cerrno>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

#if defined(__linux__)
#include <linux/fs.h>
#elif defined(__APPLE__)
#include <sys/disk.h>
#endif

namespace bf {
namespace {

class PosixDevice final : public BlockDevice {
public:
    PosixDevice(std::string path, int fd, std::uint64_t size, std::uint32_t sector, bool device)
        : path_(std::move(path)), fd_(fd), size_(size), sector_(sector), device_(device) {}
    ~PosixDevice() override {
        if (fd_ >= 0) ::close(fd_);
    }

    const std::string& path() const override { return path_; }
    std::uint64_t size() const override { return size_; }
    std::uint32_t sector_size() const override { return sector_; }
    bool is_device() const override { return device_; }

    void read_at(std::uint64_t offset, void* buffer, std::size_t size) override {
        auto* p = static_cast<std::uint8_t*>(buffer);
        while (size) {
            ssize_t n = ::pread(fd_, p, size, static_cast<off_t>(offset));
            if (n < 0) {
                if (errno == EINTR) continue;
                throw SystemError("read failed on " + path_ + " at offset " + std::to_string(offset), errno);
            }
            if (n == 0) throw Error("unexpected end of " + path_ + " at offset " + std::to_string(offset));
            p += n; offset += static_cast<std::uint64_t>(n); size -= static_cast<std::size_t>(n);
        }
    }

    void write_at(std::uint64_t offset, const void* buffer, std::size_t size) override {
        const auto* p = static_cast<const std::uint8_t*>(buffer);
        while (size) {
            ssize_t n = ::pwrite(fd_, p, size, static_cast<off_t>(offset));
            if (n < 0) {
                if (errno == EINTR) continue;
                throw SystemError("write failed on " + path_ + " at offset " + std::to_string(offset), errno);
            }
            if (n == 0) throw Error("device full: " + path_ + " at offset " + std::to_string(offset));
            p += n; offset += static_cast<std::uint64_t>(n); size -= static_cast<std::size_t>(n);
        }
        if (!device_ && offset > size_) size_ = offset;
    }

    void sync() override {
#if defined(__APPLE__)
        // fsync() on macOS does not flush the drive's cache; F_FULLFSYNC does.
        if (::fcntl(fd_, F_FULLFSYNC) == 0) return;
#endif
        if (::fsync(fd_) != 0 && errno != EINVAL) throw SystemError("fsync failed on " + path_, errno);
    }

    void drop_caches() override {
#if defined(__linux__)
        if (device_) ::ioctl(fd_, BLKFLSBUF, 0);
        ::posix_fadvise(fd_, 0, 0, POSIX_FADV_DONTNEED);
#elif defined(__APPLE__)
        ::fcntl(fd_, F_NOCACHE, 1);
#endif
    }

    void reread_partitions() override {
#if defined(__linux__)
        if (device_) {
            // EBUSY is expected if something grabbed a partition meanwhile; ignore.
            for (int attempt = 0; attempt < 5; ++attempt) {
                if (::ioctl(fd_, BLKRRPART) == 0 || errno != EBUSY) break;
                ::usleep(200 * 1000);
            }
        }
#endif
    }

private:
    std::string path_;
    int fd_;
    std::uint64_t size_;
    std::uint32_t sector_;
    bool device_;
};

} // namespace

std::unique_ptr<BlockDevice> BlockDevice::open(const std::string& path, const OpenOptions& options) {
    struct stat st {};
    bool exists = ::stat(path.c_str(), &st) == 0;
    bool device = exists && (S_ISBLK(st.st_mode) || S_ISCHR(st.st_mode));

    int flags = (options.write ? O_RDWR : O_RDONLY) | O_CLOEXEC;
    if (!device && options.create && options.write) flags |= O_CREAT;
#if defined(__linux__)
    // On Linux, O_EXCL on a block device fails with EBUSY if any partition is mounted.
    if (device && options.exclusive && options.write) flags |= O_EXCL;
#endif
    int fd = ::open(path.c_str(), flags, 0644);
    if (fd < 0) {
        int err = errno;
        if (err == EBUSY)
            throw Error(path + " is busy (a partition is probably mounted) — unmount it first or use --unmount");
        if (err == EACCES || err == EPERM)
            throw SystemError("cannot open " + path + " (are you root?)", err);
        throw SystemError("cannot open " + path, err);
    }

    std::uint64_t size = 0;
    std::uint32_t sector = 512;
    if (device) {
#if defined(__linux__)
        if (::ioctl(fd, BLKGETSIZE64, &size) != 0) {
            int err = errno; ::close(fd);
            throw SystemError("cannot query size of " + path, err);
        }
        int ss = 0;
        if (::ioctl(fd, BLKSSZGET, &ss) == 0 && ss > 0) sector = static_cast<std::uint32_t>(ss);
#elif defined(__APPLE__)
        std::uint32_t bs = 0;
        std::uint64_t count = 0;
        if (::ioctl(fd, DKIOCGETBLOCKSIZE, &bs) != 0 || ::ioctl(fd, DKIOCGETBLOCKCOUNT, &count) != 0) {
            int err = errno; ::close(fd);
            throw SystemError("cannot query size of " + path, err);
        }
        sector = bs ? bs : 512;
        size = count * sector;
#else
        off_t end = ::lseek(fd, 0, SEEK_END);
        if (end < 0) { int err = errno; ::close(fd); throw SystemError("cannot query size of " + path, err); }
        size = static_cast<std::uint64_t>(end);
#endif
    } else {
        struct stat fst {};
        if (::fstat(fd, &fst) != 0) { int err = errno; ::close(fd); throw SystemError("cannot stat " + path, err); }
        size = static_cast<std::uint64_t>(fst.st_size);
        if (options.write && options.create_size > size) {
            if (::ftruncate(fd, static_cast<off_t>(options.create_size)) != 0) {
                int err = errno; ::close(fd);
                throw SystemError("cannot resize " + path, err);
            }
            size = options.create_size;
        }
    }
    return std::make_unique<PosixDevice>(path, fd, size, sector, device);
}

} // namespace bf
