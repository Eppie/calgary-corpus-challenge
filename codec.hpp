#pragma once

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

    // The less specific prediction contributes two virtual observations.
    unsigned predict(unsigned prior) const {
        return (65536u * n[0] + 2 * prior) / (n[0] + n[1] + 2);
    }

    void observe(unsigned bit) {
        if (++n[bit] == 255) {
            n[0] >>= 1;
            n[1] >>= 1;
        }
    }
};

struct Model {
    Counts order0[256], order1[256][256], order2[65536][256];
    unsigned history = 0;
    std::uint32_t checksum = 2166136261u;

    // The leading 1 distinguishes prefixes of different lengths. Each
    // decoded bit becomes part of the context for the next prediction.
    template<class Coder>
    unsigned char process(Coder& coder, unsigned input = 0) {
        unsigned prefix = 1;
        for (int shift = 7; shift >= 0; --shift) {
            Counts& a = order0[prefix];
            Counts& b = order1[history & 255][prefix];
            Counts& c = order2[history][prefix];
            unsigned p0 = c.predict(b.predict(a.predict(32768)));
            unsigned bit = coder.bit(p0, (input >> shift) & 1);
            a.observe(bit);
            b.observe(bit);
            c.observe(bit);
            prefix = 2 * prefix + bit;
        }
        const unsigned byte = prefix - 256;
        history = ((history << 8) | byte) & 65535;
        checksum = (checksum ^ byte) * 16777619u;  // FNV-1a
        return byte;
    }
};
