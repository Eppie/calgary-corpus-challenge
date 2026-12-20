#pragma once

#include <algorithm>
#ifdef __aarch64__
#include <arm_neon.h>
#endif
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
        if (b > 4)
            b = 3 + (b >> 2);
    }
};
// Each bucket holds all 15 prefixes of a four-bit tree.
struct Bucket {
    std::uint16_t tag;
    Counts tree[15];
};
constexpr int N = 56, D = N * 4 + 16, M = 16;
// N bit histories contribute four features each. The last 16 slots
// include byte predictions, match strength and context metadata.
// M logistic regressions run per bit. Pad each row for SIMD loads.
struct Mixer {
    static_assert(D % 16 == 0);
    alignas(16) float w[D];
    float dot(const float *x) {
#if defined(__aarch64__)
        float32x4_t a = vdupq_n_f32(0), b = a, c = a, d = a;
        for (int i = 0; i < D; i += 16) {
            a = vfmaq_f32(a, vld1q_f32(w + i), vld1q_f32(x + i));
            b = vfmaq_f32(b, vld1q_f32(w + i + 4), vld1q_f32(x + i + 4));
            c = vfmaq_f32(c, vld1q_f32(w + i + 8), vld1q_f32(x + i + 8));
            d = vfmaq_f32(d, vld1q_f32(w + i + 12), vld1q_f32(x + i + 12));
        }
        return vaddvq_f32(vaddq_f32(vaddq_f32(a, b), vaddq_f32(c, d)));
#else
        // Fixed summation order for identical encoder and decoder rounding.
        float a = 0, b = 0, c = 0, d = 0;
        for (int i = 0; i < D; i += 4) {
            a += w[i] * x[i];
            b += w[i + 1] * x[i + 1];
            c += w[i + 2] * x[i + 2];
            d += w[i + 3] * x[i + 3];
        }
        return (a + b) + (c + d);
#endif
    }
    void train(const float *x, float err) {
#if defined(__aarch64__)
        for (int i = 0; i < D; i += 4)
            vst1q_f32(w + i, vfmaq_n_f32(vld1q_f32(w + i), vld1q_f32(x + i), err));
#else
        for (int i = 0; i < D; i++)
            w[i] += x[i] * err;
#endif
    }
};
struct State {
    float p;
    int age;
};
// A byte trie makes a second prediction by partial matching. Visit
// longer histories first and exclude their symbols from shorter ones.
// prob[256..511] contains the byte distribution. Its binary tree gives
// conditional bit probabilities for every partial byte.
struct Ppm {
    struct Node {
        U next, child;
        unsigned char value, count;
    };
    static constexpr int depth = 10;
    // Each byte creates at most depth+1 nodes. Skip pic and geo samples.
    static constexpr U capacity = 30000000;
    Node nodes[capacity];
    U active[depth + 1], available = 0;
    float prob[512];
    int limit = 0;
    void predict() {
        std::memset(prob + 256, 0, 256 * sizeof(float));
        float mass = 1;
        int unseen = 256;
        for (int i = limit; i >= 0; i--) {
            int total = 0, unique = 0, ones = 0;
            for (U j = nodes[active[i]].child; j; j = nodes[j].next) {
                auto &n = nodes[j];
                if (!prob[256 + n.value]) {
                    ++unique;
                    total += n.count;
                    ones += n.count == 1;
                }
            }
            if (!unique)
                continue;
            float esc = .7f * (ones + .5f * (unique - ones));
            float scale = mass / (total - .4f * unique + esc);
            for (U j = nodes[active[i]].child; j; j = nodes[j].next) {
                auto &n = nodes[j];
                auto &p = prob[256 + n.value];
                if (!p)
                    p = scale * (n.count - .4f);
            }
            mass = std::max(1e-20f, scale * esc);
            unseen -= unique;
        }
        if (unseen)
            for (int j = 256; j < 512; j++)
                if (!prob[j])
                    prob[j] = mass / unseen;
        for (int j = 255; j > 0; j--)
            prob[j] = prob[2 * j] + prob[2 * j + 1];
    }
    void update(U value) {
        bool found = false;
        for (int i = limit; i >= 0; --i) {
            U &head = nodes[active[i]].child;
            U *link = &head;
            while (*link && nodes[*link].value != value)
                link = &nodes[*link].next;
            U j = *link;
            if (!j) {
                if (available + 1 >= capacity)
                    return;
                j = ++available;
                nodes[j].next = head;
                head = j;
                nodes[j].value = value;
                nodes[j].count = 1;
            } else {
                if (!found) {
                    if (++nodes[j].count == 200)
                        for (U k = head; k; k = nodes[k].next)
                            nodes[k].count = (nodes[k].count + 1) / 2;
                }
                found = true;
                *link = nodes[j].next;
                nodes[j].next = head;
                head = j;
            }
            if (i < depth)
                active[i + 1] = j;
        }
        if (limit < depth)
            ++limit;
    }
};

