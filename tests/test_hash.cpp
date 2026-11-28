#include "support.hpp"

#include <doctest/doctest.h>

using namespace bf;

namespace {
std::string digest(const char* algo, const std::string& msg) {
    auto h = make_hasher(algo);
    h->update(msg.data(), msg.size());
    return h->finish_hex();
}
} // namespace

TEST_CASE("SHA-256 test vectors (FIPS 180-4)") {
    CHECK(digest("sha256", "") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(digest("sha256", "abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(digest("sha256", "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
          "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    Sha256 h;
    std::string a(1000, 'a');
    for (int i = 0; i < 1000; ++i) h.update(a.data(), a.size());
    CHECK(h.finish_hex() == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

TEST_CASE("SHA-1 test vectors") {
    CHECK(digest("sha1", "") == "da39a3ee5e6b4b0d3255bfef95601890afd80709");
    CHECK(digest("sha1", "abc") == "a9993e364706816aba3e25717850c26c9cd0d89d");
    CHECK(digest("sha1", "The quick brown fox jumps over the lazy dog") ==
          "2fd4e1c67a2d28fced849ee1bb76e7391b93eb12");
}

TEST_CASE("MD5 test vectors (RFC 1321)") {
    CHECK(digest("md5", "") == "d41d8cd98f00b204e9800998ecf8427e");
    CHECK(digest("md5", "abc") == "900150983cd24fb0d6963f7d28e17f72");
    CHECK(digest("md5", "12345678901234567890123456789012345678901234567890123456789012345678901234567890") ==
          "57edf4a22be3c955ac49da2e2107b67a");
}

TEST_CASE("CRC-32 check value") {
    CHECK(crc32("123456789", 9) == 0xCBF43926u);
    CHECK(digest("crc32", "123456789") == "cbf43926");
    // Incremental == one-shot
    CHECK(crc32("6789", 4, crc32("12345", 5)) == 0xCBF43926u);
}

TEST_CASE("streaming in odd-sized chunks matches one-shot hashing") {
    auto data = test::random_data(100'003);
    for (auto algo : hash_algorithms()) {
        auto one = make_hasher(algo);
        one->update(data.data(), data.size());
        auto many = make_hasher(algo);
        std::size_t pos = 0, step = 1;
        while (pos < data.size()) {
            std::size_t n = std::min(step, data.size() - pos);
            many->update(data.data() + pos, n);
            pos += n;
            step = step * 3 % 1021 + 1;
        }
        CHECK_MESSAGE(one->finish_hex() == many->finish_hex(), algo);
    }
}

TEST_CASE("unknown algorithms are rejected") {
    CHECK_THROWS_AS(make_hasher("sha3"), Error);
    CHECK_NOTHROW(make_hasher("SHA-256"));
}
