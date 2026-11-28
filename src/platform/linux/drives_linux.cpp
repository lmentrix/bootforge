// SPDX-License-Identifier: MIT
// Drive enumeration on Linux via sysfs (/sys/block) and /proc/self/mountinfo.
#include <bootforge/drives.hpp>
#include <bootforge/error.hpp>

#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <dirent.h>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

namespace bf {
namespace {

std::string read_line(const std::string& file) {
    std::ifstream in(file);
    std::string s;
    std::getline(in, s);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\n' || s.back() == '\t')) s.pop_back();
    while (!s.empty() && s.front() == ' ') s.erase(s.begin());
    return s;
}

std::uint64_t read_u64(const std::string& file) {
    std::string s = read_line(file);
    return s.empty() ? 0 : std::strtoull(s.c_str(), nullptr, 10);
}

std::vector<std::string> list_dir(const std::string& dir) {
    std::vector<std::string> out;
    if (DIR* d = ::opendir(dir.c_str())) {
        while (dirent* e = ::readdir(d)) {
            std::string n = e->d_name;
            if (n != "." && n != "..") out.push_back(n);
        }
        ::closedir(d);
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::string real_path(const std::string& p) {
    char buf[PATH_MAX];
    return ::realpath(p.c_str(), buf) ? std::string(buf) : std::string();
}

/// Unescapes the octal escapes (\040 etc.) used in /proc mount tables.
std::string unescape(const std::string& s) {
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 3 < s.size()) {
            int v = (s[i + 1] - '0') * 64 + (s[i + 2] - '0') * 8 + (s[i + 3] - '0');
            out += static_cast<char>(v);
            i += 3;
        } else {
            out += s[i];
        }
    }
    return out;
}

/// "major:minor" -> list of mount points.
std::multimap<std::string, std::string> mounts_by_devnum() {
    std::multimap<std::string, std::string> out;
    std::ifstream in("/proc/self/mountinfo");
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ls(line);
        std::string id, parent, devnum, root, mountpoint;
        ls >> id >> parent >> devnum >> root >> mountpoint;
        out.emplace(devnum, unescape(mountpoint));
    }
    return out;
}

std::set<std::string> swap_devices() {
    std::set<std::string> out;
    std::ifstream in("/proc/swaps");
    std::string line;
    std::getline(in, line);  // header
    while (std::getline(in, line)) {
        std::istringstream ls(line);
        std::string dev;
        ls >> dev;
        out.insert(real_path(dev));
    }
    return out;
}

bool is_system_mountpoint(const std::string& mp) {
    static const char* sys[] = {"/", "/boot", "/boot/efi", "/efi", "/usr", "/var", "/home", "/nix", "/opt", "/srv"};
    for (const char* s : sys)
        if (mp == s) return true;
    return false;
}

BusType detect_bus(const std::string& sysdir, const std::string& name) {
    std::string rp = real_path(sysdir);
    if (rp.find("/usb") != std::string::npos) return BusType::Usb;
    if (name.rfind("nvme", 0) == 0) return BusType::Nvme;
    if (name.rfind("mmcblk", 0) == 0) return BusType::Mmc;
    if (rp.find("/virtual/") != std::string::npos || name.rfind("loop", 0) == 0) return BusType::Virtual;
    if (rp.find("/ata") != std::string::npos) return BusType::Sata;
    if (rp.find("/virtio") != std::string::npos) return BusType::Virtual;
    if (name.rfind("sd", 0) == 0) return BusType::Scsi;
    return BusType::Unknown;
}

bool skip_name(const std::string& n) {
    static const char* prefixes[] = {"ram", "zram", "dm-", "md", "sr", "fd", "nbd", "zd"};
    for (const char* p : prefixes)
        if (n.rfind(p, 0) == 0) return true;
    return false;
}

std::optional<DriveInfo> describe(const std::string& name,
                                  const std::multimap<std::string, std::string>& mounts,
                                  const std::set<std::string>& swaps) {
    const std::string sys = "/sys/block/" + name;
    DriveInfo d;
    d.name = name;
    d.path = "/dev/" + name;
    d.size = read_u64(sys + "/size") * 512;  // sysfs always counts 512-byte units
    if (name.rfind("loop", 0) == 0 && d.size == 0) return std::nullopt;  // unattached loop
    std::uint64_t lbs = read_u64(sys + "/queue/logical_block_size");
    d.sector_size = lbs ? static_cast<std::uint32_t>(lbs) : 512;
    d.vendor = read_line(sys + "/device/vendor");
    d.model = read_line(sys + "/device/model");
    if (d.model.empty()) d.model = read_line(sys + "/device/name");  // mmc
    d.bus = detect_bus(sys, name);
    d.read_only = read_u64(sys + "/ro") != 0;
    bool removable_flag = read_u64(sys + "/removable") != 0;
    d.removable = removable_flag || d.bus == BusType::Usb || d.bus == BusType::Mmc;

    // The disk itself and all of its partitions.
    std::vector<std::string> nodes{name};
    for (const auto& e : list_dir(sys))
        if (e.rfind(name, 0) == 0 && e != name) nodes.push_back(e);

    for (const auto& node : nodes) {
        std::string devnum = read_line((node == name ? sys : sys + "/" + node) + "/dev");
        auto range = mounts.equal_range(devnum);
        for (auto it = range.first; it != range.second; ++it) {
            d.mountpoints.push_back(it->second);
            if (is_system_mountpoint(it->second)) d.system = true;
        }
        if (swaps.count(real_path("/dev/" + node))) {
            d.mountpoints.push_back("[SWAP]");
            d.system = true;
        }
        // Partitions that are LVM / RAID / LUKS members ("holders") of a system device.
        for (const auto& holder : list_dir((node == name ? sys : sys + "/" + node) + "/holders")) {
            std::string hdev = read_line("/sys/block/" + holder + "/dev");
            auto hr = mounts.equal_range(hdev);
            for (auto it = hr.first; it != hr.second; ++it) {
                d.mountpoints.push_back(it->second);
                if (is_system_mountpoint(it->second)) d.system = true;
            }
            d.removable = d.removable && d.bus == BusType::Usb;
        }
    }
    std::sort(d.mountpoints.begin(), d.mountpoints.end());
    d.mountpoints.erase(std::unique(d.mountpoints.begin(), d.mountpoints.end()), d.mountpoints.end());
    return d;
}

} // namespace

