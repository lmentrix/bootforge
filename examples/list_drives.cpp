// Prints removable drives as a table.
#include <bootforge/bootforge.hpp>

#include <cstdio>

int main() {
    for (const bf::DriveInfo& d : bf::list_drives()) {
        std::printf("%-22s %10s  %-6s %s%s\n", d.path.c_str(), bf::format_size(d.size).c_str(),
                    bf::to_string(d.bus), d.display_name().c_str(), d.is_candidate() ? "" : "  (in use)");
    }
}