// The geo file alternates 200-byte headers and big-endian hexadecimal
// floating-point samples. After scaling, all samples are integers on a
// grid whose spacing quadruples at each two-bit exponent boundary.
struct Geo {
    static bool sample(unsigned offset) {
        unsigned p = offset % 12432;
        return p >= 200 && !(p >= 5576 && p < 5776) && !(p >= 11152 && p < 11352);
    }
    static int unpack(unsigned raw) {
        int shift = 4 * int((raw >> 24) & 127) - 274;
        if (shift < -22 || shift > 2)
            return 0;
        int v = int(std::ldexp(double(raw & 0xffffff), shift));
        return raw >> 31 ? -v : v;
    }
    static unsigned pack(int v) {
        if (!v)
            return 0;
        std::uint64_t mag = std::uint64_t(std::abs(v)) << 10;
        unsigned exp = 66;
        while (mag < 0x100000) {
            mag <<= 4;
            --exp;
        }
        while (mag >= 0x1000000) {
            mag >>= 4;
            ++exp;
        }
        return ((v < 0 ? 128u : 0u) + exp) << 24 | unsigned(mag);
    }
    static int value(int rank) {
        int a = std::abs(rank), shift = 0;
        while (a >= 16384) {
            a -= 12288;
            shift += 2;
        }
        return rank < 0 ? -(a << shift) : a << shift;
    }
    static constexpr int n = 14;
    double p[n][n] = {}, x[n] = {}, w[n] = {}, avg = 2000;
    Geo() {
        for (int i = 0; i < n; i++)
            p[i][i] = 1e-3;
    }
    // Recursive least squares with exponential forgetting. Update the two
    // triangles together to preserve symmetry over the full sample stream.
    void update(double error, double v) {
        double y[n] = {}, den = .978;
        for (int j = 0; j < n; j++) {
            for (int k = 0; k < n; k++)
                y[j] += p[j][k] * x[k];
            den += x[j] * y[j];
        }
        for (int j = 0; j < n; ++j) {
            double t = y[j] / den;
            w[j] += error * t;
            for (int k = 0; k <= j; k++)
                p[k][j] = p[j][k] = (p[j][k] - t * y[k]) / .978;
        }
        for (int j = n - 1; j; j--)
            x[j] = x[j - 1];
        x[0] = v;
        avg += .05 * (std::min(8 * avg, std::abs(error)) - avg);
    }
    template <class Coder> unsigned process(Coder &coder, unsigned raw) {
        double pred = 0;
        for (int j = 0; j < n; j++)
            pred += w[j] * x[j];
        int v = unpack(raw);
        int lo = -77823, hi = 77823;
        double l = 0, r = 1;
        // Split the ordered grid at the probability mass of the midpoint.
        // This heavy-tailed residual distribution tolerates abrupt jumps.
        while (lo < hi) {
            int mid = lo + (hi - lo) / 2;
            double z = .5 * (value(mid) + value(mid + 1)) - pred;
            double q = .5 + .5 * z / std::sqrt(z * z + 1.6 * avg * avg);
            int p0 = std::clamp(int(65536 * (q - l) / (r - l) + .5), 1, 65535);
            if (coder.bit(p0, v > value(mid))) {
                lo = mid + 1;
                l = q;
            } else {
                hi = mid;
                r = q;
            }
        }
        v = value(lo);
        update(v - pred, v);
        return pack(v);
    }
};

