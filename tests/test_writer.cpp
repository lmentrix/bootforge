#include "support.hpp"

#include <doctest/doctest.h>

#ifdef BOOTFORGE_HAVE_ZLIB
#include <zlib.h>
#endif

using namespace bf;

namespace {

/// Returns wrong data for one byte on read — simulates a drive that lies.
class LyingDevice : public test::MemoryDevice {
public:
    LyingDevice(std::uint64_t size, std::uint64_t bad) : MemoryDevice(size), bad_(bad) {}
    void read_at(std::uint64_t off, void* buf, std::size_t n) override {
        MemoryDevice::read_at(off, buf, n);
        if (bad_ >= off && bad_ < off + n) static_cast<std::uint8_t*>(buf)[bad_ - off] ^= 0x01;
    }

private:
    std::uint64_t bad_;
};

std::string sha256_of(const std::vector<std::uint8_t>& v) {
    Sha256 h;
    h.update(v.data(), v.size());
    return h.finish_hex();
}

#ifdef BOOTFORGE_HAVE_ZLIB
std::vector<std::uint8_t> gzip(const std::uint8_t* data, std::size_t n) {
    z_stream zs{};
    REQUIRE(deflateInit2(&zs, 6, Z_DEFLATED, 15 + 16, 8, Z_DEFAULT_STRATEGY) == Z_OK);
    std::vector<std::uint8_t> out(deflateBound(&zs, static_cast<uLong>(n)) + 64);
    zs.next_in = const_cast<Bytef*>(data);
    zs.avail_in = static_cast<uInt>(n);
    zs.next_out = out.data();
    zs.avail_out = static_cast<uInt>(out.size());
    REQUIRE(deflate(&zs, Z_FINISH) == Z_STREAM_END);
    out.resize(zs.total_out);
    deflateEnd(&zs);
    return out;
}
#endif

} // namespace

TEST_CASE("raw image: written, padded to a sector, verified and hashed") {
    auto data = test::random_data(3 * MiB + 123);
    test::TempFile img("raw.img");
    img.write(data);
    test::MemoryDevice dev(8 * MiB);
    std::fill(dev.bytes().begin(), dev.bytes().end(), std::uint8_t(0xEE));

    WriteOptions o;
    o.block_size = 1 * MiB;
    std::vector<std::string> phases;
    WriteResult r = write_image(img.str(), dev, o, [&](const Progress& p) {
        if (phases.empty() || phases.back() != p.phase) phases.push_back(p.phase);
        CHECK(p.fraction >= 0.0);
        CHECK(p.fraction <= 1.0);
    });

    CHECK(r.bytes_written == data.size());
    CHECK(r.verified);
    CHECK(r.digest == sha256_of(data));
    CHECK(std::equal(data.begin(), data.end(), dev.bytes().begin()));
    // The partial final sector is zero-padded; beyond it the device is untouched.
    std::size_t padded = static_cast<std::size_t>(round_up(data.size(), 512));
    for (std::size_t i = data.size(); i < padded; ++i) REQUIRE(dev.bytes()[i] == 0);
    CHECK(dev.bytes()[padded] == 0xEE);
    CHECK(phases == std::vector<std::string>{"write", "sync", "verify"});
}

TEST_CASE("an image larger than the device is refused before writing") {
    auto data = test::random_data(2 * MiB);
    test::TempFile img("big.img");
    img.write(data);
    test::MemoryDevice dev(1 * MiB);
    CHECK_THROWS_AS(write_image(img.str(), dev, {}), Error);
    CHECK(dev.writes == 0);
}

TEST_CASE("verification catches a drive that returns wrong data") {
    auto data = test::random_data(2 * MiB);
    test::TempFile img("v.img");
    img.write(data);
    LyingDevice dev(4 * MiB, 1234567);
    try {
        write_image(img.str(), dev, {});
        FAIL("expected VerifyError");
    } catch (const VerifyError& e) {
        CHECK(e.offset() == 1234567);
    }
}

TEST_CASE("cancellation stops the write") {
    auto data = test::random_data(1 * MiB);
    test::TempFile img("c.img");
    img.write(data);
    test::MemoryDevice dev(2 * MiB);
    std::atomic<bool> cancel{true};
    WriteOptions o;
    o.cancel = &cancel;
    CHECK_THROWS_AS(write_image(img.str(), dev, o), Cancelled);
}

TEST_CASE("writing to a regular file creates it") {
    auto data = test::random_data(700'000);
    test::TempFile img("src.img"), out("dst.img");
    img.write(data);
    OpenOptions oo;
    oo.write = oo.create = true;
    auto dev = BlockDevice::open(out.str(), oo);
    CHECK_FALSE(dev->is_device());
    WriteResult r = write_image(img.str(), *dev, {});
    CHECK(r.verified);
    CHECK(std::filesystem::file_size(out.path) == data.size());  // no padding for files
}

#ifdef BOOTFORGE_HAVE_ZLIB
TEST_CASE("gzip images (including multi-member) are decompressed on the fly") {
    auto data = test::random_data(2 * MiB + 77);
    std::size_t half = data.size() / 2;
    auto a = gzip(data.data(), half);
    auto b = gzip(data.data() + half, data.size() - half);
    a.insert(a.end(), b.begin(), b.end());
    test::TempFile img("img.gz");
    img.write(a);

    test::MemoryDevice dev(4 * MiB);
    WriteResult r = write_image(img.str(), dev, {});
    CHECK(r.bytes_written == data.size());
    CHECK(r.verified);
    CHECK(r.digest == sha256_of(data));
    CHECK(std::equal(data.begin(), data.end(), dev.bytes().begin()));
}

TEST_CASE("a truncated gzip image is an error") {
    auto data = test::random_data(512 * 1024);
    auto gz = gzip(data.data(), data.size());
    gz.resize(gz.size() / 2);
    test::TempFile img("trunc.gz");
    img.write(gz);
    test::MemoryDevice dev(1 * MiB);
    CHECK_THROWS_AS(write_image(img.str(), dev, {}), Error);
}
#endif
