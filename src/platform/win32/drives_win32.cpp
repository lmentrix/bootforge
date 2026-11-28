// SPDX-License-Identifier: MIT
// Drive enumeration on Windows via IOCTL_STORAGE_QUERY_PROPERTY.
#include "win32_util.hpp"

#include <bootforge/drives.hpp>
#include <bootforge/error.hpp>

#include <algorithm>

namespace bf {
namespace {

using win32::Handle;

BusType map_bus(STORAGE_BUS_TYPE t) {
    switch (t) {
    case BusTypeUsb: return BusType::Usb;
    case BusTypeSata:
    case BusTypeAta: return BusType::Sata;
    case BusTypeNvme: return BusType::Nvme;
    case BusTypeSd:
    case BusTypeMmc: return BusType::Mmc;
    case BusTypeScsi:
    case BusTypeSas:
    case BusTypeRAID: return BusType::Scsi;
    case BusTypeVirtual:
    case BusTypeFileBackedVirtual: return BusType::Virtual;
    default: return BusType::Unknown;
    }
}

std::string trimmed(const char* base, DWORD offset, DWORD limit) {
    if (!offset || offset >= limit) return {};
    std::string s(base + offset);
    while (!s.empty() && s.back() == ' ') s.pop_back();
    while (!s.empty() && s.front() == ' ') s.erase(s.begin());
    return s;
}

/// Disk numbers that hold the Windows directory or the page file volume.
std::vector<DWORD> system_disks(const std::vector<win32::VolumeInfo>& volumes) {
    std::vector<DWORD> out;
    wchar_t windir[MAX_PATH];
    if (!GetSystemWindowsDirectoryW(windir, MAX_PATH)) return out;
    wchar_t root[] = {windir[0], L':', L'\\', 0};
    wchar_t guid[MAX_PATH];
    if (!GetVolumeNameForVolumeMountPointW(root, guid, MAX_PATH)) return out;
    for (const auto& v : volumes)
        if (_wcsicmp(v.guid_path.c_str(), guid) == 0) out.insert(out.end(), v.disks.begin(), v.disks.end());
    return out;
}

std::optional<DriveInfo> describe(DWORD index, const std::vector<win32::VolumeInfo>& volumes,
                                  const std::vector<DWORD>& sys) {
    std::string path = "\\\\.\\PhysicalDrive" + std::to_string(index);
    std::wstring wpath = win32::widen(path);
    Handle h(CreateFileW(wpath.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr));
    if (!h.valid()) return std::nullopt;

    DriveInfo d;
    d.path = path;
    d.name = "PhysicalDrive" + std::to_string(index);

    STORAGE_PROPERTY_QUERY q{};
    q.PropertyId = StorageDeviceProperty;
    q.QueryType = PropertyStandardQuery;
    alignas(8) char buf[2048] = {};
    DWORD bytes = 0;
    if (DeviceIoControl(h.get(), IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, buf, sizeof buf, &bytes, nullptr)) {
        auto* desc = reinterpret_cast<STORAGE_DEVICE_DESCRIPTOR*>(buf);
        d.vendor = trimmed(buf, desc->VendorIdOffset, bytes);
        d.model = trimmed(buf, desc->ProductIdOffset, bytes);
        d.bus = map_bus(desc->BusType);
        d.removable = desc->RemovableMedia || d.bus == BusType::Usb || d.bus == BusType::Mmc;
    }

    DISK_GEOMETRY_EX geo{};
    if (DeviceIoControl(h.get(), IOCTL_DISK_GET_DRIVE_GEOMETRY_EX, nullptr, 0, &geo, sizeof geo, &bytes, nullptr)) {
        d.size = static_cast<std::uint64_t>(geo.DiskSize.QuadPart);
        d.sector_size = geo.Geometry.BytesPerSector ? geo.Geometry.BytesPerSector : 512;
    }
    if (!DeviceIoControl(h.get(), IOCTL_DISK_IS_WRITABLE, nullptr, 0, nullptr, 0, &bytes, nullptr) &&
        GetLastError() == ERROR_WRITE_PROTECT)
        d.read_only = true;

    for (const auto& v : volumes)
        if (std::find(v.disks.begin(), v.disks.end(), index) != v.disks.end())
            d.mountpoints.insert(d.mountpoints.end(), v.mountpoints.begin(), v.mountpoints.end());
    d.system = std::find(sys.begin(), sys.end(), index) != sys.end();
    return d;
}

} // namespace

std::vector<DriveInfo> list_drives(bool include_all) {
    auto volumes = win32::enumerate_volumes();
    auto sys = system_disks(volumes);
    std::vector<DriveInfo> out;
    for (DWORD i = 0; i < 64; ++i) {
        auto d = describe(i, volumes, sys);
        if (!d) continue;
        if (!include_all && (!d->removable || d->bus == BusType::Virtual)) continue;
        out.push_back(std::move(*d));
    }
    return out;
}

std::optional<DriveInfo> find_drive(const std::string& path) {
    long n = win32::physical_drive_number(path);
    if (n < 0) return std::nullopt;
    auto volumes = win32::enumerate_volumes();
    return describe(static_cast<DWORD>(n), volumes, system_disks(volumes));
}

void unmount_drive(const DriveInfo&) {
    // Volumes are locked and dismounted automatically (and kept locked) when
    // the drive is opened for writing; see block_device_win32.cpp.
}

} // namespace bf
