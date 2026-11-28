// SPDX-License-Identifier: MIT
// Drive enumeration on macOS via the DiskArbitration framework.
#include <bootforge/drives.hpp>
#include <bootforge/error.hpp>

#include <CoreFoundation/CoreFoundation.h>
#include <DiskArbitration/DiskArbitration.h>

#include <algorithm>
#include <cctype>
#include <dirent.h>
#include <sys/mount.h>
#include <sys/param.h>
#include <sys/wait.h>
#include <spawn.h>
#include <unistd.h>

extern char** environ;

namespace bf {
namespace {

template <typename T>
struct CfRef {
    T ref = nullptr;
    explicit CfRef(T r) : ref(r) {}
    ~CfRef() { if (ref) CFRelease(ref); }
    CfRef(const CfRef&) = delete;
    CfRef& operator=(const CfRef&) = delete;
    explicit operator bool() const { return ref != nullptr; }
};

std::string cf_string(CFDictionaryRef dict, CFStringRef key) {
    auto v = static_cast<CFStringRef>(CFDictionaryGetValue(dict, key));
    if (!v || CFGetTypeID(v) != CFStringGetTypeID()) return {};
    char buf[512];
    if (!CFStringGetCString(v, buf, sizeof buf, kCFStringEncodingUTF8)) return {};
    std::string s = buf;
    while (!s.empty() && s.back() == ' ') s.pop_back();
    while (!s.empty() && s.front() == ' ') s.erase(s.begin());
    return s;
}

bool cf_bool(CFDictionaryRef dict, CFStringRef key, bool fallback = false) {
    auto v = static_cast<CFBooleanRef>(CFDictionaryGetValue(dict, key));
    if (!v || CFGetTypeID(v) != CFBooleanGetTypeID()) return fallback;
    return CFBooleanGetValue(v);
}

std::uint64_t cf_u64(CFDictionaryRef dict, CFStringRef key) {
    auto v = static_cast<CFNumberRef>(CFDictionaryGetValue(dict, key));
    long long n = 0;
    if (v && CFGetTypeID(v) == CFNumberGetTypeID()) CFNumberGetValue(v, kCFNumberLongLongType, &n);
    return static_cast<std::uint64_t>(n);
}

bool is_whole_disk_name(const std::string& n) {
    if (n.rfind("disk", 0) != 0 || n.size() == 4) return false;
    return std::all_of(n.begin() + 4, n.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)); });
}

std::optional<DriveInfo> describe(DASessionRef session, const std::string& bsd) {
    CfRef<DADiskRef> disk(DADiskCreateFromBSDName(kCFAllocatorDefault, session, bsd.c_str()));
    if (!disk) return std::nullopt;
    CfRef<CFDictionaryRef> desc(DADiskCopyDescription(disk.ref));
    if (!desc) return std::nullopt;

    DriveInfo d;
    d.name = bsd;
    d.path = "/dev/" + bsd;
    d.size = cf_u64(desc.ref, kDADiskDescriptionMediaSizeKey);
    d.sector_size = static_cast<std::uint32_t>(cf_u64(desc.ref, kDADiskDescriptionMediaBlockSizeKey));
    if (!d.sector_size) d.sector_size = 512;
    d.vendor = cf_string(desc.ref, kDADiskDescriptionDeviceVendorKey);
    d.model = cf_string(desc.ref, kDADiskDescriptionDeviceModelKey);
    std::string proto = cf_string(desc.ref, kDADiskDescriptionDeviceProtocolKey);
    if (proto == "USB") d.bus = BusType::Usb;
    else if (proto == "SATA") d.bus = BusType::Sata;
    else if (proto == "PCI-Express" || proto == "Apple Fabric") d.bus = BusType::Nvme;
    else if (proto == "Secure Digital") d.bus = BusType::Mmc;
    else if (proto == "Virtual Interface" || proto == "Disk Image") d.bus = BusType::Virtual;
    bool internal = cf_bool(desc.ref, kDADiskDescriptionDeviceInternalKey, true);
    bool removable = cf_bool(desc.ref, kDADiskDescriptionMediaRemovableKey) ||
                     cf_bool(desc.ref, kDADiskDescriptionMediaEjectableKey);
    d.removable = removable || !internal || d.bus == BusType::Usb;
    d.read_only = !cf_bool(desc.ref, kDADiskDescriptionMediaWritableKey, true);
    d.system = internal && !removable && d.bus != BusType::Usb;

    // Mount points of the disk's slices (disk4s1, disk4s2, ...).
    struct statfs* mnts = nullptr;
    int n = getmntinfo(&mnts, MNT_NOWAIT);
    const std::string prefix = "/dev/" + bsd;
    for (int i = 0; i < n; ++i) {
        std::string from = mnts[i].f_mntfromname;
        if (from == prefix || from.rfind(prefix + "s", 0) == 0) {
            d.mountpoints.push_back(mnts[i].f_mntonname);
            if (std::string(mnts[i].f_mntonname) == "/") d.system = true;
        }
    }
    return d;
}

} // namespace

std::vector<DriveInfo> list_drives(bool include_all) {
    std::vector<DriveInfo> out;
    CfRef<DASessionRef> session(DASessionCreate(kCFAllocatorDefault));
    if (!session) return out;

    std::vector<std::string> names;
    if (DIR* dir = opendir("/dev")) {
        while (dirent* e = readdir(dir))
            if (is_whole_disk_name(e->d_name)) names.push_back(e->d_name);
        closedir(dir);
    }
    std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) {
        return std::stoi(a.substr(4)) < std::stoi(b.substr(4));
    });
    for (const auto& name : names) {
        auto d = describe(session.ref, name);
        if (!d) continue;
        if (!include_all && (!d->removable || d->bus == BusType::Virtual)) continue;
        out.push_back(std::move(*d));
    }
    return out;
}

std::optional<DriveInfo> find_drive(const std::string& path) {
    std::string name = path;
    if (name.rfind("/dev/", 0) == 0) name = name.substr(5);
    if (name.rfind("rdisk", 0) == 0) name = name.substr(1);  // raw node -> buffered name
    if (!is_whole_disk_name(name)) return std::nullopt;
    CfRef<DASessionRef> session(DASessionCreate(kCFAllocatorDefault));
    if (!session) return std::nullopt;
    auto d = describe(session.ref, name);
    if (d) d->path = path;
    return d;
}

void unmount_drive(const DriveInfo& drive) {
    std::string name = drive.name;
    std::string target = "/dev/" + name;
    const char* argv[] = {"/usr/sbin/diskutil", "unmountDisk", target.c_str(), nullptr};
    pid_t pid = 0;
    if (posix_spawn(&pid, argv[0], nullptr, nullptr, const_cast<char**>(argv), environ) != 0)
        throw Error("cannot run diskutil to unmount " + target);
    int status = 0;
    waitpid(pid, &status, 0);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
        throw Error("diskutil unmountDisk " + target + " failed");
}

} // namespace bf
