#pragma once

#include <algorithm>
#include <cstdint>
#include <cmath>
#include <cstring>

// Inclusive 32-bit arithmetic coding interval. Both sides use exactly the
// same rounding. The split always leaves at least one value for each bit.
struct Interval {
    std::uint32_t low = 0, high = UINT32_MAX;

    std::uint32_t split(unsigned p0) const {
        return low + ((std::uint64_t(high - low) * p0) >> 16);
    }

    void narrow(std::uint32_t cut, unsigned bit) {
        if (bit)
            low = cut + 1;
        else
            high = cut;
    }

    bool byte_ready() const { return (low >> 24) == (high >> 24); }

    void shift() {
        low <<= 8;
        high = (high << 8) | 255;
    }
};

using U = std::uint32_t;

// Small counts record both outcomes. Discount long runs after a surprise
// so a previously certain context can start predicting the opposite bit.
struct Counts {
    std::uint8_t n[2];
    void update(unsigned bit) {
        auto &a = n[bit], &b = n[1 - bit];
        if (a < 255)
            ++a;
        if (b > 5)
            b = 4 + (b >> 2);
    }
};
// Each bucket holds all 15 prefixes of a four-bit tree.
struct Bucket {
    std::uint16_t tag;
    Counts tree[15];
};
constexpr int N = 24, D = N * 4 + 4, M = 6;
// N contexts supply four inputs each. Three more describe a previous
// matching string and the last is a bias. M logistic regressions run per bit.
struct Mixer {
    float w[D];
    float dot(const float *x) {
        // Fixed summation order for identical encoder and decoder rounding.
        float a = 0, b = 0, c = 0, d = 0;
        for (int i = 0; i < D; i += 4) {
            a += w[i] * x[i];
            b += w[i + 1] * x[i + 1];
            c += w[i + 2] * x[i + 2];
            d += w[i + 3] * x[i + 3];
        }
        return (a + b) + (c + d);
    }
    void train(const float *x, float err) {
        for (int i = 0; i < D; i++)
            w[i] += x[i] * err;
    }
};
struct State {
    float p;
    int age;
};
struct Model {
    static constexpr U slots = 1u << 22;
    static constexpr U mask = slots - 1;
    Bucket table[slots];
    Mixer mixers[8192];
    float mix2[1024][M];
    State st[N][256];
    float logs[256], odds[4097], sigmoid[8193];
    U checksum = 2166136261u;
    U pos = 0, match = 0, length = 0, word = 0, last = 0, last2 = 0, classes = 0, space = 0,
      line = 0;
    U index[slots];
    unsigned char buffer[slots];
    bool pic = false, binary = false;

    void start_file(const char *name) {
        pic = std::strcmp(name, "pic") == 0;
        binary = std::strcmp(name, "geo") == 0 || std::strcmp(name, "obj1") == 0 ||
                 std::strcmp(name, "obj2") == 0;
    }

    // Static storage zero-initializes the large model tables. Only the
    // probability transforms and second layer need nonzero initial values.
    Model() {
        for (int i = 0; i < 256; ++i)
            logs[i] = std::log(i + .25);
        for (int i = 0; i <= 4096; ++i)
            odds[i] = std::log((i + .25) / (4096.25 - i));
        for (int i = 0; i <= 8192; ++i)
            sigmoid[i] = 1. / (1. + std::exp((4096 - i) / 320.));
        for (auto &row : mix2)
            for (float &w : row)
                w = 1.f / M;
    }
    static U hash(U k) {
        k ^= k >> 16;
        k *= 0x7feb352d;
        k ^= k >> 15;
        k *= 0x846ca68b;
        return k ^ (k >> 16);
    }
    Bucket &lookup(U key) {
        U h = hash(key);
        Bucket &b = table[h & mask];
        if (b.tag != (h >> 16)) {
            b = {};
            b.tag = h >> 16;
        }
        return b;
    }
    float squash(float f) { return sigmoid[std::clamp(int(4096.5f + 320 * f), 0, 8192)]; }
    static int quant(int a) { return a < 6 ? a : 4 + (31 - __builtin_clz(a)); }
    U back(U d) const { return buffer[(pos - d) & mask]; }
    // The last four bytes index a candidate earlier occurrence. Extend a
    // successful match forward until the first bit that disagrees.
    void find_match(U context) {
        U key = hash(context) & mask;
        if (!length) {
            match = index[key];
            if (match && pos - match < slots - 64)
                while (length < 64 && length < match &&
                       back(length + 1) == buffer[(match - length - 1) & mask])
                    ++length;
        }
        index[key] = pos;
    }

