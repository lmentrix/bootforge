#include "support.hpp"

#include <doctest/doctest.h>

using namespace bf;

TEST_CASE("a healthy drive passes all four patterns") {
    test::MemoryDevice dev(8 * MiB);
    BadBlockOptions o;
    o.passes = 4;
    o.block_size = 256 * 1024;
    BadBlockReport r = check_bad_blocks(dev, o);
    CHECK(r.ok());
    CHECK(r.bytes_tested == 8 * MiB);
    CHECK(r.suspected_real_capacity == 0);
}

TEST_CASE("fake-capacity drive: full scan finds the real size") {
    test::WrappingDevice dev(64 * MiB, 16 * MiB);
    BadBlockOptions o;
    o.block_size = 1 * MiB;
    BadBlockReport r = check_bad_blocks(dev, o);
    CHECK_FALSE(r.ok());
    CHECK(r.corrupt_blocks > 0);
    CHECK(r.suspected_real_capacity == 16 * MiB);
}

TEST_CASE("fake-capacity drive: quick scan flags it too") {
    test::WrappingDevice dev(1 * GiB, 64 * MiB);
    BadBlockOptions o;
    o.quick = true;
    o.block_size = 1 * MiB;
    BadBlockReport r = check_bad_blocks(dev, o);
    CHECK_FALSE(r.ok());
    CHECK(r.bytes_tested < 1 * GiB);  // sampled, not exhaustive
    REQUIRE(r.suspected_real_capacity > 0);
    CHECK(r.suspected_real_capacity % (64 * MiB) == 0);
    CHECK(r.suspected_real_capacity < 1 * GiB);
}

TEST_CASE("unreadable region is reported as bad blocks") {
    test::FaultyDevice dev(8 * MiB, 3 * MiB + 100, 3 * MiB + 200);
    BadBlockOptions o;
    o.block_size = 1 * MiB;
    BadBlockReport r = check_bad_blocks(dev, o);
    REQUIRE(r.bad_blocks.size() == 1);
    CHECK(r.bad_blocks[0] == 3 * MiB);
    CHECK(r.read_errors == 1);
}

TEST_CASE("wipe clears both ends of the drive") {
    test::MemoryDevice dev(16 * MiB);
    std::fill(dev.bytes().begin(), dev.bytes().end(), std::uint8_t(0x11));
    wipe_device(dev, false);
    CHECK(dev.bytes()[0] == 0);
    CHECK(dev.bytes()[MiB - 1] == 0);
    CHECK(dev.bytes()[MiB] == 0x11);
    CHECK(dev.bytes()[dev.bytes().size() - 1] == 0);
    CHECK(dev.bytes()[dev.bytes().size() - MiB - 1] == 0x11);
}
