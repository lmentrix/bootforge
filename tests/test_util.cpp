#include "support.hpp"

#include <doctest/doctest.h>

using namespace bf;

TEST_CASE("parse_size understands units and rejects garbage") {
    CHECK(parse_size("4096") == 4096u);
    CHECK(parse_size("4K") == 4096u);
    CHECK(parse_size("4KiB") == 4096u);
    CHECK(parse_size("1.5G") == 1536 * MiB);
    CHECK(parse_size(" 8 mb ") == 8 * MiB);
    CHECK(parse_size("2T") == 2 * TiB);
    CHECK(parse_size("16s") == 8192u);
    CHECK_FALSE(parse_size(""));
    CHECK_FALSE(parse_size("abc"));
    CHECK_FALSE(parse_size("12Q"));
}

TEST_CASE("format_size picks sensible units") {
    CHECK(format_size(0) == "0 B");
    CHECK(format_size(1023) == "1023 B");
    CHECK(format_size(1024) == "1.00 KiB");
    CHECK(format_size(15 * MiB + MiB / 2) == "15.5 MiB");
    CHECK(format_size(500 * GiB) == "500 GiB");
}

TEST_CASE("format_duration") {
    CHECK(format_duration(5) == "5s");
    CHECK(format_duration(125) == "2m 05s");
    CHECK(format_duration(3720) == "1h 02m");
}

TEST_CASE("GUIDs format in canonical mixed-endian form") {
    CHECK(format_guid(guids::basic_data) == "EBD0A0A2-B9E5-4433-87C0-68B6B72699C7");
    CHECK(format_guid(guids::efi_system) == "C12A7328-F81F-11D2-BA4B-00A0C93EC93B");
    auto g = random_guid();
    std::string s = format_guid(g);
    CHECK(s[14] == '4');                                   // version 4
    CHECK(std::string("89AB").find(s[19]) != std::string::npos);  // RFC 4122 variant
    CHECK(random_guid() != g);
}

TEST_CASE("AlignedBuffer is aligned and zeroed") {
    AlignedBuffer b(10000, 4096);
    CHECK(reinterpret_cast<std::uintptr_t>(b.data()) % 4096 == 0);
    CHECK(b.size() == 10000);
    for (std::size_t i = 0; i < b.size(); ++i) REQUIRE(b.data()[i] == 0);
}