    // For pic, align the current bit with the middle of three bytes from
    // each earlier row. The bit directly above is bit 8 of 'up'.
    U pixel_contexts(Bucket **rows, const U *pixels, U prefix, int s) {
        U west = (back(1) << (7 - s)) | (prefix - (128u >> s));
        U up = pixels[1] >> s, up2 = pixels[2] >> s, up3 = pixels[3] >> s;
        U near = (west & 7) | ((up >> 6 & 31) << 3);
        U wide = (west & 31) | ((up >> 4 & 511) << 5);
        U v[] = {west & 255,
                 up >> 5 & 127,
                 near,
                 wide,
                 near | ((up2 >> 6 & 31) << 8),
                 wide | ((up2 >> 5 & 127) << 14),
                 near | ((up2 >> 6 & 31) << 8) | ((up3 >> 6 & 31) << 13),
                 (west & 15) | ((up >> 8 & 15) << 4) | ((up2 >> 8 & 15) << 8),
                 (west & 15) | ((up >> 4 & 31) << 4) | ((up2 >> 4 & 31) << 9),
                 (west & 1) | ((up >> 7 & 7) << 1) | ((up2 >> 7 & 7) << 4),
                 (west & 255) | ((up & 65535) << 8),
                 near | ((up >> 3 & 1023) << 8)};
        for (U j = 0; j < 12; j++)
            rows[j + 12] = &lookup(v[j] + (j + 801) * 0x9e3779b9u);

        return near;
    }

    void remember(U byte) {
        if (length) {
            ++length;
            ++match;
        }
        U lower = byte | 32;
        bool alpha = lower >= 'a' && lower <= 'z';
        if (alpha)
            word = word * 31 + lower;
        else if (word) {
            last2 = last;
            last = word;
            word = 0;
        }
        classes = classes * 16 + (alpha                     ? (byte >= 97 ? 1 : 2)
                                  : byte == 32              ? 3
                                  : byte == 10              ? 4
                                  : byte >= 48 && byte < 58 ? 5
                                                            : 6 + (byte >> 5));
        space = space * 2 + (byte == 32);
        line = byte == 10 ? 0 : line + 1;
        buffer[(pos++) & mask] = byte;
        checksum = (checksum ^ byte) * 16777619u;
    }

