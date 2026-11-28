// Test helpers: in-memory block devices, including deliberately broken ones.
#pragma once

#include <bootforge/bootforge.hpp>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>
#include <set>
#include <string>
#include <vector>

namespace test {

/// A BlockDevice backed by a std::vector — behaves like a real drive.
class MemoryDevice : public bf::BlockDevice {
public:
    explicit MemoryDevice(std::uint64_t size, std::uint32_t sector = 512)
        : data_(static_cast<std::size_t>(size), 0), sector_(sector) {}

    const std::string& path() const override { return path_; }
    std::uint64_t size() const override { return data_.size(); }
    std::uint32_t sector_size() const override { return sector_; }
    bool is_device() const override { return true; }

    void read_at(std::uint64_t off, void* buf, std::size_t n) override {
        if (off + n > data_.size()) throw bf::Error("read past end");
        std::memcpy(buf, data_.data() + off, n);
    }
    void write_at(std::uint64_t off, const void* buf, std::size_t n) override {
        if (off + n > data_.size()) throw bf::Error("write past end");
        std::memcpy(data_.data() + off, buf, n);
        ++writes;
    }
    void sync() override {}

    std::vector<std::uint8_t>& bytes() { return data_; }
    int writes = 0;

protected:
    std::vector<std::uint8_t> data_;
    std::uint32_t sector_;
    std::string path_ = "memory";
};

/// A counterfeit flash drive: claims `fake_size` but only stores `real_size`,
/// silently wrapping addresses (the most common fake-drive firmware trick).
class WrappingDevice : public bf::BlockDevice {
public:
    WrappingDevice(std::uint64_t fake_size, std::uint64_t real_size) : fake_(fake_size), real_(static_cast<std::size_t>(real_size)) {}
    const std::string& path() const override { return path_; }
    std::uint64_t size() const override { return fake_; }
    std::uint32_t sector_size() const override { return 512; }
    bool is_device() const override { return true; }
    void read_at(std::uint64_t off, void* buf, std::size_t n) override {
        auto* p = static_cast<std::uint8_t*>(buf);
        for (std::size_t i = 0; i < n; ++i) p[i] = real_[static_cast<std::size_t>((off + i) % real_.size())];
    }
    void write_at(std::uint64_t off, const void* buf, std::size_t n) override {
        const auto* p = static_cast<const std::uint8_t*>(buf);
        for (std::size_t i = 0; i < n; ++i) real_[static_cast<std::size_t>((off + i) % real_.size())] = p[i];
    }
    void sync() override {}

private:
    std::uint64_t fake_;
    std::vector<std::uint8_t> real_;
    std::string path_ = "fake-drive";
};

/// A drive whose reads fail inside one byte range (a dead flash page).
class FaultyDevice : public MemoryDevice {
public:
    FaultyDevice(std::uint64_t size, std::uint64_t bad_from, std::uint64_t bad_to)
        : MemoryDevice(size), from_(bad_from), to_(bad_to) {}
    void read_at(std::uint64_t off, void* buf, std::size_t n) override {
        if (off < to_ && off + n > from_) throw bf::SystemError("simulated I/O error", 5);
        MemoryDevice::read_at(off, buf, n);
    }

private:
    std::uint64_t from_, to_;
};

/// A temporary file that is deleted on scope exit.
struct TempFile {
    std::filesystem::path path;
    explicit TempFile(const std::string& name) {
        static std::mt19937_64 rng{std::random_device{}()};
        path = std::filesystem::temp_directory_path() / ("bootforge-test-" + std::to_string(rng()) + "-" + name);
    }
    ~TempFile() {
        std::error_code ec;
        std::filesystem::remove(path, ec);
    }
    std::string str() const { return path.string(); }
    void write(const std::vector<std::uint8_t>& data) const {
        std::ofstream out(path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    }
};

inline std::vector<std::uint8_t> random_data(std::size_t n, std::uint32_t seed = 42) {
    std::mt19937 rng(seed);
    std::vector<std::uint8_t> v(n);
    for (auto& b : v) b = static_cast<std::uint8_t>(rng());
    return v;
}

} // namespace test
