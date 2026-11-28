// SPDX-License-Identifier: MIT
// Guard rails in front of every destructive command.
#include "cli.hpp"

#include <algorithm>
#include <sys/types.h>
#include <sys/stat.h>

namespace bf::cli {
namespace {

bool path_exists(const std::string& p) {
    struct stat st {};
    return ::stat(p.c_str(), &st) == 0;
}

std::string join(const std::vector<std::string>& v, const std::string& sep) {
    std::string out;
    for (const auto& s : v) {
        if (!out.empty()) out += sep;
        out += s;
    }
    return out;
}

} // namespace

bool authorize_target(const std::string& path, const std::string& action, const TargetPolicy& policy) {
    auto drive = find_drive(path);

    if (!drive) {
        // Not a recognised whole drive: either an image file (fine) or some
        // device we cannot identify (refuse unless forced).
        bool device = false;
        if (path_exists(path)) {
            try {
                device = BlockDevice::open(path)->is_device();
            } catch (const Error&) {
                device = path.rfind("/dev/", 0) == 0 || path.rfind("\\\\.\\", 0) == 0;
            }
        } else if (path.rfind("/dev/", 0) == 0 || path.rfind("\\\\.\\", 0) == 0) {
            throw Error(path + " does not exist — run `bootforge list` to see available drives");
        }
        if (device && !policy.force)
            throw Error(path + " is a device BootForge cannot identify as a whole drive (a partition?) — "
                               "pass --force if you really mean it");
        if (!device) {
            info(fmt::format("Target {} is a regular file (image mode)", bold(path)));
            struct stat st {};
            // A new or empty file holds nothing to lose; anything else is confirmed.
            if (::stat(path.c_str(), &st) != 0 || st.st_size == 0) return true;
        } else {
            warn(fmt::format("Proceeding on unidentified device {} because of --force", path));
        }
    } else {
        const DriveInfo& d = *drive;
        if (!Terminal::quiet()) fmt::print("\n");
        field("Target", bold(d.path));
        field("Drive", d.display_name());
        field("Size", fmt::format("{} · {}{}", format_size(d.size), to_string(d.bus),
                                  d.removable ? " · removable" : " · fixed"));
        if (!d.mountpoints.empty()) field("Mounted", join(d.mountpoints, ", "));
        if (!Terminal::quiet()) fmt::print("\n");

        if (d.system)
            throw Error(d.path + " holds your running operating system (or swap). BootForge will not touch it.");
        if (d.read_only) throw Error(d.path + " is read-only (check the write-protect switch)");
        if (!d.removable && !policy.force)
            throw Error(d.path + " is not a removable drive. If you are absolutely sure, pass --force.");
        if (!d.removable) warn("This is a FIXED (internal) drive — continuing only because of --force");
    }

    if (!policy.assume_yes) {
        std::string prompt = fmt::format("{} {} will {} ALL DATA on {}. Type {} to continue:",
                                         red(Terminal::unicode() ? "⚠" : "!"), bold("BootForge"), action,
                                         bold(path), bold("yes"));
        if (!confirm_destructive(prompt, "yes")) {
            warn("Aborted — nothing was written.");
            return false;
        }
    }

    if (drive && !drive->mountpoints.empty()) {
#ifdef _WIN32
        info("Volumes on the drive will be locked and dismounted automatically");
#else
        if (!policy.unmount)
            throw Error(drive->path + " has mounted filesystems (" + join(drive->mountpoints, ", ") +
                        ") — unmount them first or pass --unmount");
        info("Unmounting " + join(drive->mountpoints, ", "));
        unmount_drive(*drive);
#endif
    }
    return true;
}

} // namespace bf::cli
