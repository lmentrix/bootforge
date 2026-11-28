// SPDX-License-Identifier: MIT
#include <bootforge/drives.hpp>

namespace bf {

const char* to_string(BusType bus) {
    switch (bus) {
    case BusType::Usb: return "USB";
    case BusType::Sata: return "SATA";
    case BusType::Nvme: return "NVMe";
    case BusType::Scsi: return "SCSI";
    case BusType::Mmc: return "SD/MMC";
    case BusType::Virtual: return "Virtual";
    case BusType::Unknown: break;
    }
    return "Unknown";
}

std::string DriveInfo::display_name() const {
    std::string s = vendor;
    if (!model.empty()) {
        if (!s.empty()) s += ' ';
        s += model;
    }
    return s.empty() ? std::string("Unknown drive") : s;
}

} // namespace bf