    template <class Coder> unsigned char process(Coder &coder, unsigned input = 0) {
        U a = back(1), b = back(2), c = back(3), d = back(4), e = back(5);
        U h[15] = {};
        for (int j = 1; j <= 14; ++j)
            h[j] = h[j - 1] * 317 + back(j) + 1;
        find_match(h[4]);
        // Adjacent bytes, sparse byte pairs, word histories, character
        // classes, recent spaces, column and high nibbles.
        U ctx[N] = {0,
                    a,
                    h[2],
                    h[3],
                    h[4],
                    h[5],
                    h[6],
                    h[8],
                    h[10],
                    h[14],
                    b,
                    a * 256 + c,
                    a * 256 + d,
                    b * 256 + c,
                    word,
                    word * 137 + last,
                    word * 137 + last2,
                    word * 131 + a,
                    classes & 65535,
                    classes,
                    (classes & 0xffffff) * 257 + a,
                    space & 65535,
                    line * 257 + a,
                    (a >> 4) * 65536 + (b >> 4) * 4096 + (c >> 4) * 256 + (d >> 4) * 16 +
                        (e >> 4)};
        if (binary) {
            // Replace text features with two- and four-byte record strides.
            U phase = pos & 3;
            U bin[] = {d,
                       back(8),
                       d * 256 + back(8),
                       d * 256 + a,
                       b * 256 + d,
                       phase,
                       phase * 256 + a,
                       phase * 256 + d,
                       phase * 65536 + h[2],
                       back(6) * 256 + b};
            for (int i = 0; i < 10; i++)
                ctx[14 + i] = bin[i] + 0xc381ac91;
        }
        U pixels[4] = {};
        if (pic)
            for (int i = 1; i <= 3; i++) {
                U dist = 216 * i;
                pixels[i] = (back(dist + 1) << 16) | (back(dist) << 8) | back(dist - 1);
            }
        unsigned prefix = 1;
        for (int start : {7, 3}) {
            Bucket *rows[N];
            for (int j = 0; j < (pic ? 12 : N); ++j)
                rows[j] = &lookup(ctx[j] + (prefix * 53 + j) * 0x9e3779b9u);
            unsigned path = 1;
            for (int s = start; s > start - 4; --s) {
                U near = pic ? pixel_contexts(rows, pixels, prefix, s) : 0;
                // Each context supplies log odds, a one-sided indicator,
                // and two features from its learned count calibration.
                float x[D] = {};
                State *states[N];
                U order = 0;
                for (int j = 0; j < N; ++j) {
                    auto *n = rows[j]->tree[pic && j >= 12 ? 0 : path - 1].n;
                    int l = n[0], r = n[1];
                    if (!(l | r)) {
                        states[j] = nullptr;
                        continue;
                    }
                    if (j < 10)
                        order = j;
                    State &v = st[j][quant(l) * 16 + quant(r)];
                    states[j] = &v;
                    if (!v.age)
                        v.p = (r + .25f) / (l + r + .5f);
                    x[4 * j] = logs[r] - logs[l];
                    x[4 * j + 1] = (!l - !r) * 3.f;
                    x[4 * j + 2] = odds[int(v.p * 4096 + .5f)];
                    x[4 * j + 3] = (v.p - .5f) * 4;
                }
                if (length) {
                    float sign = ((buffer[match & mask] >> s) & 1) ? 1.f : -1.f;
                    x[D - 4] = sign * logs[std::min(255u, length)];
                    x[D - 3] = sign * 3;
                    x[D - 2] = length >= 8 ? sign * 4 : 0;
                }
                x[D - 1] = 1;
                U m = length ? std::min(7, 32 - __builtin_clz(length)) : 0;
                // Choose one expert per context family, then blend their
                // scores by longest active order, match length and bit.
                U id[M] = {a,
                           256 + prefix,
                           512 + 8 * order + unsigned(s),
                           640 + order * 8 + m,
                           768 + (classes & 4095),
                           4864 + ((a >> 4) * 128 + (b >> 4) * 8 + s)};
                if (pic) {
                    for (int j = 0; j < M; j++)
                        id[j] = 6656 + j * 256 +
                                (j == 0   ? near
                                 : j == 1 ? near & 31
                                          : id[j] & 255);
                }
                float *blend = mix2[order * 64 + m * 8 + s];
                float z[M], sum = 0;
                for (int j = 0; j < M; ++j) {
                    z[j] = std::clamp(mixers[id[j]].dot(x), -12.f, 12.f);
                    sum += blend[j] * z[j];
                }
                float p = squash(sum);
                unsigned p0 = std::clamp(int((1 - p) * 65536 + .5f), 1, 65535);
                unsigned bit = coder.bit(p0, (input >> s) & 1);
                // Train both layers only after the real bit is known.
                for (int j = 0; j < M; ++j) {
                    mixers[id[j]].train(x, (bit - squash(z[j])) * .0025f);
                    blend[j] += z[j] * (bit - p) * .002f;
                }
                for (int j = 0; j < N; ++j) {
                    rows[j]->tree[pic && j >= 12 ? 0 : path - 1].update(bit);
                    if (states[j]) {
                        State &v = *states[j];
                        v.age = std::min(v.age + 1, 400);
                        v.p += (bit - v.p) / (v.age + 4);
                    }
                }
                if (length && ((buffer[match & mask] >> s) & 1) != int(bit))
                    length = 0;
                path = 2 * path + bit;
                prefix = 2 * prefix + bit;
            }
        }
        U byte = prefix - 256;
        remember(byte);
        return byte;
    }
};

struct File {
    const char *name;
    unsigned int size;
};

#include "files.inc"
