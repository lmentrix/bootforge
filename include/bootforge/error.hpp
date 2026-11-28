// SPDX-License-Identifier: MIT
#pragma once

#include <stdexcept>
#include <string>

namespace bf {

/// Base class for every error raised by libbootforge.
class Error : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/// An operating-system call failed. `code()` holds errno / GetLastError().
class SystemError : public Error {
public:
    SystemError(const std::string& what, int code);
    int code() const noexcept { return code_; }

private:
    int code_;
};

/// The user (or a signal handler) asked a long-running operation to stop.
class Cancelled : public Error {
public:
    Cancelled() : Error("operation cancelled") {}
};

/// Read-back verification found data that differs from the source.
class VerifyError : public Error {
public:
    VerifyError(const std::string& what, unsigned long long offset)
        : Error(what), offset_(offset) {}
    unsigned long long offset() const noexcept { return offset_; }

private:
    unsigned long long offset_;
};

/// Human-readable description of an OS error code.
std::string system_error_message(int code);

} // namespace bf
