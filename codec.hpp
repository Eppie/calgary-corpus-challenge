#pragma once

#include <algorithm>
#include <cstdint>

// Inclusive 32-bit arithmetic coding interval. Both sides use exactly the
// same rounding. The split always leaves at least one value for each bit.
struct Interval {
    std::uint32_t low = 0, high = UINT32_MAX;

    std::uint32_t split(unsigned p0) const {
        return low + ((std::uint64_t(high - low) * p0) >> 16);
    }

    void narrow(std::uint32_t cut, unsigned bit) {
        if (bit) low = cut + 1;
        else high = cut;
    }

    bool byte_ready() const { return (low >> 24) == (high >> 24); }

    void shift() {
        low <<= 8;
        high = (high << 8) | 255;
    }
};

struct Counts {
    std::uint8_t n[2] = {};

    unsigned predict(unsigned prior, unsigned weight) const {
        const unsigned total = n[0] + n[1] + weight;
        return (65536u * n[0] + weight * prior + total / 2) / total;
    }

    void observe(unsigned bit) {
        if (++n[bit] == 255) {
            n[0] >>= 1;
            n[1] >>= 1;
        }
    }
};

// Each bucket stores a complete binary tree for the next four bits.
// The leading 1 in a path selects the root, followed by the known bits.
struct Bucket {
    std::uint16_t tag = 0;
    Counts tree[15];
};

struct Model {
    static constexpr unsigned slots = 1u << 21;
    Counts order0[256], order1[256][256];
    Bucket table[slots];
    std::uint64_t history = 0;
    std::uint32_t checksum = 2166136261u;

    // Combine the most recent 'order' bytes with the known byte prefix.
    // Replace colliding histories instead of pooling unrelated counts.
    Bucket& lookup(unsigned order, unsigned prefix) {
        auto key = history & (UINT64_MAX >> (64 - 8 * order));
        key ^= (prefix * 257ULL + order) * 0x85ebca6bULL;
        key ^= key >> 31;
        key *= 0x9e3779b97f4a7c15ULL;
        key ^= key >> 32;
        Bucket& bucket = table[key & (slots - 1)];
        const auto tag = static_cast<std::uint16_t>(key >> 48);
        if (bucket.tag != tag) {
            bucket = {};
            bucket.tag = tag;
        }
        return bucket;
    }

    template<class Coder>
    unsigned char process(Coder& coder, unsigned input = 0) {
        unsigned prefix = 1;
        for (int start : {7, 3}) {
            // One lookup per order per nibble, shared by all four bits.
            Bucket* rows[7];
            for (unsigned order = 2; order <= 8; ++order)
                rows[order - 2] = &lookup(order, prefix);

            unsigned path = 1;
            for (int shift = start; shift > start - 4; --shift) {
                Counts& a = order0[prefix];
                Counts& b = order1[history & 255][prefix];
                unsigned p0 = b.predict(a.predict(32768, 2), 2);
                for (auto* row : rows) {
                    const auto& c = row->tree[path - 1];
                    if (!c.n[0] && !c.n[1]) break;
                    // Trust the shorter history more when both bits occurred.
                    p0 = c.predict(p0, c.n[0] && c.n[1] ? 32 : 4);
                }
                // Limit the cost of a surprise after a very predictable run.
                p0 = std::clamp(p0, 128u, 65536u - 128u);
                const unsigned bit = coder.bit(p0, (input >> shift) & 1);
                a.observe(bit);
                b.observe(bit);
                for (auto* row : rows) row->tree[path - 1].observe(bit);
                path = 2 * path + bit;
                prefix = 2 * prefix + bit;
            }
        }
        const unsigned byte = prefix - 256;
        history = (history << 8) | byte;
        checksum = (checksum ^ byte) * 16777619u;  // FNV-1a
        return byte;
    }
};
