// SPDX-License-Identifier: MIT
// Small helpers shared by the Windows back end.
#pragma once

#include <windows.h>
#include <winioctl.h>

#include <string>
#include <vector>

namespace bf::win32 {

inline std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

inline std::string narrow(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<std::size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

/// RAII wrapper for a HANDLE.
class Handle {
public:
    Handle() = default;
    explicit Handle(HANDLE h) : h_(h) {}
    ~Handle() { reset(); }
    Handle(Handle&& o) noexcept : h_(o.h_) { o.h_ = INVALID_HANDLE_VALUE; }
    Handle& operator=(Handle&& o) noexcept {
        if (this != &o) { reset(); h_ = o.h_; o.h_ = INVALID_HANDLE_VALUE; }
        return *this;
    }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    void reset() {
        if (valid()) CloseHandle(h_);
        h_ = INVALID_HANDLE_VALUE;
    }
    bool valid() const { return h_ != INVALID_HANDLE_VALUE && h_ != nullptr; }
    HANDLE get() const { return h_; }

private:
    HANDLE h_ = INVALID_HANDLE_VALUE;
};

struct VolumeInfo {
    std::wstring guid_path;            ///< \\?\Volume{...}\ (with trailing backslash)
    std::vector<DWORD> disks;          ///< physical drive numbers it spans
    std::vector<std::string> mountpoints; ///< "E:\", "C:\mnt\usb\"
};

inline std::vector<VolumeInfo> enumerate_volumes() {
    std::vector<VolumeInfo> out;
    wchar_t name[MAX_PATH];
    HANDLE find = FindFirstVolumeW(name, MAX_PATH);
    if (find == INVALID_HANDLE_VALUE) return out;
    do {
        VolumeInfo v;
        v.guid_path = name;
        std::wstring no_slash = v.guid_path;
        if (!no_slash.empty() && no_slash.back() == L'\\') no_slash.pop_back();

        Handle h(CreateFileW(no_slash.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                             OPEN_EXISTING, 0, nullptr));
        if (h.valid()) {
            alignas(8) unsigned char buf[sizeof(VOLUME_DISK_EXTENTS) + 16 * sizeof(DISK_EXTENT)];
            DWORD bytes = 0;
            if (DeviceIoControl(h.get(), IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS, nullptr, 0, buf,
                                sizeof buf, &bytes, nullptr)) {
                auto* ext = reinterpret_cast<VOLUME_DISK_EXTENTS*>(buf);
                for (DWORD i = 0; i < ext->NumberOfDiskExtents; ++i)
                    v.disks.push_back(ext->Extents[i].DiskNumber);
            }
        }
        wchar_t paths[1024];
        DWORD len = 0;
        if (GetVolumePathNamesForVolumeNameW(v.guid_path.c_str(), paths, 1024, &len)) {
            for (const wchar_t* p = paths; *p; p += wcslen(p) + 1) v.mountpoints.push_back(narrow(p));
        }
        out.push_back(std::move(v));
    } while (FindNextVolumeW(find, name, MAX_PATH));
    FindVolumeClose(find);
    return out;
}

/// Parses "\\.\PhysicalDriveN" (case-insensitive); returns -1 otherwise.
inline long physical_drive_number(const std::string& path) {
    std::string lower;
    for (char c : path) lower += static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
    const std::string prefix = "\\\\.\\physicaldrive";
    if (lower.rfind(prefix, 0) != 0 || lower.size() == prefix.size()) return -1;
    long n = 0;
    for (std::size_t i = prefix.size(); i < lower.size(); ++i) {
        if (lower[i] < '0' || lower[i] > '9') return -1;
        n = n * 10 + (lower[i] - '0');
    }
    return n;
}

} // namespace bf::win32