struct Model {
    Ppm ppm;
    static constexpr U slots = 1u << 22;
    static constexpr U mask = slots - 1;
    Bucket table[1u << 25];
    Mixer mixers[50100];
    float mix2[3072][M];
    float mix3[4096][M], mix4[4096][M];
    State st[N][256];
    float logs[256], odds[4097], sigmoid[8193];
    float calibrate[65536][32];
    float adjust[20480][32];

    U pos = 0, match = 0, length = 0, word = 0, last = 0, last2 = 0, classes = 0, space = 0,
      line = 0;
    U clean[16] = {}, stringHash = 0, wl = 0, oldWord = 0;
    U lower4 = 0, recent = 0, punct = 0, last3 = 0, wlen = 0, pattern = 0;
    U positions[65536];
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
        Bucket &b = table[h & ((1u << 25) - 1)];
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
        U normal = alpha ? lower : byte == 10 ? 32 : byte;
        if (!alpha && word) {
            if (wlen > 3)
                oldWord = word;
            wl = wl * 16 + (wlen & 15);
        }
        for (int i = 15; i > 0; i--)
            clean[i] = clean[i - 1] * 311 + normal;
        if (normal != 32)
            stringHash = stringHash * 256 + normal;
        lower4 = lower4 * 256 + lower;
        if (alpha) {
            word = word * 31 + lower;
            wlen++;
        } else if (word) {
            last3 = last2;
            wlen = 0;
            last2 = last;
            last = word;
            word = 0;
        }
        classes = classes * 16 + (alpha                     ? (byte >= 97 ? 1 : 2)
                                  : byte == 32              ? 3
                                  : byte == 10              ? 4
                                  : byte >= 48 && byte < 58 ? 5
                                                            : 6 + (byte >> 5));
        if ((classes & 15) != (pattern & 15))
            pattern = pattern * 16 + (classes & 15);
        if (!alpha && byte > 32 && !(byte >= 48 && byte <= 57))
            punct = punct * 256 + byte;
        recent = recent * 8 + ((byte >> 5) & 7);
        space = space * 2 + (byte == 32);
        line = byte == 10 ? 0 : line + 1;
        buffer[(pos++) & mask] = byte;
    }

    unsigned remap(U x) {
        if (pic || binary)
            return x;
        // Group newline with space in the bit tree. The swap is its own inverse.
        if (x == 10)
            return 33;
        if (x == 33)
            return 10;
        return x;
    }
    template <class Coder> unsigned char process(Coder &coder, unsigned input = 0) {
        if (!pic)
            ppm.predict();
        input = remap(input);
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
                    (a >> 4) * 65536 + (b >> 4) * 4096 + (c >> 4) * 256 + (d >> 4) * 16 + (e >> 4),
                    word * 31 + last3,
                    word * 31 + last * 131 + last2,
                    last * 257 + a,
                    word * 137 + punct % 256,
                    lower4,
                    lower4 & 65535,
                    pattern & 65535,
                    pattern * 257 + a,
                    recent & 32767,
                    recent & 0xffffff,
                    (recent & 0x3ffff) * 256 + a,
                    (a * 256 + b) * 16 + (c >> 4),
                    (wlen * 256 + a) * 256 + b,
                    a * 256 + e,
                    (pos - positions[word & 65535]) >> 5,
                    (line * 256 + a) * 256 + b,
                    clean[2],
                    clean[3],
                    clean[4],
                    clean[5],
                    clean[6],
                    clean[8],
                    clean[11],
                    word * 31 + oldWord,
                    word * 31 + last3 * 131 + last2,
                    word * 31 + last * 131 + last3,
                    word * 31 + last * 131 + last2 * 211 + last3,
                    (wl & 255) * 65536 + h[2],
                    (wl & 4095) * 256 + a,
                    word * 31 + (wl & 255),
                    line * 65536 + h[2],
                    stringHash};
        if (word)
            positions[word & 65535] = pos;
        if (binary) {
            // Replace text features with two- and four-byte record strides.
            U phase = pos & 3;
            U bin[] = {
                d,     back(8),         d * 256 + back(8), d * 256 + a,          b * 256 + d,
                phase, phase * 256 + a, phase * 256 + d,   phase * 65536 + h[2], back(6) * 256 + b};
            U other[] = {back(8) * 256 + a,
                         back(16),
                         back(6),
                         back(8) * 256 + back(16),
                         b * 256 + d,
                         b * 256 + back(6),
                         h[2] * 256 + d,
                         a * 256 + back(6),
                         phase * 256 + b,
                         phase * 256 + (a >> 4),
                         pos % 8,
                         pos % 8 * 256 + a,
                         pos % 8 * 256 + b,
                         pos % 16 * 256 + a,
                         back(4) * 65536 + h[2],
                         a * 256 + back(16)};
            for (int i = 0; i < 16; i++)
                ctx[24 + i] = other[i] + 0x72fa63;
            for (int i = 0; i < 8; i++) {
                ctx[40 + i] = back(2 * i + 2) * 257 + back(2 * i + 4);
                ctx[48 + i] = back(2 * i + 2) * 257 + a;
            }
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
                for (int j = 0; j < (pic ? 24 : N); ++j) {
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
                if (!pic) {
                    float rn = ppm.prob[prefix * 2 + 1] / ppm.prob[prefix];
                    x[D - 8] = odds[int(4096 * rn + .5f)];
                    x[D - 7] = (rn - .5f) * 4;
                    x[D - 6] = x[D - 8] * (order < 4);
                    x[D - 5] = x[D - 8] * (order >= 4);
                }
                if (length) {
                    float sign = ((remap(buffer[match & mask]) >> s) & 1) ? 1.f : -1.f;
                    x[D - 4] = sign * logs[std::min(255u, length)];
                    x[D - 3] = sign * 3;
                    x[D - 2] = length >= 8 ? sign * 4 : 0;
                }
                x[D - 1] = 1;
                x[D - 9] = float(order) * .25f;
                x[D - 10] = float(s) * .15f;
                x[D - 11] = length > 0;
                x[D - 12] = float(wlen & 7) * .125f;
                x[D - 13] = binary;
                x[D - 14] = pic;
                U m = length ? std::min(7, 32 - __builtin_clz(length)) : 0;
                // Choose one expert per context family, then blend their
                // scores by longest active order, match length and bit.
                U id[M] = {a,
                           256 + prefix,
                           512 + 8 * order + unsigned(s),
                           640 + order * 8 + m,
                           768 + (classes & 4095),
                           4864 + ((a >> 4) * 128 + (b >> 4) * 8 + s),
                           9216 + (order * 256 + prefix),
                           12000 + (a * 8 + s),
                           14200 + ((h[2]) & 4095),
                           19000 + ((a * 256 + prefix) & 8191),
                           28000 + ((classes & 255) * 8 + s),
                           30100 + ((word * 61 + a) & 4095),
                           34300 + (order * 256 + a),
                           37000 + (recent & 4095),
                           41200 + (wlen & 31) * 8 + s,
                           41600 + (prefix * 16 + (classes & 15))};
                if (pic) {
                    for (int j = 0; j < M; j++)
                        id[j] = 46000 + j * 256 +
                                (j == 0   ? near
                                 : j == 1 ? near & 31
                                          : id[j] & 255);
                }
                float *blend = mix2[order * 64 + m * 8 + s + (binary ? 1024 : pic ? 2048 : 0)];
                // Add independent corrections for prefix and byte histories.
                float *b2 = mix3[prefix * 16 + (a >> 4)];
                float *b3 = mix4[((a << 4) ^ b) & 4095];
                float z[M], sum = 0;
                for (int j = 0; j < M; ++j) {
                    z[j] = std::clamp(mixers[id[j]].dot(x), -12.f, 12.f);
                    sum += (blend[j] + b2[j] + b3[j]) * z[j];
                }
                float initial = squash(sum);
                int bin = std::clamp(int(16 + sum * 1.7f), 0, 31);
                float &correct = calibrate[(a << 8) + prefix][bin];
                float &corr = adjust[(order << 11) + (s << 8) + prefix][bin];
                float p = squash(sum + (correct + corr));
                unsigned p0 = std::clamp(int((1 - p) * 65536 + .5f), 1, 65535);
                unsigned bit = coder.bit(p0, (input >> s) & 1);
                correct += ((bit - p) - correct * .002f) * .04f;
                corr += ((bit - p) - corr * .002f) * .04f;
                // Train both layers only after the real bit is known.
                for (int j = 0; j < M; ++j) {
                    // Combine each expert's own error with the gradient
                    // of the final prediction through its mixing weight.
                    float local = (bit - squash(z[j]));
                    float joint = (bit - p) * (blend[j] + b2[j] + b3[j]);
                    mixers[id[j]].train(x,
                                        (local + 60.f * joint) * .0003f * (j < 4 ? 0.65f : 1.1f));
                    float delta = z[j] * (bit - initial) * .00012f;
                    blend[j] += delta;
                    b2[j] += delta;
                    b3[j] += delta;
                }
                for (int j = 0; j < (pic ? 24 : N); ++j) {
                    rows[j]->tree[pic && j >= 12 ? 0 : path - 1].update(bit);
                    if (states[j]) {
                        State &v = *states[j];
                        v.age = std::min(v.age + 1, 400);
                        v.p += (bit - v.p) / (v.age + 4);
                    }
                }
                if (length && ((remap(buffer[match & mask]) >> s) & 1) != int(bit))
                    length = 0;
                path = 2 * path + bit;
                prefix = 2 * prefix + bit;
            }
        }
        U byte = prefix - 256;
        if (!pic)
            ppm.update(byte);
        byte = remap(byte);
        remember(byte);
        return byte;
    }
};

