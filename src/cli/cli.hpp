// SPDX-License-Identifier: MIT
// Internal interfaces of the bootforge command-line tool.
#pragma once

#include <bootforge/bootforge.hpp>

#include <fmt/color.h>
#include <fmt/format.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

namespace bf::cli {

// ---- terminal ---------------------------------------------------------------

struct Terminal {
    static void init(bool force_no_color);
    static void set_quiet(bool quiet);
    static bool quiet();
    static bool color();          ///< ANSI colours enabled on stderr/stdout
    static bool interactive();    ///< stdin and stderr are TTYs
    static bool unicode();
    static int width();
};

/// Style helpers that degrade to plain text when colours are off.
std::string bold(const std::string& s);
std::string dim(const std::string& s);
std::string green(const std::string& s);
std::string yellow(const std::string& s);
std::string red(const std::string& s);
std::string cyan(const std::string& s);
std::string accent(const std::string& s);

void print_banner();
void info(const std::string& msg);
void success(const std::string& msg);
void warn(const std::string& msg);
void error(const std::string& msg);
/// "  Label ....... value" aligned key/value line.
void field(const std::string& key, const std::string& value, int width = 14);

/// Renders a progress bar line on stderr, throttled to ~12 updates/s.
class ProgressBar {
public:
    explicit ProgressBar(bool quiet = false);
    ~ProgressBar();
    void update(const bf::Progress& p);
    void finish();

private:
    void render(const bf::Progress& p, bool force);
    bool quiet_;
    bool active_ = false;
    std::string phase_;
    std::chrono::steady_clock::time_point start_, last_;
    std::uint64_t last_bytes_ = 0;
    double rate_ = 0;
};

/// Asks the user to type `expected` to continue. Returns false if declined.
bool confirm_destructive(const std::string& prompt, const std::string& expected);

// ---- safety -----------------------------------------------------------------

struct TargetPolicy {
    bool force = false;     ///< allow non-removable drives
    bool unmount = false;   ///< unmount mounted filesystems automatically
    bool assume_yes = false;
};

/// Validates a write target and asks for confirmation. Returns false if the
/// user declined. Throws bf::Error when the target must not be used.
bool authorize_target(const std::string& path, const std::string& action, const TargetPolicy& policy);

// ---- cancellation -----------------------------------------------------------

/// Set by SIGINT / Ctrl+C. The first press requests a clean stop.
std::atomic<bool>& cancel_flag();
void install_signal_handlers();

// ---- commands ---------------------------------------------------------------

struct GlobalOptions {
    bool json = false;
    bool quiet = false;
};

struct ListOptions { bool all = false; };
struct InfoOptions { std::string path; };
struct WriteCmdOptions {
    std::string image, device;
    bool no_verify = false;
    std::string block_size = "4M";
    std::string hash = "sha256";
    std::string expect;  // expected checksum of the image (hex)
    TargetPolicy policy;
};
struct FormatOptions {
    std::string device;
    std::string scheme = "mbr";
    std::string fs = "fat32";
    std::string label = "BOOTFORGE";
    std::string cluster_size;
    std::string size;  // create an image file of this size
    bool esp = false;
    TargetPolicy policy;
};
struct HashOptions { std::vector<std::string> files; std::string algorithm = "sha256"; std::string expect; };
struct CheckOptions {
    std::string device;
    int passes = 1;
    bool quick = false;
    std::string block_size = "1M";
    std::string limit;
    TargetPolicy policy;
};
struct WipeOptions { std::string device; bool full = false; TargetPolicy policy; };

int cmd_list(const GlobalOptions&, const ListOptions&);
int cmd_info(const GlobalOptions&, const InfoOptions&);
int cmd_write(const GlobalOptions&, const WriteCmdOptions&);
int cmd_format(const GlobalOptions&, const FormatOptions&);
int cmd_hash(const GlobalOptions&, const HashOptions&);
int cmd_check(const GlobalOptions&, const CheckOptions&);
int cmd_wipe(const GlobalOptions&, const WipeOptions&);

} // namespace bf::cli
