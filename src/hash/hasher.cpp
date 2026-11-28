// SPDX-License-Identifier: MIT
#include <bootforge/error.hpp>
#include <bootforge/hash.hpp>
#include <bootforge/util.hpp>

#include <cctype>

namespace bf {

std::string Hasher::finish_hex() {
    auto d = finish();
    return to_hex(d.data(), d.size());
}

std::vector<std::string_view> hash_algorithms() { return {"sha256", "sha1", "md5", "crc32"}; }

std::unique_ptr<Hasher> make_hasher(std::string_view algorithm) {
    std::string a;
    for (char c : algorithm)
        if (c != '-' && c != '_') a += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (a == "sha256") return std::make_unique<Sha256>();
    if (a == "sha1") return std::make_unique<Sha1>();
    if (a == "md5") return std::make_unique<Md5>();
    if (a == "crc32") return std::make_unique<Crc32>();
    throw Error("unknown hash algorithm '" + std::string(algorithm) + "' (expected sha256, sha1, md5 or crc32)");
}

} // namespace bf