struct File {
    const char *name;
    unsigned int size;
};

#include "files.inc"

constexpr unsigned int corpus_size() {
    unsigned int total = 0;
    for (const File &file : files)
        total += file.size;
    return total;
}

// Keep the large zero-initialized model in BSS, outside the function template.
static Model corpus_model;

// The encoder starts with the source bytes, the decoder with a zeroed buffer.
// Both follow the same schedule and the encoder checks the inverse transform.
template <bool encoding, class Coder> bool process_corpus(Coder &coder, unsigned char *data) {
    Model &model = corpus_model;
    Geo geo;
    for (const auto &file : files) {
        model.start_file(file.name);
        const bool seismic = std::strcmp(file.name, "geo") == 0;
        for (unsigned offset = 0; offset < file.size;) {
            unsigned width = 1;
            U result;
            if (seismic && Geo::sample(offset)) {
                if (file.size - offset < 4)
                    return false;
                width = 4;
                U raw = 0;
                if constexpr (encoding)
                    for (unsigned j = 0; j < 4; ++j)
                        raw = raw * 256 + data[j];
                result = geo.process(coder, raw);
            } else {
                result = model.process(coder, encoding ? data[0] : 0);
            }
            for (unsigned j = width; j-- > 0;) {
                unsigned char byte = result & 255;
                if constexpr (encoding) {
                    if (data[j] != byte)
                        return false;
                } else
                    data[j] = byte;
                result >>= 8;
            }
            offset += width;
            data += width;
        }
    }
    return true;
}
inline unsigned digest(const unsigned char *data) {
    U hash = 2166136261u;
    for (unsigned i = 0; i < corpus_size(); ++i)
        hash = (hash ^ data[i]) * 16777619u;
    return hash;
}
