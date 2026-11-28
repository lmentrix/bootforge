// SPDX-License-Identifier: MIT
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace bf {

/// Streaming message digest. All implementations are dependency-free.
class Hasher {
public:
    virtual ~Hasher() = default;
    virtual void update(const void* data, std::size_t size) = 0;
    /// Finalises the digest. The hasher must not be updated afterwards.
    virtual std::vector<std::uint8_t> finish() = 0;
    virtual std::string_view name() const = 0;

    /// Convenience: finish() as a lower-case hex string.
    std::string finish_hex();
};

/// Algorithms understood by make_hasher(): "md5", "sha1", "sha256", "crc32".
std::unique_ptr<Hasher> make_hasher(std::string_view algorithm);
std::vector<std::string_view> hash_algorithms();

/// One-shot CRC-32 (IEEE 802.3, as used by GPT, zip and gzip).
std::uint32_t crc32(const void* data, std::size_t size, std::uint32_t crc = 0);

class Crc32 final : public Hasher {
public:
    void update(const void* data, std::size_t size) override { crc_ = crc32(data, size, crc_); }
    std::vector<std::uint8_t> finish() override;
    std::string_view name() const override { return "crc32"; }
    std::uint32_t value() const noexcept { return crc_; }

private:
    std::uint32_t crc_ = 0;
};

class Md5 final : public Hasher {
public:
    Md5();
    void update(const void* data, std::size_t size) override;
    std::vector<std::uint8_t> finish() override;
    std::string_view name() const override { return "md5"; }

private:
    void block(const std::uint8_t* p);
    std::array<std::uint32_t, 4> s_;
    std::array<std::uint8_t, 64> buf_{};
    std::uint64_t len_ = 0;
};

class Sha1 final : public Hasher {
public:
    Sha1();
    void update(const void* data, std::size_t size) override;
    std::vector<std::uint8_t> finish() override;
    std::string_view name() const override { return "sha1"; }

private:
    void block(const std::uint8_t* p);
    std::array<std::uint32_t, 5> s_;
    std::array<std::uint8_t, 64> buf_{};
    std::uint64_t len_ = 0;
};

class Sha256 final : public Hasher {
public:
    Sha256();
    void update(const void* data, std::size_t size) override;
    std::vector<std::uint8_t> finish() override;
    std::string_view name() const override { return "sha256"; }

private:
    void block(const std::uint8_t* p);
    std::array<std::uint32_t, 8> s_;
    std::array<std::uint8_t, 64> buf_{};
    std::uint64_t len_ = 0;
};

} // namespace bf
