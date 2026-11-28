// SPDX-License-Identifier: MIT
#include <bootforge/error.hpp>
#include <bootforge/util.hpp>

#include <cctype>
#include <cmath>
#include <cstdio>
#include <new>
#include <system_error>

#ifdef _WIN32
#include <malloc.h>
#include <windows.h>
#endif

namespace bf {

SystemError::SystemError(const std::string& what, int code)
    : Error(what + ": " + system_error_message(code)), code_(code) {}

std::string system_error_message(int code) {
#ifdef _WIN32
    wchar_t* buf = nullptr;
    DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                                 FORMAT_MESSAGE_IGNORE_INSERTS,
                             nullptr, static_cast<DWORD>(code), 0,
                             reinterpret_cast<wchar_t*>(&buf), 0, nullptr);
    std::string out;
    if (n && buf) {
        int len = WideCharToMultiByte(CP_UTF8, 0, buf, static_cast<int>(n), nullptr, 0, nullptr, nullptr);
        out.resize(static_cast<std::size_t>(len));
        WideCharToMultiByte(CP_UTF8, 0, buf, static_cast<int>(n), out.data(), len, nullptr, nullptr);
        LocalFree(buf);
        while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' '))
            out.pop_back();
    } else {
        out = "error " + std::to_string(code);
    }
    return out;
#else
    return std::generic_category().message(code);
#endif
}

std::string format_size(std::uint64_t bytes) {
    static const char* units[] = {"B", "KiB", "MiB", "GiB", "TiB", "PiB"};
    if (bytes < 1024) return std::to_string(bytes) + " B";
    double v = static_cast<double>(bytes);
    int u = 0;
    while (v >= 1024.0 && u < 5) { v /= 1024.0; ++u; }
    char buf[32];
    std::snprintf(buf, sizeof buf, v < 10 ? "%.2f %s" : (v < 100 ? "%.1f %s" : "%.0f %s"), v, units[u]);
    return buf;
}

std::string format_rate(double bps) {
    if (!(bps > 0) || !std::isfinite(bps)) return "-- B/s";
    return format_size(static_cast<std::uint64_t>(bps)) + "/s";
}

std::string format_duration(double seconds) {
    if (!std::isfinite(seconds) || seconds < 0) return "--";
    auto s = static_cast<long long>(seconds + 0.5);
    char buf[32];
    if (s >= 3600)
        std::snprintf(buf, sizeof buf, "%lldh %02lldm", s / 3600, (s % 3600) / 60);
    else if (s >= 60)
        std::snprintf(buf, sizeof buf, "%lldm %02llds", s / 60, s % 60);
    else
        std::snprintf(buf, sizeof buf, "%llds", s);
    return buf;
}

std::optional<std::uint64_t> parse_size(std::string_view text) {
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) text.remove_prefix(1);
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.remove_suffix(1);
    if (text.empty()) return std::nullopt;

    std::size_t i = 0;
    double value = 0;
    bool digits = false;
    while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i]))) {
        value = value * 10 + (text[i] - '0');
        ++i; digits = true;
    }
    if (i < text.size() && text[i] == '.') {
        ++i;
        double scale = 0.1;
        while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i]))) {
            value += (text[i] - '0') * scale;
            scale /= 10; ++i; digits = true;
        }
    }
    if (!digits) return std::nullopt;
    while (i < text.size() && text[i] == ' ') ++i;

    std::string suffix;
    for (; i < text.size(); ++i) suffix += static_cast<char>(std::tolower(static_cast<unsigned char>(text[i])));
    std::uint64_t mult = 1;
    if (suffix.empty() || suffix == "b") mult = 1;
    else if (suffix == "k" || suffix == "kb" || suffix == "kib") mult = KiB;
    else if (suffix == "m" || suffix == "mb" || suffix == "mib") mult = MiB;
    else if (suffix == "g" || suffix == "gb" || suffix == "gib") mult = GiB;
    else if (suffix == "t" || suffix == "tb" || suffix == "tib") mult = TiB;
    else if (suffix == "s") mult = 512;  // sectors
    else return std::nullopt;

    double bytes = value * static_cast<double>(mult);
    if (bytes > 1.8e19) return std::nullopt;
    return static_cast<std::uint64_t>(std::llround(bytes));
}

std::string to_hex(const std::uint8_t* data, std::size_t size) {
    static const char digits[] = "0123456789abcdef";
    std::string out(size * 2, '0');
    for (std::size_t i = 0; i < size; ++i) {
        out[2 * i] = digits[data[i] >> 4];
        out[2 * i + 1] = digits[data[i] & 15];
    }
    return out;
}

AlignedBuffer::AlignedBuffer(std::size_t size, std::size_t alignment) : size_(size) {
    if (size == 0) return;
    std::size_t alloc = static_cast<std::size_t>(round_up(size, alignment));
#ifdef _WIN32
    void* p = _aligned_malloc(alloc, alignment);
#else
    void* p = nullptr;
    if (posix_memalign(&p, alignment, alloc) != 0) p = nullptr;
#endif
    if (!p) throw std::bad_alloc();
    data_.reset(static_cast<std::uint8_t*>(p));
    std::memset(p, 0, alloc);
}

void AlignedBuffer::Deleter::operator()(std::uint8_t* p) const noexcept {
#ifdef _WIN32
    _aligned_free(p);
#else
    std::free(p);
#endif
}

} // namespace bf
