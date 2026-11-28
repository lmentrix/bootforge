// SPDX-License-Identifier: MIT
#include "cli.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <iostream>

#ifdef _WIN32
#include <io.h>
#include <windows.h>
#define isatty _isatty
#define fileno _fileno
#else
#include <sys/ioctl.h>
#include <unistd.h>
#endif

namespace bf::cli {
namespace {
bool g_color = false;
bool g_interactive = false;
bool g_unicode = true;
bool g_quiet = false;

std::string wrap(const char* code, const std::string& s) {
    if (!g_color) return s;
    return std::string("\x1b[") + code + "m" + s + "\x1b[0m";
}
} // namespace

void Terminal::init(bool force_no_color) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    for (DWORD which : {STD_OUTPUT_HANDLE, STD_ERROR_HANDLE}) {
        HANDLE h = GetStdHandle(which);
        DWORD mode = 0;
        if (GetConsoleMode(h, &mode)) SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }
#endif
    g_interactive = isatty(fileno(stdin)) && isatty(fileno(stderr));
    const char* no_color = std::getenv("NO_COLOR");
    const char* term = std::getenv("TERM");
    g_color = !force_no_color && isatty(fileno(stderr)) && !(no_color && *no_color) &&
              !(term && std::string(term) == "dumb");
    if (const char* fc = std::getenv("FORCE_COLOR"); fc && *fc && !force_no_color) g_color = true;
#ifndef _WIN32
    const char* lang = std::getenv("LC_ALL");
    if (!lang || !*lang) lang = std::getenv("LC_CTYPE");
    if (!lang || !*lang) lang = std::getenv("LANG");
    std::string l = lang ? lang : "";
    g_unicode = l.find("UTF-8") != std::string::npos || l.find("utf8") != std::string::npos ||
                l.find("UTF8") != std::string::npos || l.find("utf-8") != std::string::npos;
#endif
}

void Terminal::set_quiet(bool q) { g_quiet = q; }
bool Terminal::quiet() { return g_quiet; }
bool Terminal::color() { return g_color; }
bool Terminal::interactive() { return g_interactive; }
bool Terminal::unicode() { return g_unicode; }