std::vector<DriveInfo> list_drives(bool include_all) {
    auto mounts = mounts_by_devnum();
    auto swaps = swap_devices();
    std::vector<DriveInfo> out;
    for (const auto& name : list_dir("/sys/block")) {
        if (skip_name(name)) continue;
        auto d = describe(name, mounts, swaps);
        if (!d) continue;
        if (!include_all && (!d->removable || d->bus == BusType::Virtual)) continue;
        out.push_back(std::move(*d));
    }
    return out;
}

std::optional<DriveInfo> find_drive(const std::string& path) {
    std::string rp = real_path(path);
    if (rp.empty()) return std::nullopt;
    struct stat st {};
    if (::stat(rp.c_str(), &st) != 0 || !S_ISBLK(st.st_mode)) return std::nullopt;
    std::string sysdev = "/sys/dev/block/" + std::to_string(major(st.st_rdev)) + ":" + std::to_string(minor(st.st_rdev));
    std::string sysreal = real_path(sysdev);
    if (sysreal.empty()) return std::nullopt;
    std::string name = sysreal.substr(sysreal.rfind('/') + 1);
    // Partitions are not whole drives.
    if (::access((sysreal + "/partition").c_str(), F_OK) == 0) return std::nullopt;
    auto d = describe(name, mounts_by_devnum(), swap_devices());
    if (d) d->path = path;
    return d;
}

void unmount_drive(const DriveInfo& drive) {
    for (auto it = drive.mountpoints.rbegin(); it != drive.mountpoints.rend(); ++it) {
        if (*it == "[SWAP]") throw Error("refusing to disable swap on " + drive.path);
        if (::umount2(it->c_str(), 0) != 0 && errno != EINVAL && errno != ENOENT)
            throw SystemError("cannot unmount " + *it, errno);
    }
    ::sync();
}

} // namespace bf
