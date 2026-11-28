// SPDX-License-Identifier: MIT
// Destructive surface scan with per-block unique patterns.
//
// Each block is filled with a pseudo-random stream seeded by (pass, block
// index). Unlike a constant pattern this catches "fake capacity" drives whose
// controller silently wraps writes beyond the real flash size back onto
// earlier blocks: the wrapped block then holds the wrong seed's data.
#include <bootforge/block_device.hpp>
#include <bootforge/error.hpp>
#include <bootforge/operations.hpp>
#include <bootforge/util.hpp>

#include <algorithm>
#include <cstdio>
#include <optional>

namespace bf {
namespace {

std::uint64_t splitmix(std::uint64_t& s) {
    std::uint64_t z = (s += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

constexpr char magic[8] = {'B', 'F', 'S', 'C', 'A', 'N', 0, 1};

/// Block layout: 8-byte magic, 8-byte little-endian block index, 8-byte pass,
/// then a pseudo-random stream unique to (pass, block).
void fill_pattern(std::uint8_t* p, std::size_t n, int pass, std::uint64_t block) {
    static const std::uint8_t masks[] = {0x00, 0xAA, 0x55, 0xFF};
    std::uint64_t seed = (std::uint64_t(pass) << 56) ^ (block * 0xD1B54A32D192ED03ull) ^ 0x426F6F74466F7267ull;
    std::uint64_t mask = 0x0101010101010101ull * masks[pass % 4];
    for (std::size_t i = 0; i + 8 <= n; i += 8) {
        std::uint64_t v = splitmix(seed) ^ mask;
        std::memcpy(p + i, &v, 8);
    }
    std::memcpy(p, magic, 8);
    put_le64(p + 8, block);
    put_le64(p + 16, static_cast<std::uint64_t>(pass));
}

/// If `p` holds a pattern block written for a *different* index during this
/// pass, returns that index: the drive is mapping two addresses to one cell.
std::optional<std::uint64_t> aliased_block(const std::uint8_t* p, int pass, std::uint64_t expected) {
    if (std::memcmp(p, magic, 8) != 0 || le64(p + 16) != static_cast<std::uint64_t>(pass)) return std::nullopt;
    std::uint64_t idx = le64(p + 8);
    if (idx == expected) return std::nullopt;
    return idx;
}

void check_cancel(const std::atomic<bool>* c) {
    if (c && c->load(std::memory_order_relaxed)) throw Cancelled();
}

/// The block indices to test: all of them, or ~512 spread out (quick mode).
std::vector<std::uint64_t> plan_blocks(std::uint64_t count, bool quick) {
    std::vector<std::uint64_t> v;
    if (!quick || count <= 512) {
        v.resize(static_cast<std::size_t>(count));
        for (std::uint64_t i = 0; i < count; ++i) v[static_cast<std::size_t>(i)] = i;
        return v;
    }
    // Evenly spaced probes plus a dense set at the very end, where fake
    // drives run out of real flash.
    for (std::uint64_t i = 0; i < 448; ++i) v.push_back(i * (count - 1) / 447);
    for (std::uint64_t i = 1; i <= 64; ++i) v.push_back(count - i);
    std::sort(v.begin(), v.end());
    v.erase(std::unique(v.begin(), v.end()), v.end());
    return v;
}

} // namespace

BadBlockReport check_bad_blocks(BlockDevice& dev, const BadBlockOptions& opt, const ProgressCallback& progress) {
    if (opt.passes < 1 || opt.passes > 4) throw Error("passes must be between 1 and 4");
    const std::uint32_t ss = dev.sector_size();
    const std::size_t bs = static_cast<std::size_t>(round_up(std::max<std::size_t>(opt.block_size, 4096), ss));
    std::uint64_t span = opt.limit ? std::min(opt.limit, dev.size()) : dev.size();
    span = span / bs * bs;
    if (span == 0) throw Error("device is smaller than one test block");

    BadBlockReport rep;
    rep.block_size = bs;
    const auto blocks = plan_blocks(span / bs, opt.quick);
    std::vector<bool> bad(blocks.size(), false);
    AlignedBuffer wbuf(bs), rbuf(bs);
    static const char* pattern_names[] = {"random", "random^0xAA", "random^0x55", "random^0xFF"};

    for (int pass = 0; pass < opt.passes; ++pass) {
        char phase[64];
        std::snprintf(phase, sizeof phase, "pass %d/%d: write %s", pass + 1, opt.passes, pattern_names[pass]);
        for (std::size_t i = 0; i < blocks.size(); ++i) {
            check_cancel(opt.cancel);
            if (bad[i]) continue;
            fill_pattern(wbuf.data(), bs, pass, blocks[i]);
            try {
                dev.write_at(blocks[i] * bs, wbuf.data(), bs);
            } catch (const SystemError&) {
                bad[i] = true;
                ++rep.write_errors;
            }
            if (progress) progress({phase, (i + 1) * bs, blocks.size() * bs, double(i + 1) / double(blocks.size())});
        }
        dev.sync();
        dev.drop_caches();

        std::snprintf(phase, sizeof phase, "pass %d/%d: verify", pass + 1, opt.passes);
        for (std::size_t i = 0; i < blocks.size(); ++i) {
            check_cancel(opt.cancel);
            if (bad[i]) continue;
            try {
                dev.read_at(blocks[i] * bs, rbuf.data(), bs);
                fill_pattern(wbuf.data(), bs, pass, blocks[i]);
                if (std::memcmp(wbuf.data(), rbuf.data(), bs) != 0) {
                    bad[i] = true;
                    ++rep.corrupt_blocks;
                    if (auto other = aliased_block(rbuf.data(), pass, blocks[i]); other && *other > blocks[i]) {
                        // Block `other` was stored on top of this one: the
                        // address space wraps every (other - this) blocks.
                        std::uint64_t cap = (*other - blocks[i]) * bs;
                        if (!rep.suspected_real_capacity || cap < rep.suspected_real_capacity)
                            rep.suspected_real_capacity = cap;
                    }
                }
            } catch (const SystemError&) {
                bad[i] = true;
                ++rep.read_errors;
            }
            if (progress) progress({phase, (i + 1) * bs, blocks.size() * bs, double(i + 1) / double(blocks.size())});
        }
    }

    rep.bytes_tested = blocks.size() * bs;
    for (std::size_t i = 0; i < blocks.size(); ++i)
        if (bad[i]) rep.bad_blocks.push_back(blocks[i] * bs);

    // Fake-capacity heuristic: everything after some point is bad while most
    // of what precedes it is fine.
    if (!rep.bad_blocks.empty() && !rep.suspected_real_capacity) {
        std::size_t first_bad = 0;
        while (!bad[first_bad]) ++first_bad;
        bool all_bad_after = std::all_of(bad.begin() + static_cast<std::ptrdiff_t>(first_bad), bad.end(),
                                         [](bool b) { return b; });
        if (all_bad_after && first_bad > 0 && blocks.size() - first_bad >= std::max<std::size_t>(4, blocks.size() / 50))
            rep.suspected_real_capacity = blocks[first_bad] * bs;
    }
    return rep;
}

} // namespace bf