int Terminal::width() {
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    if (GetConsoleScreenBufferInfo(GetStdHandle(STD_ERROR_HANDLE), &csbi))
        return csbi.srWindow.Right - csbi.srWindow.Left + 1;
#else
    winsize ws{};
    if (ioctl(fileno(stderr), TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0) return ws.ws_col;
#endif
    return 80;
}

std::string bold(const std::string& s) { return wrap("1", s); }
std::string dim(const std::string& s) { return wrap("2", s); }
std::string green(const std::string& s) { return wrap("32", s); }
std::string yellow(const std::string& s) { return wrap("33", s); }
std::string red(const std::string& s) { return wrap("31", s); }
std::string cyan(const std::string& s) { return wrap("36", s); }
std::string accent(const std::string& s) { return wrap("38;5;208", s); }

void print_banner() {
    std::string mark = g_unicode ? "◆" : "*";
    if (g_quiet) return;
    fmt::print("{} {} {}\n\n", accent(mark), bold("BootForge"), dim(std::string("v") + bf::version));
}

// Human-readable output goes to stdout; progress bars, prompts and errors to
// stderr. Both are flushed so the two streams interleave correctly on a TTY.
void info(const std::string& msg) {
    if (g_quiet) return;
    fmt::print("{} {}\n", cyan(g_unicode ? "›" : ">"), msg);
    std::fflush(stdout);
}
void success(const std::string& msg) {
    if (g_quiet) return;
    fmt::print("{} {}\n", green(g_unicode ? "✔" : "OK"), msg);
    std::fflush(stdout);
}
void warn(const std::string& msg) {
    std::fflush(stdout);
    fmt::print(stderr, "{} {}\n", yellow(g_unicode ? "▲" : "warning:"), msg);
}
void error(const std::string& msg) {
    std::fflush(stdout);
    fmt::print(stderr, "{} {}\n", red(g_unicode ? "✖" : "error:"), msg);
}

void field(const std::string& key, const std::string& value, int width) {
    if (g_quiet) return;
    fmt::print("  {:<{}} {}\n", dim(key), width + (g_color ? 8 : 0), value);
}

// ---- progress bar -------------------------------------------------------------

ProgressBar::ProgressBar(bool quiet) : quiet_(quiet) {
    start_ = last_ = std::chrono::steady_clock::now();
}

ProgressBar::~ProgressBar() { finish(); }

void ProgressBar::update(const bf::Progress& p) {
    if (quiet_ || g_quiet) return;
    std::fflush(stdout);
    auto now = std::chrono::steady_clock::now();
    if (p.phase != phase_) {
        if (active_) render({phase_, last_bytes_, 0, 1.0}, true), finish();
        phase_ = p.phase;
        start_ = last_ = now;
        last_bytes_ = 0;
        rate_ = 0;
    }
    double dt = std::chrono::duration<double>(now - last_).count();
    bool done = p.fraction >= 1.0;
    if (dt < 0.08 && !done && active_) return;
    if (dt > 0 && p.bytes >= last_bytes_) {
        double inst = double(p.bytes - last_bytes_) / dt;
        rate_ = rate_ == 0 ? inst : rate_ * 0.7 + inst * 0.3;
    }
    last_ = now;
    last_bytes_ = p.bytes;
    render(p, done);
}

void ProgressBar::render(const bf::Progress& p, bool force) {
    double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start_).count();
    double avg = elapsed > 0 ? double(p.bytes) / elapsed : 0;
    double f = std::clamp(p.fraction, 0.0, 1.0);

    std::string label = p.phase;
    if (!label.empty()) label[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(label[0])));

    if (!Terminal::interactive()) {
        // Logs / CI: one line per 10 %.
        static int last_decile = -1;
        static std::string last_phase;
        int decile = static_cast<int>(f * 10);
        if (p.phase != last_phase) { last_phase = p.phase; last_decile = -1; }
        (void)force;
        if (decile != last_decile) {
            last_decile = decile;
            if (p.bytes == 0 && p.total == 0)
                fmt::print(stderr, "{:>8} {:5.1f}%\n", label, f * 100);
            else
                fmt::print(stderr, "{:>8} {:5.1f}%  {}\n", label, f * 100, format_size(p.bytes));
        }
        return;
    }

    std::string eta;
    if (f > 0.001 && f < 1.0) eta = "ETA " + format_duration(elapsed * (1 - f) / f);
    else if (f >= 1.0) eta = format_duration(elapsed);
    std::string right;
    if (p.bytes == 0 && p.total == 0) {
        right = fmt::format("{:5.1f}%  {}", f * 100, eta);  // no byte count to show
    } else {
        std::string amount = p.total ? format_size(p.bytes) + " / " + format_size(p.total) : format_size(p.bytes);
        right = fmt::format("{:5.1f}%  {}  {}  {}", f * 100, amount, format_rate(f >= 1.0 ? avg : rate_), eta);
    }

    int cols = Terminal::width();
    int label_w = std::max<int>(8, static_cast<int>(label.size()));
    int bar_w = std::clamp(cols - label_w - static_cast<int>(right.size()) - 6, 10, 40);
    int filled = static_cast<int>(f * bar_w);
    std::string bar;
    const char* full = Terminal::unicode() ? "━" : "#";
    const char* empty = Terminal::unicode() ? "━" : "-";
    std::string a, b;
    for (int i = 0; i < filled; ++i) a += full;
    for (int i = filled; i < bar_w; ++i) b += empty;
    bar = (f >= 1.0 ? green(a) : accent(a)) + dim(b);

    fmt::print(stderr, "\r\x1b[2K  {:<{}} {} {}", bold(label), label_w + (Terminal::color() ? 8 : 0), bar, right);
    std::fflush(stderr);
    active_ = true;
}

void ProgressBar::finish() {
    if (active_ && Terminal::interactive()) fmt::print(stderr, "\n");
    active_ = false;
}

bool confirm_destructive(const std::string& prompt, const std::string& expected) {
    if (!Terminal::interactive()) {
        error("refusing to run a destructive operation without a terminal — pass --yes to confirm");
        return false;
    }
    fmt::print(stderr, "{} ", prompt);
    std::fflush(stderr);
    std::string line;
    if (!std::getline(std::cin, line)) return false;
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
    while (!line.empty() && line.front() == ' ') line.erase(line.begin());
    return line == expected;
}

// ---- cancellation -------------------------------------------------------------

std::atomic<bool>& cancel_flag() {
    static std::atomic<bool> flag{false};
    return flag;
}

#ifdef _WIN32
static BOOL WINAPI ctrl_handler(DWORD type) {
    if (type == CTRL_C_EVENT || type == CTRL_BREAK_EVENT) {
        if (cancel_flag().exchange(true)) ExitProcess(130);
        return TRUE;
    }
    return FALSE;
}
void install_signal_handlers() { SetConsoleCtrlHandler(ctrl_handler, TRUE); }
#else
extern "C" void bf_on_signal(int) {
    if (cancel_flag().exchange(true)) _exit(130);
}
void install_signal_handlers() {
    struct sigaction sa {};
    sa.sa_handler = bf_on_signal;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);
}
#endif

} // namespace bf::cli
