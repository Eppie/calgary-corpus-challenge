#pragma once

#include <algorithm>
#include <cstdint>
#include <cmath>
#include <cstring>
#include <cstdio>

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
    // High byte for the larger count, four bits for the other count,
    // one bit for the majority symbol and three for the last observations.
    std::uint16_t code;
    int n(U bit) const { return bit == (code >> 3 & 1) ? code >> 8 : code >> 4 & 15; }
    void update(U obs) {
        U bit = obs;
        U a = std::min(255, n(bit) + 1), b = n(bit ^ 1);
        if (b > 5)
            b = std::min(7 + U(b * .41f), b);
        if (b > a) {
            U t = a;
            a = b;
            b = t;
            bit ^= 1;
        }
        code = (a << 8) + (b << 4) + (bit << 3) + ((code * 2 + obs) & 7);
    }
};
// Each bucket holds all 15 prefixes of a four-bit tree.
struct Bucket {
    std::uint16_t tag;
    Counts tree[15];
};
constexpr int N = 106, D = N * 4 + 56, M = 40;
// N bit histories contribute four features each. The last 16 slots
// include byte predictions, match strength and context metadata.
// The 32 slots before them hold two features for each run map, and
// the first two of the eight before those hold the word prediction.
// M logistic regressions run per bit. Pad each row for SIMD loads.
// Use eight independent accumulators so compilers can vectorize the
// inner loops without reassociating sums. The reduction order is fixed.
template <int S> float dot(float *g, const float *w, float a, const float *e) {
    float v[8] = {};
    for (int i = 0; i < S; i += 8)
        for (int j = 0; j < 8; j++) {
            v[j] += e[i + j] * w[i + j];
            if (g)
                g[i + j] += e[i + j] * a;
        }
    return ((v[0] + v[4]) + (v[1] + v[5])) + ((v[2] + v[6]) + (v[3] + v[7]));
}
static_assert(D % 8 == 0);
struct State {
    float p;
    int age;
};
// A byte trie makes a second prediction by partial matching. Visit
// longer histories first and add their predictions to those from shorter suffixes.
// prob[256..511] contains the byte distribution. Its binary tree gives
// conditional bit probabilities for every partial byte.
struct Ppm {
    struct Node {
        U next, child;
        unsigned char value, count;
    };
    static constexpr int depth = 10;
    // Fixed capacity for the transformed Calgary corpus.
    static constexpr U capacity = 8100000;
    Node nodes[capacity];
    U active[depth + 1], available = 0;
    float prob[512];
    int limit = 0;
    void predict(float rate = 2.74f) {
        std::memset(prob + 256, 0, 256 * sizeof(float));
        float mass = 1;
        for (int i = limit; i >= 0; i--) {
            int total = 0, unique = 0, ones = 0;
            for (U j = nodes[active[i]].child; j; j = nodes[j].next) {
                auto &n = nodes[j];
                ++unique;
                total += n.count;
                ones += n.count == 1;
            }
            if (!unique)
                continue;
            float esc = rate * (ones + .5f * (unique - ones));
            if (unique == 1)
                esc *= .434f;
            float scale = mass / (total - .25f * unique + esc);
            for (U j = nodes[active[i]].child; j; j = nodes[j].next) {
                auto &n = nodes[j];
                prob[256 + n.value] += scale * (n.count - .82f);
            }
            mass = std::max(1e-20f, scale * esc);
        }
        for (int j = 256; j < 512; j++)
            prob[j] += mass / 256;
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
    struct Filter {
        int n;
        double decay, step, scale;
        bool logistic;
        double p[80][80] = {}, x[80] = {}, w[80] = {};
        double avg = 2000, pred = 0, mass = 0, weight = .2;
        double cdf(double edge) {
            double z = (edge - pred) / avg;
            return logistic ? 1 / (1 + std::exp(-z / scale))
                            : .5 + .5 * z / std::sqrt(z * z + scale);
        }
        // Recursive least squares with exponential forgetting. Update the two
        // triangles together to preserve symmetry. Scale the weight of an
        // observation by recent signal power and reduce it for outliers.
        void update(double error, double v) {
            double y[80] = {}, ratio = avg / 2000, start = decay * ratio * ratio, den = start;
            for (int j = 0; j < n; j++) {
                for (int k = 0; k < n; k++)
                    y[j] += p[j][k] * x[k];
                den += x[j] * y[j];
            }
            den += start * std::abs(error) / avg;
            for (int j = 0; j < n; ++j) {
                double t = y[j] / den;
                w[j] += error * t;
                for (int k = 0; k <= j; k++)
                    p[k][j] = p[j][k] = (p[j][k] - t * y[k]) / decay;
            }
            for (int j = n - 1; j; j--)
                x[j] = x[j - 1];
            x[0] = v;
            avg += step * (std::min(64 * avg, std::abs(error)) - avg);
        }
    } filters[5] = {{36, .988, .06, .625, true},
                    {7, .925, .15, .625, true},
                    {80, .997, .06, .65, true},
                    {2, .82, .5, 1.4, false},
                    {20, .97, .2, .65, true}};
    Geo() {
        for (auto &f : filters)
            for (int i = 0; i < f.n; ++i)
                f.p[i][i] = 1e-07;
    }
    template <class Coder> unsigned process(Coder &coder, unsigned raw) {
        for (auto &f : filters) {
            f.pred = 0;
            for (int j = 0; j < f.n; ++j)
                f.pred += f.w[j] * f.x[j];
        }
        int v = unpack(raw);
        int lo = -77823, hi = 77823;
        double l = 0, r = 1;
        // Split the ordered grid at the probability mass of the midpoint.
        // The shortest predictor keeps probability in the tails.
        while (lo < hi) {
            int mid = lo + (hi - lo) / 2;
            double q = 0;
            for (auto &f : filters)
                q += f.weight * f.cdf(.5 * (value(mid) + value(mid + 1)));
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
        // Use the probability assigned to the exact grid cell to move
        // each weight toward its posterior. A small uniform share keeps
        // all five filters available when the signal changes.
        double total = 0;
        for (auto &f : filters) {
            f.mass = f.cdf(.5 * (v + value(lo + 1))) - f.cdf(.5 * (v + value(lo - 1)));
            total += f.weight * f.mass;
            f.update(v - f.pred, v);
        }
        for (auto &f : filters)
            f.weight = .985 * f.weight * (1 + .35 * (f.mass / total - 1)) + .015 / 5;
        return pack(v);
    }
};

// Online byte LSTM with sparse N-gram input weights.
struct RNN {
    static_assert(sizeof(float) == 4 && sizeof(U) == 4);
    // Hidden width, three gate vectors, backpropagation window and number of
    // input embeddings. Both passes reduce in blocks of eight floats.
    static constexpr int H = 512, K = 3 * H, T = 48, Q = 14;
    static constexpr U rowCount = (1u << 16) + 256;
    struct Frame {
        U ids[Q];
        float x[K], h[H], c[H], err[256], d[K];
    } f[T + 1];
    // The object files train on the last 16 bytes after every 8 with
    // slower matrix steps. Text trains on the last 48 bytes after every 16.
    // The window and its stride start small and grow over the first
    // 30000 bytes of text.
    int window = 12, stride = 4, seen = 0;
    float slow = .7f;
    // Store the high half of a binary32 value with rounding. Access the
    // bit pattern through memcpy so the same code works on GCC and Clang.
    struct BFloat16 {
        std::uint16_t top;
        operator float() const {
            U bits = U(top) << 16;
            float x;
            std::memcpy(&x, &bits, 4);
            return x;
        }
        void operator=(float x) {
            U bits;
            std::memcpy(&bits, &x, 4);
            top = (bits + 32768) >> 16;
        }
    };
    struct Row {
        BFloat16 w[K], v[K];
        void step(float *e, float rate) {
            for (int i = 0; i < K; ++i) {
                v[i] = v[i] * .9999f + e[i] * e[i];
                w[i] = w[i] + rate * e[i] / std::sqrt(5e-05f + v[i]);
            }
        }
    };
    Row *rows = nullptr;
    // Exponentially weighted gradient moments for the recurrent and output
    // matrices. Embeddings instead update only the rows that were used.
    template <int Size> struct Mat {
        float w[Size], m[Size], v[Size];
        // Accumulate one row in reverse time order, then apply it.
        // No full gradient matrix has to cross the cache on each step.
        void step(const Frame *f, int window, float slow) {
            constexpr int S = Size / H;
            for (int y = 0; y < H; y++) {
                alignas(64) float g[S] = {};
                for (int n = window; n > 0; --n) {
                    const float *e = S == K ? f[n].d : f[n].err;
                    float h = f[n - (S == K)].h[y];
                    for (int j = 0; j < S; j++)
                        g[j] += h * e[j];
                }
                for (int j = 0; j < S; j++) {
                    int i = y * S + j;
                    float a = std::clamp(g[j], -5.f, 5.f);
                    m[i] += .5f * (a - m[i]);
                    v[i] += .00025f * (a * a - v[i]);
                    w[i] += slow * (S == K ? .001f : .00175f) * (m[i] + .5f * (a - m[i])) /
                            std::sqrt(v[i] + .00001f);
                }
            }
        }
    };
    static constexpr int W = 256;
    Mat<H * K> r;
    Mat<H * W> o;
    int t = 0;
    U seed, initial;
    float pred[512];
    float noise() {
        seed = seed * 1664525 + 1013904223;
        return float(seed >> 8) / 16777216.f - .5f;
    }
    RNN(U value) : initial(value) { initialize(); }

    ~RNN() { delete[] rows; }
    void initialize() {
        // Discard the language model before the object files.
        if (rows) {
            delete[] rows;
            rows = nullptr;
            std::memset(f, 0, sizeof f);
            std::memset(&r, 0, sizeof r);
            std::memset(&o, 0, sizeof o);
            t = 0;
        }
        seed = initial;
        rows = new Row[rowCount]();
        for (int i = 0; i < 256; i++)
            for (auto &x : rows[i].w)
                x = noise() * .6f;
        for (auto &x : r.w)
            x = noise() * .16f;
        for (auto &x : o.w)
            x = noise() * .16f;
    }
    // Matrix rows are contiguous. The two passes use the same FP32
    // reductions regardless of optimization level.
    template <int S> static void forward_mat(int count, const float *h, const float *w, float *b) {
        for (int i = 0; i < count; i++)
            for (int j = 0; j < S; j++)
                b[j] += w[i * S + j] * h[i];
    }
    static float tanh1(float x) {
        x = std::clamp(x, -4.f, 4.f);
        float v = x * x;
        return std::clamp(x * (945 + v * (105 + v)) / (945 + v * (420 + v * 15)), -.9995f, .9995f);
    }
    static float sig(float x) { return .5f + .5f * tanh1(.5f * x); }
    // Embed the previous bytes and word contexts. Gate order is candidate,
    // forget and output. The input gate is one minus the forget gate.
    // The softmax tree supplies conditional bit odds.
    void forward(const U *ctx, U index) {
        Frame &a = f[t];
        Frame &b = f[++t];
        constexpr U order[][Q] = {{1, 14, 15, 16, 17, 24, 25, 28, 40, 41, 42, 43, 44, 45},
                                  {1, 2, 3, 4, 14, 5, 15, 6, 16, 24, 25, 26, 27, 28},
                                  {1, 2, 3, 14, 15, 16, 19, 24, 25, 30, 41, 42, 43, 47},
                                  {1, 2, 14, 15, 16, 17, 25, 26, 28, 40, 41, 42, 59, 60}};
        for (int i = 0; i < Q; i++) {
            // Salt each network's embedding map to decorrelate collisions.
            U key = ctx[order[index][i]] + i * 0x9e3779b9u + initial * 53323;
            key = (key ^ (key >> 16)) * 0x7feb352d;
            b.ids[i] = i == 0 ? ctx[1] : 256 + ((key ^ (key >> 15)) & ((1 << 16) - 1));
            for (int j = 0; j < K; j++)
                b.x[j] = (i ? b.x[j] : 0) + rows[b.ids[i]].w[j];
        }
        forward_mat<K>(H, a.h, r.w, b.x);
        for (int j = 0; j < H; j++) {
            float *g = b.x + j;
            g[0] = tanh1(g[0]);
            // Spread the initial forget bias so cells start with a range of
            // time constants.
            g[H] = sig(g[H] + (3.f * j / 511 - .5f));
            g[2 * H] = sig(g[2 * H]);
            b.c[j] = g[H] * a.c[j] + (1 - g[H]) * g[0];
            b.h[j] = tanh1(b.c[j]) * g[2 * H];
        }
        for (float &v : b.err)
            v = 0;
        forward_mat<W>(H, b.h, o.w, b.err);
        // Use the double libm functions before narrowing to float. The
        // single-precision variants can round differently across systems.
        for (int j = 0; j < 256; j++)
            pred[256 + j] = std::exp(double(std::clamp(b.err[j], -30.f, 30.f)));
        for (int j = 255; j >= 1; j--)
            pred[j] = pred[2 * j] + pred[2 * j + 1];
        for (int j = 0; j < W; j++)
            b.err[j] = -pred[256 + j] / pred[1];
    }
    // Accumulate gradients backwards through a window only after decoding
    // its final target. Carry the hidden and cell states to the next window.
    void update(U target) {
        f[t].err[target] += 1;
        // For text, move half of each tree node's error toward the error
        // of the probability that was actually coded for that bit. The
        // network then also learns what the other models still miss.
        if (t < window)
            return;
        float dh[H] = {}, dc[H] = {};
        for (int m = window; m >= 1; --m) {
            auto &a = f[m - 1];
            auto &b = f[m];
            float *d = b.d;
            for (int j = 0; j < H; ++j)
                dh[j] += dot<W>(nullptr, o.w + j * W, 0, b.err);
            for (int j = 0; j < H; ++j) {
                auto *g = b.x + j;
                float z = tanh1(b.c[j]);
                dc[j] = std::clamp(dc[j] + dh[j] * g[2 * H] * (1 - z * z), -4.f, 4.f);
                d[j] = dc[j] * (1 - g[H]) * (1 - g[0] * g[0]);
                d[j + H] = dc[j] * (a.c[j] - g[0]) * g[H] * (1 - g[H]);
                d[j + 2 * H] = dh[j] * z * g[2 * H] * (1 - g[2 * H]);
                dc[j] *= g[H];
            }
            for (int j = 0; j < H; ++j)
                dh[j] = dot<K>(nullptr, r.w + j * K, 0, d);
            for (int i = 0; i < Q; ++i)
                rows[b.ids[i]].step(d, i == 0 ? .17f : .07f);
        }
        r.step(f, window, slow);
        o.step(f, window, slow);
        // Keep the newest frames for the next update. Their own targets
        // are already learned, so only later errors flow through them.
        t = window - stride;
        std::memmove((void *)f, (void *)(f + stride), sizeof(Frame) * (t + 1));
        for (int n = 1; n <= t; n++)
            std::memset(f[n].err, 0, sizeof f[n].err);
        if (window != 16) {
            stride = std::min(16, 4 + (seen += stride) / 2500);
            window = 3 * stride;
        }
    }
};

// Count the extension words of a 68000 instruction and name what each one
// holds: 1 immediate, 3 index, 4 absolute, 5 PC-relative, 6 branch, 7 register
// mask or frame size, 8+n displacement from address register n.
inline int operand(int m, int words, unsigned char *k) {
    int r = m & 7;
    m >>= 3;
    k[0] = k[1] = m == 5 ? 8 + r : m == 6 ? 3 : r == 4 ? 1 : r > 1 ? 5 : 4;
    return m < 5 ? 0 : m < 7 ? 1 : r == 1 ? 2 : r == 4 ? words : r < 4;
}
inline int ext68(U w, unsigned char *k) {
    int t = w >> 12, m = w & 63, z = w >> 6 & 3, n;
    int words = z == 2 || (z == 3 && (0x2a00 >> t & 1) && (w & 256)) ? 2 : 1;
    if (t == 0) {
        if (w & 256)
            return m >> 3 == 1 ? (*k = 1) : operand(m, 1, k);
        k[0] = k[1] = 1;
        n = (w >> 9 & 7) == 4 ? 1 : words;
        return m == 60 ? n : n + operand(m, words, k + n);
    }
    if (t < 4) {
        words = 1 + (t == 2);
        n = operand(m, words, k);
        return n + operand((w >> 3 & 56) | (w >> 9 & 7), words, k + n);
    }
    if (t == 6)
        return w & 255 ? 0 : (*k = 6, 1);
    if (t == 7 || t == 10 || t == 15 || (t == 14 && z < 3) || (w & 0xfff8) == 0x4e70)
        return 0;
    if ((t == 5 && z == 3 && m >> 3 == 1))
        return *k = 6, 1;
    if ((w & 0xfff8) == 0x4e50)
        return *k = 7, 1;
    if ((w & 0xfb80) == 0x4880 && m > 7)
        return *k = 7, 1 + operand(m, 1, k + 1);
    return operand(m, words, k);
}
// A word-level network. At the end of each word it reads the LSTM states
// and the last three words and scores every word seen so far. Words that
// agree with the letters read since then give the next byte. The byte
// model q spells the words that are new.
struct Words {
    static constexpr int V = 32768, H = 48, S = 4 * RNN::H;
    static constexpr U oV = H * S, oB = oV + V * H, oE = oB + V, oR = oE + (2 * V + 65536) * H, P = oR + 24;
    float w[P], m[P], v[P], g[P], beta = 1, beta2 = 1;
    unsigned char name[V][24], age[8][V], word[24];
    U order[V], when[V], count = 0, prev = 0, last = 0, len = 0, lo = 0, hi = 0, batch = 0, clock = 0, seed = 7;
    U target[8], row[8][3];
    float rest = 0, path[256], prob[512], p[V], saved[8][V], h[8][H], in[8][S], first[256];
    Words() {
        for (U i = 0; i < oB; i++) {
            seed = seed * 1664525 + 1013904223;
            w[i] = (float(seed >> 8) / 8388608 - 1) * .08f;
        }
        p[0] = 1;
    }
    static bool letter(U c) { return (c | 32) - 97 < 26; }
    void update(U at, int n, float rate) {
        for (U i = at; i < at + n; i++) {
            m[i] = .9f * m[i] + .1f * g[i];
            v[i] = .999f * v[i] + .001f * g[i] * g[i];
            w[i] -= m[i] * rate / (std::sqrt(v[i]) + 1e-6f);
            g[i] = 0;
        }
    }
    // One Adam step on the last eight words. The step covers every word
    // seen, the dense layer at a twentieth of the rate, and the embedding
    // rows that were used.
    void train() {
        int n = count + 1;
        for (int b = 0; b < 8; b++) {
            float *e = saved[b], d[H] = {};
            e[target[b]] -= 1;
            for (int i = 0; i < n; i++) {
                g[oB + i] += e[i];
                g[oR + age[b][i]] += e[i];
                if (std::fabs(e[i]) > 1e-4f)
                    for (int k = 0; k < H; k++) {
                        d[k] += w[oV + i * H + k] * e[i];
                        g[oV + i * H + k] += h[b][k] * e[i];
                    }
            }
            for (int i = 0; i < H; i++) {
                d[i] *= 1 - h[b][i] * h[b][i];
                for (int k = 0; k < S; k++)
                    g[i * S + k] += in[b][k] * d[i];
                for (U r : row[b])
                    g[oE + r * H + i] += d[i];
            }
        }
        beta *= .9f;
        beta2 *= .999f;
        float rate = std::sqrt(std::max(1 - beta2, .001f)) * .003f / (1 - beta);
        update(0, oV, rate * .05f);
        update(oV, n * H, rate);
        update(oB, n, rate);
        update(oR, 24, rate);
        for (auto &b : row)
            for (U r : b)
                update(oE + r * H, H, rate);
    }
    // The byte c has just been read and the networks have seen it.
    void step(U c, const RNN *net, const float *q) {
        if (letter(c)) {
            if (!len) {
                lo = 0;
                hi = count;
            }
            rest = std::max(path[c], 1e-30f);
            // Narrow the sorted range to the words that continue with c.
            if (len < 24) {
                while (lo < hi && name[order[lo]][len] < c)
                    lo++;
                U e = lo;
                while (e < hi && name[order[e]][len] == c)
                    e++;
                hi = e;
            } else
                hi = lo;
            len++;
        } else {
            if (len) {
                U id = len < 24 && lo < hi && !name[order[lo]][len] ? order[lo] : 0;
                if (count) {
                    target[batch] = id;
                    std::memcpy(saved[batch], p, (count + 1) * 4);
                    if (++batch == 8) {
                        train();
                        batch = 0;
                    }
                }
                prev = last;
                last = id;
                if (!id && len < 24 && count < V - 1) {
                    // A new word. Its letters are the last len bytes before c.
                    last = ++count;
                    for (U i = count - 1; i > lo; i--)
                        order[i] = order[i - 1];
                    order[lo] = last;
                    std::memcpy(name[last], word, len);
                }
                when[last] = ++clock;
                len = 0;
            }
            // Score again after every separator: the networks have now read it.
            if (clock) {
                float *x = in[batch], *y = h[batch], top = -1e30f, sum = 0;
                U *r = row[batch];
                r[0] = last;
                r[1] = V + prev;
                r[2] = 2 * V + ((prev * 0x2545f491u + last + 1) * 0x9e3779b1u >> 16);
                for (int k = 0; k < 4; k++)
                    std::memcpy(x + k * RNN::H, net[k].f[net[k].t].h, sizeof net[k].f[0].h);
                for (int i = 0; i < H; i++) {
                    float e = dot<S>(nullptr, w + i * S, 0, x);
                    for (int k = 0; k < 3; k++)
                        e += 2 * w[oE + r[k] * H + i];
                    y[i] = float(1 - 2 / (std::exp(2. * e) + 1));
                }
                // Recently used words get a learned bonus by the log of their age.
                for (U i = 0; i <= count; i++) {
                    U a = when[i] ? std::min(23, 32 - __builtin_clz(clock + 1 - when[i])) : 0;
                    age[batch][i] = a;
                    p[i] = 2 * w[oR + a] + w[oB + i] + dot<H>(nullptr, w + oV + i * H, 0, y);
                    top = std::max(top, p[i]);
                }
                for (U i = 0; i <= count; i++)
                    sum += p[i] = float(std::exp(double(std::max(p[i] - top, -30.f))));
                std::memset(first, 0, sizeof first);
                for (U i = 0; i <= count; i++) {
                    p[i] /= sum;
                    if (i)
                        first[name[i][0]] += p[i];
                }
            }
        }
        if (letter(c) && len <= 24)
            word[len - 1] = c;
        // The next byte. Unknown words follow q with the weight p[0].
        float a[256] = {}, t = rest, end = 0, let = 0;
        for (int i = 0; i < 256; i++)
            if (letter(i))
                let += q[i];
        for (U i = lo; len && i < hi; i++) {
            float x = p[order[i]];
            t += x;
            (name[order[i]][len] ? a[name[order[i]][len]] : end) += x;
        }
        for (int i = 0; i < 256; i++) {
            float x = q[i];
            if (len) {
                path[i] = x * rest;
                x = (x * rest + (letter(i) ? a[i] : x * end / (1 - let + 1e-30f))) / t;
            } else {
                path[i] = p[0] * x / (let + 1e-30f);
                if (letter(i))
                    x = first[i] * let + p[0] * x;
            }
            prob[256 + i] = x;
        }
        for (int i = 255; i; i--)
            prob[i] = prob[2 * i] + prob[2 * i + 1];
    }
};
// Recall earlier positions whose network states resemble the present
// ones, and predict the bytes that followed them. The four states are
// folded to 128 signed bytes of length 127. Positions with the same byte
// before them share blocks of 256, and the newest 13 << 8 blocks are kept.
struct Recall {
    static constexpr int K = 128, blocks = 13 << 8, most = 1 << 15;
    signed char v[blocks * 256][K];
    unsigned char next[blocks * 256];
    U before[blocks], now[256], fill[256], used = 0, last = 0, n = 0, when[blocks * 256];
    int score[most];
    float prob[512];
    // The byte c has just been read and the networks have seen it.
    void step(U c, const RNN *net, const float *q) {
        next[last] = c;
        float z[K] = {}, sum = 0, total = .1f;
        signed char a[K];
        for (int k = 0; k < 4; k++) {
            auto h = net[k].f[net[k].t].h;
            for (int i = 0; i < RNN::H; i++)
                z[i % K] += h[i];
        }
        for (float x : z)
            sum += x * x;
        sum = 127 / std::sqrt(sum + 1e-20f);
        for (int i = 0; i < K; i++)
            a[i] = std::round(z[i] * sum);
        for (int i = 0; i < 256; i++)
            prob[256 + i] = .1f * q[i];
        // Score the newest positions by similarity less a charge for age.
        // A weight halves for each 232 below the best score.
        int top = -1 << 30, m = 0;
        for (U s = now[c]; s && used - s < blocks && m < most - 255; s = before[s % blocks])
            for (U j = s % blocks * 256, e = j + (s == now[c] ? fill[c] : 256); j < e; j++) {
                int d = 0;
                for (int i = 0; i < K; i++)
                    d += a[i] * v[j][i];
                top = std::max(top, score[m++] = (d - 80 * (32 - __builtin_clz(n - when[j]))) * 256 + next[j]);
            }
        while (m--) {
            U x = (top - score[m]) / 59392;
            if (x < 31) {
                float y = 1.f / (1u << x);
                prob[256 + (score[m] & 255)] += y;
                total += y;
            }
        }
        for (int i = 0; i < 256; i++)
            prob[256 + i] /= total;
        for (int i = 255; i; i--)
            prob[i] = prob[2 * i] + prob[2 * i + 1];
        // Store this position in the block of its byte, or in a new block
        // that replaces the oldest one.
        if (!now[c] || used - now[c] >= blocks || fill[c] == 256) {
            before[++used % blocks] = now[c];
            now[c] = used;
            fill[c] = 0;
        }
        last = now[c] % blocks * 256 + fill[c]++;
        std::memcpy(v[last], a, K);
        when[last] = n++;
    }
};
struct Model {
    // Operand kinds of the current instruction and the last two operands of
    // each kind.
    unsigned char kinds[8] = {};
    U nk = 0, lastv[16] = {}, lastv2[16] = {}, prior4 = 0, prior5 = 0, prior6 = 0;
    // Open forward branches of the obj2 stream, and a pending literal.
    U open[64] = {}, opened = 0, second = 0, literal = 0;
    // VAX instruction walk for the first object file: bytes left in an
    // operand extension or branch displacement, operands left, operand
    // index, opcode history and a hash of the instruction so far.
    U vext = 0, vleft = 0, vbr = 0, vk = 0, vop = 256, vh1 = 0, vh2 = 0, vih = 0, vspec = 0;
    // Instructions since each branch opened, procedure number, frame size,
    // hash of the basic block, last call, rolling opcode hash, last MOVEM
    // mask reversed, zero bytes, the last operands of each opcode and the
    // recent operands of each kind.
    U age[64] = {}, proc = 0, block = 0, call = 0, ops = 0, zeros = 0;
    U past[65536] = {};
    State pixel[8][65536] = {};
    bool geoFile = false;
    static constexpr U networks = 4;
    RNN net[networks] = {1962, 3188, 8705, 5748};
    U target = 0;
    // Coded probability of a one for each bit of the previous byte.
    Words words;
    Recall recall;
    Ppm ppm;
    static constexpr U slots = 1u << 22;
    static constexpr U mask = slots - 1;
    // Allocate the main history table separately from the model.
    Bucket *table = new Bucket[1u << 25]();
    // Each run map remembers the last byte that followed a context and
    // how many times in a row it has done so.
    struct Run {
        std::uint16_t tag, time;
        unsigned char byte, count, old, was;
    } runs[1 << 20];
    State runState[16][512][8];
    float mix2[3072][M];
    float mixers[146000 + (8 << 14)][D];
    float acc[146000 + (8 << 14)];
    float mix5[32768][M], mix6[65536][M];
    float mix3[M], mix4[4096][M], mix7[8][65536][M];
    State st[N][2048];
    float logs[256], odds[4097], sigmoid[8193];

    U pos = 0, match = 0, length = 0, word = 0, last = 0, last2 = 0, classes = 0, space = 0,
      line = 0;
    U clean[16] = {}, wl = 0, oldWord = 0;
    U lower4 = 0, recent = 0, punct = 0, last3 = 0, wlen = 0, pattern = 0;
    U positions[65536];
    U index[slots];
    unsigned char buffer[slots];
    bool pic = false, binary = false;

    bool fields = false;

    ~Model() { delete[] table; }
    Model() {
        for (int i = 0; i < 512; i++)
            affinity[i] = float(std::exp(-i / 7.));
        for (int i = 0; i < 256; ++i)
            logs[i] = std::log(i + .25);
        for (int i = 0; i <= 4096; ++i)
            odds[i] = std::log((i + .25) / (4096.25 - i));
        for (int i = 0; i <= 8192; ++i)
            sigmoid[i] = 1. / (1. + std::exp((4096 - i) / 320.));
        for (auto &row : mix2)
            for (float &w : row)
                w = 1.f / 32;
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
        // Keep the more frequently used of two adjacent histories.
        unsigned i = h & ((1u << 25) - 1);
        unsigned tag = (h >> 16) ^ (h & 31);
        Bucket *best = table + i;
        int score = 100000;
        for (unsigned k = 0; k < 2; ++k) {
            auto &b = table[i ^ k];
            if (b.tag == tag)
                return b;
            int weight = b.tree[0].n(0) + b.tree[0].n(1);
            if (weight < score) {
                score = weight;
                best = &b;
            }
            if (!weight)
                break;
        }
        *best = {};
        best->tag = tag;
        return *best;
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

    // One rolling window per fax pixel. The padding supplies zeros
    // above the image. No prediction sees pixels from a later row.
    float affinity[512];
    U bits[4200000], link[4200000], head[65536], now = 50000;
    // Train on each nonblank neighborhood, then replay earlier examples.
    // The decoder can recover every input from the rolling pixel windows.
    struct Fax {
        static constexpr int H = 192, Np = 256;
        using Vec = float[H];
        Vec w[Np], v[H], c, h, o;
        float a[Np], z;
        U seed;
        int l, r, e, n;
        bool drop = false;
        U random() { return seed = seed * 1664525 + 1013904223; }
        // Each network has its own window: e pixels to the left, a bias,
        // columns -l..r on t preceding rows, and 16 local ink counts.
        Fax(U s, int l, int r, int t, int e)
            : seed(s), l(l), r(r), e(e), n(e + 17 + (l + r + 1) * t) {
            for (int k = 0; k < n; k++)
                for (float &x : w[k])
                    x = noise();
            for (auto &row : v)
                for (float &x : row)
                    x = noise() * 1.5f;
            for (float &x : c)
                x = noise();
        }
        float noise() { return float(random() >> 8) * 1.1e-8f - .092f; }
        // Non-ink and ink take values -0.5 and 1. The local ink counts
        // use the decoded bits directly. Early replays hide a tenth of
        // the pixels.
        float forward(const U *p) {
            std::memset(h, 0, sizeof h);
            for (int k = 0; k < n; k++) {
                float x;
                int j = k - e - 1, m = n - 16;
                if (k >= m)
                    x = __builtin_popcount(p[(m - k) * 1728 + (k == m ? -1 : 14)]) * .08f;
                else {
                    int d = j < -1  ? -1 - k
                            : j < 0 ? 0
                                    : r - j % (l + r + 1) - 1728 * (1 + j / (l + r + 1));
                    x = (!d || (p[d] & 1)) ? 1.f : -.5f;
                    if (drop && d && random() >> 8 < 1677722)
                        x = 0;
                }
                a[k] = x;
                if (x)
                    for (int j = 0; j < H; j++)
                        h[j] += x * w[k][j];
            }
            std::memset(o, 0, sizeof o);
            for (int k = 0; k < H; k++) {
                h[k] = std::clamp(h[k], 0.f, 5.f);
                if (h[k])
                    for (int j = 0; j < H; j++)
                        o[j] += v[k][j] * h[k];
            }
            z = 0;
            for (int j = 0; j < H; j++) {
                o[j] = std::clamp(o[j], 0.f, 5.f);
                z += o[j] * c[j];
            }
            return z;
        }
        void train(U b, float rate, Model &m) {
            Vec g, d;
            float delta = (b & 1) - m.squash(z);
            for (int j = 0; j < H; j++) {
                g[j] = o[j] > 0 && o[j] < 5 ? delta * c[j] : 0;
                c[j] += rate * 2 * delta * o[j];
            }
            for (int k = 0; k < H; k++) {
                // dot reads each weight before applying its update.
                float u = h[k] ? dot<H>(v[k], v[k], rate * h[k], g) : 0;
                d[k] = h[k] < 5 ? rate * u : 0;
            }
            for (int k = 0; k < n; k++)
                if (a[k])
                    for (int j = 0; j < H; j++)
                        w[k][j] += a[k] * d[j];
        }
    } fax[12] = {{72, 7, 7, 12, 8}, {99, 10, 5, 14, 6}, {600, 5, 10, 10, 12}, {643, 9, 9, 8, 16}, {124, 4, 4, 20, 4}, {817, 12, 3, 12, 10}, {686, 3, 12, 12, 3}, {357, 6, 6, 16, 6}, {1072, 8, 8, 10, 24}, {1099, 11, 11, 6, 12}, {1600, 7, 4, 18, 8}, {1643, 5, 5, 14, 20}};
    // There are 845,609 nonblank neighborhoods in this page.
    U pool[900000], used = 0;
    void patch(float *x, U near) {
        U i = now;
        U key = near + 256 * ((bits[i - 1] >> 3) & 7) + 2048 * (bits[i - 3456 + 2] & 31);
        // Index matches by the nearby edge shape. Use a shorter chain
        // in flat areas, and skip blank margins entirely.
        U j = head[key];
        link[i] = j;
        head[key] = i;
        bool flat = near == 0 || near == 255;
        if (near == 0 && !(bits[i - 1] & 32767) && !(bits[i - 1728 + 8] & 65535) &&
            !(bits[i - 3456 + 8] & 65535))
            return;
        pool[used++] = now;
        float sum = 0;
        for (int q = 0; q < 12; q++)
            sum += x[q] = 2 * fax[q].forward(bits + now);
        sum /= 24;
        x[D - 8] = std::clamp(sum, -9.f, 9.f) * 6.f;
        x[D - 7] = (squash(sum) - .5f) * 4;
        float v[2] = {};
        int best[2] = {999, 999};
        for (int n = 0; j && n < (flat ? 2250 : 9000); n++, j = link[j]) {
            // Hamming distance weights the central 9 x 4 pixels more
            // heavily. The score never exceeds 20+15+266+108.
            U dif = bits[i - 1] ^ bits[j - 1];
            int score = __builtin_popcount(dif & 1023) * 2;
            int local = __builtin_popcount(dif & 31);
            for (int k = 1728; k <= 1728 * 14; k += 1728) {
                U diff = bits[i - k + 9] ^ bits[j - k + 9];
                score += __builtin_popcount(diff & 524287);
                if (k <= 4 * 1728)
                    local += __builtin_popcount((diff >> 5) & 511);
            }
            U b = bits[j] & 1;
            score += 3 * local;
            best[b] = std::min(score, best[b]);
            v[b] += affinity[score];
        }
        // Give the mixer both the closest match for each bit and a
        // vote from every candidate weighted by its similarity.
        x[D - 16] = std::clamp(float(best[0] - best[1]) * .3f, -6.f, 6.f);
        x[D - 15] = std::clamp(float(std::log((v[1] + 1.e-14) / (v[0] + 1.e-14))), -7.f, 7.f);
        x[D - 6] =
            std::clamp(float(best[0] - best[1]) / (1 + std::min(best[0], best[1])), -2.f, 2.f) * 3;
    }
    U pixel_contexts(Bucket **rows, const U *pixels, int s) {
        U west = bits[now - 1], r = pixels[1] >> s;
        U near = (west & 7) | ((r >> 6 & 31) << 3), wide = (west & 31) | ((r >> 4 & 511) << 5);
        U group[] = {west & 255, r >> 5 & 127, (west & 1) | ((r >> 8 & 1) << 1),
                     (west & 3) | ((r >> 7 & 7) << 2)};
        for (int i = 0; i < 4; i++)
            rows[12 + i] = &lookup(group[i] + (i + 801) * 0x9e3779b9u);
        // Six strip widths at twelve depths. Use separate histories
        // on either side of the page gutter at column 820.
        U v[] = {west & 7, west & 15, west & 31, west & 3, near, wide};
        for (int i = 0; i < 12; i++) {
            r = pixels[i + 1] >> s;
            U a[] = {r >> 8 & 1,   r >> 7 & 7,   r >> 6 & 31,
                     r >> 5 & 127, r >> 4 & 511, r >> 1 & 32767};
            for (int j = 0; j < 6; j++) {
                v[j] = (v[j] << (j * 2 + 1)) + a[j];
                rows[16 + i * 6 + j] = &lookup(((now - 50000) % 1728 < 820) * 819357 + v[j] +
                                               (i * 6 + j + 901) * 0x9e3779b9u);
            }
        }
        return near;
    }

    U skip = 0, prior = 0, prior2 = 0, prior3 = 0, arg = 0, args = 0, modes = 0, op = 0, op2 = 0,
      op3 = 0, group = 0;
    U cursor = 0;
    U header = 0, first = 0, oldfirst = 0, cols = 0, prevline = 0, cline = 0, mode = 0, pair = 0,
      stack = 0, number = 0;
    U tokens = 0, prevword = 0, type = 0, types = 0;
    U prev2line = 0, last4 = 0, last5 = 0, last6 = 0, spaced = 0, letters = 0, history2 = 0;
    U after[65536], seen[65536], salient = 0, older = 0;
    // Indentation, the first word of the line, the last identifier before
    // a colon or assignment, sentence and quote state, the word that last
    // followed each word and the most recent capitalized word.
    U ind = 0, pind = 0, lead = 1, fw = 0, fwl = 1, idh = 0, lastid = 0, kw = 0, lstart = 0;
    U keyw = 0, quote = 0, sent = 0, capw = 0, lastcap = 0, follow[65536];
    void remember(U byte) {
        bool an = (byte | 32) >= 97 && (byte | 32) <= 122;
        if (byte == 10) {
            pind = ind;
            ind = fw = lstart = keyw = 0;
            lead = fwl = 1;
        } else {
            if (lead) {
                if (byte == 32)
                    ind++;
                else if (byte == 9)
                    ind = (ind | 7) + 1;
                else {
                    lead = 0;
                    lstart = byte;
                }
            }
            if (!lead && fwl) {
                if (an)
                    fw = fw * 31 + byte;
                else {
                    if (!fw)
                        fw = byte + 7777;
                    fwl = 0;
                }
            }
        }
        if (an)
            idh = idh * 31 + byte;
        else if (idh) {
            lastid = idh;
            idh = 0;
        }
        if (byte == ':')
            kw = lastid;
        if (byte == ':' || byte == '=')
            keyw = word ? word : last;
        if (byte == ';')
            keyw = 0;
        if (byte == '"')
            quote ^= 1;
        if (an) {
            if (!wlen)
                capw = byte < 97;
            sent = 0;
        } else {
            if (word) {
                follow[last & 65535] = word;
                if (capw)
                    lastcap = word;
            }
            if (byte == '.' || byte == '?' || byte == '!')
                sent = 1;
        }
        if (!line) {
            oldfirst = first;
            first = header = byte;
            mode = 0;
        } else if (line < 3)
            first = first * 256 + byte;
        if (!mode && line < 14) {
            if (byte == ':' || byte < 33 || byte == '(' || byte == '=')
                mode = 1;
            else if (line)
                header = header * 257 + byte;
        }
        if (byte == '(' || byte == '[' || byte == '{')
            stack = stack * 128 + byte;
        if (byte == ')' || byte == ']' || byte == '}')
            stack >>= 7;
        if (byte == 10) {
            prev2line = prevline;
            cols = cols * 256 + line;
            prevline = pos;
            cline = 0;
        }
        if (byte >= 48 && byte <= 57)
            number = number * 11 + byte - 47;
        else
            number = 0;
        if (byte > 32)
            ++cline;

        if (byte == 9 || byte == ',' || byte == ';' || byte == ':')
            pair = pair * 256 + byte;

        // Track 16-bit instruction patterns and probable operand words.
        // These are predictor hints only. Every byte is coded losslessly.
        zeros = zeros * 2 + !byte;
        if (pos >= 2254049 && pos < 2270433) {
            // Per opcode: operand count, plus eight per branch displacement byte.
            static const char *counts = "000000004464332288888811888888884646565633445566@@22333444332C21"
                                        "232323232222222C2221532020002222232323232222222C2221532033441221"
                                        "23232323232323232222111122223C2123232323232323232222111111111111"
                                        "23232323232323232222111122221121::::::::994444444C::992263220000";
            vih = hash(vih + byte + 1);
            if (vext)
                --vext;
            else if (vleft) {
                vspec = byte;
                U m = byte >> 4;
                vext = byte == 143             ? (vop >= 128 && vop < 160 ? 1 : 4)
                       : byte == 159 || m > 13 ? 4
                       : m > 9                 ? (m > 11) + 1
                                               : 0;
                if (m != 4)
                    --vleft, ++vk;
            } else {
                vop = vih = byte;
                vleft = (counts[byte] - 48) % 8;
                vbr = (counts[byte] - 48) / 8;
                vk = 0;
            }
            if (!vext && !vleft) {
                vspec = 0;
                vext = vbr;
                vbr = 0;
                if (!vext)
                    vh2 = vh1, vh1 = vop, vop = 256, vih = 0;
            }
        }
        if (literal) {
            nk = skip = (byte == 63 || byte == 64 || byte == 192 ? 10 : (byte + 2) & ~1u) / 2;
            literal = 0;
        }
        if (binary && ((pos + 1) & 1)) {
            U w = back(1) * 256 + byte;
            if (w == 0x4e56 || w == 0x4e57) {
                prior = prior2 = prior3 = 0;
                cursor = 0;
            }
            ++cursor;
            if (skip) {
                arg = w;
                args = args * 65536 + w;
                U k = kinds[(nk - skip) & 7];
                past[prior] = w;
                lastv2[k] = lastv[k];
                lastv[k] = w;
                --skip;
            } else {
                // Tokens made by the obj2 transform carry no operand.
                const bool code = pos >= 2311157;
                nk = skip = (w & 0xfe00) == 0xda00 || (w & 0xff00) == 0xed00 || w == 0x4e57 ? 0 : ext68(w, kinds);
                proc += w == 0x4e56 || w == 0x4e57;
                ops = (ops << 2) ^ w;
                if (w >> 12 == 6 || (w & 0xfe00) == 0xda00 || (w & 0xff80) == 0x4e80 || w == 0xf000 ||
                    (w & 0xf0f8) == 0x50c8 || w >> 12 == 10 || w == 0x4e75) {
                    if (w >> 12 != 6 && w != 0xf000 && w != 0x4e75)
                        call = w;
                    block = 0;
                }
                block = hash(block + w);
                for (U j = 0; j < opened; j++)
                    age[j]++;
                if (code) {
                    if (w == 0xda5c || w == 0xda5d || w == 0x487a) {
                        literal = w == 0x487a;
                        nk = skip = w == 0xda5c ? 2 : w == 0xda5d ? 4 : 1;
                        std::memset(kinds, 2 - !literal, 8);
                    }
                    if (w == 0xf000) {
                        if (opened > second) {
                            open[opened - 1 - second] = open[opened - 1];
                            age[opened - 1 - second] = age[opened - 1];
                            --opened;
                        }
                    } else {
                        second = 0;
                        if ((w & 0xf0ff) == 0x60fe && opened < 64) {
                            age[opened] = 0;
                            open[opened++] = w >> 8 & 15;
                            second = w != 0x67fe;
                        }
                    }
                }
                if (!code || w != 0xf000) {
                    prior6 = prior5;
                    prior5 = prior4;
                    prior4 = prior3;
                    prior3 = prior2;
                    prior2 = prior;
                    prior = w;
                    modes = modes * 64 + (w & 63);
                }
            }
            op3 = op2;
            op2 = op;
            op = w;
            group = group * 16 + (w >> 12);
        }

        if (length) {
            ++length;
            ++match;
        }
        U lower = byte | 32;
        bool alpha = lower >= 'a' && lower <= 'z';
        U normal = alpha ? lower : byte == 10 ? 32 : byte;
        // The extended histories track vowel classes, preceding words and
        // recent continuations of the same two-byte sequence.
        U cat = alpha                      ? ((0x104111u >> (lower - 'a')) & 1 ? 1 : 2)
                : byte <= 32               ? 3
                : byte >= 48 && byte <= 57 ? 4
                                           : 5 + (byte >> 5);
        type = type * 4 + cat % 4;
        types = types * 16 + cat;
        tokens = tokens * 16 + (normal & 15);

        if (normal == 32)
            spaced = spaced * 256 + back(1);
        if (alpha)
            letters = letters * 31 + lower;

        if (!alpha && word) {
            last6 = last5;
            last5 = last4;
            last4 = last3;
            if (wlen >= 5) {
                older = salient;
                salient = word;
            }
            prevword = prevword * 256 + (word & 255);
        }
        U id = back(1) + 256 * back(2);
        after[id] = after[id] * 256 + byte;
        seen[id] = pos;
        history2 = history2 * 16 + ((byte / 4) & 15);
        if (!alpha && word) {
            if (wlen > 3)
                oldWord = word;
            wl = wl * 16 + (wlen & 15);
        }
        for (int i = 15; i > 0; i--)
            clean[i] = clean[i - 1] * 311 + normal;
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
                    0,
                    0,
                    0,
                    0,
                    word * 727 + last5,
                    word * 727 + last6,
                    word * 311 + salient,
                    word * 311 + older,
                    word * 311 + prevword,
                    (type & 255) * 256 + a,
                    (type & 65535) * 256 + a,
                    type,
                    types,
                    word * 257 + ((classes >> 4) & 255),
                    (types & 65535) * 256 + a,
                    (a * 256 + b) * 256 + d,
                    (a * 256 + c) * 256 + d,
                    (a * 256 + b) * 256 + e,
                    (h[3] * 256) + e,
                    (a * 256 + d) * 256 + e,
                    first * 256 + a,
                    (first * 256 + a) * 256 + b,
                    first * 257 + word,
                    line * 256 + back(pos - prevline),
                    line * 256 + back(prevline - prev2line),
                    (line / 8) * 256 + a,
                    word * 257 + ((line / 8) & 15),
                    tokens,
                    letters,
                    spaced,
                    after[a + 256 * b],
                    (after[a + 256 * b] & 65535) * 257 + a,
                    (after[a + 256 * b] & 255) * 65536 + h[2],
                    (pos - seen[a + 256 * b]) / 16,
                    history2};
        if (word)
            positions[word & 65535] = pos;
        U alternate[N], nkd = 0;
        bool vax = pos >= 2254049 && pos < 2270433;
        if (vax) {
            U role = vext ? vext + (vspec ? 16 : 24) : vleft ? 32 + vk : 0;
            U keys[] = {vop,
                        vop * 256 + vh1,
                        0,
                        hash(vih * 65536 + vh1 * 256 + vh2),
                        vspec * 256 + a,
                        (vop * 256 + vspec) * 256 + vh1};
            for (int i = 0; i < 6; i++)
                ctx[88 + i] = hash(keys[i] + role * 0x2545f491 + i * 0x9e3779b1) * 257 + 80;
            for (int i = 14; i < 56; i++)
                ctx[i] += role * 0x3d4d51cb;
            nkd = role / 4;
        }
        if (binary) {
            // Build a second view of the previous bytes at fixed strides.
            std::memcpy(alternate, ctx, sizeof ctx);
            U phase = (pos + 1) & 3;
            U bin[] = {d,           back(8), d * 256 + back(8), d * 256 + a,
                       b * 256 + d, phase,   phase * 256 + a,   phase * 256 + d};
            U other[] = {back(8) * 256 + a,        back(16),         back(6),
                         back(8) * 256 + back(16), b * 256 + d,      b * 256 + back(6),
                         h[2] * 256 + d,           a * 256 + back(6)};
            for (int i = 0; i < 8; i++) {
                alternate[14 + i] = bin[i] + 0xc381ac91;
                alternate[24 + i] = other[i] + 0x72fa63;
                alternate[40 + i] = back(2 * i + 2) * 257 + back(2 * i + 4);
            }
        }
        if (binary && pos >= 2300363) {
            U q = (pos + 1) & 1, key = q ? a + 1 : 0;

            U tmp[] = {prior,
                       prior * 65536 + prior2,
                       prior * 65536 + prior3,
                       prior2,
                       (modes & 4095),
                       group & 65535,
                       0,
                       (group & 255) * 65536 + op,
                       op2,
                       op * 65536 + op3,
                       op2 * 65536 + op3,
                       op3,
                       (op & 255) * 256 + (op2 & 255),
                       (op >> 8) * 256 + (op2 >> 8),
                       (op >> 8) * 256 + (op3 >> 8),
                       (op & 255) * 256 + (op3 & 255),
                       (op & 0xff00) + (op2 & 255),
                       (op2 & 0xff00) + (op & 255),
                       arg,
                       args,
                       prior * 65536 + arg,
                       0,
                       (op2 >> 8) * 65536 + op,
                       0,
                       prior * 16 + skip,
                       skip,
                       (op2 >> 12) * 16 + (op >> 12),
                       (op3 >> 12) * 65536 + op,
                       op & 63,
                       op >> 12,
                       op & 0xfff8,
                       op & 0xf1ff,
                       q,
                       prior & 255,
                       0,
                       cursor & 255,
                       cursor * 65536 + op,
                       0,
                       0,
                       ((op >> 8) * 256 + (op2 >> 8)) * 256 + (op3 >> 8),
                       op & 0xff00,
                       op & 255};
            // Key every instruction context by the kind of word that is due.
            // Add the last operands of that kind and longer opcode histories.
            nkd = skip ? kinds[(nk - skip) & 7] : 0;
            lastv[0] = prior;
            lastv2[0] = prior2;
            for (int i = 0; i < 42; i++)
                ctx[14 + i] = tmp[i] * 257 + key + nkd * 0x3d4d51cb;
            U lv = lastv[nkd], lv2 = lastv2[nkd], opm = 0xf1c0;
            U more[][3] = {{56, 2, lv},
                           {57, 6, (2 * lv - lv2) & 65535},
                           {58, 4, lv * 65536 + lv2},
                           {59, 26, hash(hash(hash(hash(prior * 65536 + prior2) + prior3) + prior4) + prior5) + prior6},
                           {60, 35, hash((prior & opm) * 65536 + (prior2 & opm)) + (prior3 & opm) * 65536 + (prior4 & opm)},
                           {63, 17, lastv[13]},
                           {62, 34, (prior & opm) * 65536 + (prior2 & opm)},
                           {68, 21, lastv[1]},
                           {71, 3, lv * 65536 + prior},
                           {76, 33, hash(prior * 65536 + prior3) + prior5}};
            for (auto &c : more)
                ctx[c[0]] = (hash(c[2] + nkd * 0x2545f491 + c[1] * 0x9e3779b1) + key) * 257 + 77;
            // Procedure, enclosing branches and their age, basic block, last
            // call, and operands seen with this opcode or kind.
            U inner = opened ? open[opened - 1] + 1 : 0, outer = opened > 1 ? open[opened - 2] + 1 : 0;
            U old = opened ? std::min(age[opened - 1], 63u) : 64, m0 = lv;
            auto H = [&](U x, U y) { return hash(x * 0x9e3779b1 + y); };
            U here[][2] = {{25, proc},
                           {19, H(H(prior, inner), outer)},
                           {6, H(prior, proc)},
                           {22, H(H(block, inner), old)},
                           {33, H(past[prior], inner)},
                           {15, ops},
                           {34, H(prior & opm, inner * 64 + old)},
                           {31, H(call, inner)},
                           {5, H(block, inner)},
                           {9, H(H(prior, prior2), m0)},
                           {17, H(prior, call)},
                           {8, H(H(prior, prior2), proc)},
                           {26, H(proc, m0)},
                           {30, H(ops, inner)}};
            for (int i = 0; i < 14; i++)
                ctx[88 + i] =
                    (hash(here[i][1] + nkd * 0x2545f491 + here[i][0] * 0x9e3779b1 + 0x1234567) + key) * 257 + 78;
        } else if (binary && pos >= 2274529) {
            // Resources before the code: which recent bytes were zero.
            U v[3] = {zeros & 65535, zeros & 255, d * 256 + back(8)};
            for (int i = 0; i < 3; i++)
                ctx[88 + i] = hash(v[i] + i * 0x9e3779b1 + 0x7654321) * 257 + 79;
        }
        if (geoFile) {
            // Geo has 200-byte headers.
            U up = back(200), up2 = back(400);
            ctx[73] = up;
            ctx[74] = up * 256 + up2;
        }
        // In obj1 three LSTMs use the stride features. Later one does, and
        // the other three share the instruction features with the bit mixer.
        if (!pic) {
            // Update with the previous byte, then combine the predictions
            // in a fixed order. The networks have independent state.
#ifdef _OPENMP
#pragma omp parallel for num_threads(networks)
#endif
            for (U k = 0; k < networks; k++) {
                auto &model = net[k];
                if (model.t)
                    model.update(target);
                model.forward(binary && !((pos < 2274529 ? 1 : 13) >> k & 1) ? alternate : ctx, k);
            }
        }
        // Structured text features include the header field, first bytes,
        // delimiter history, bracket nesting, column and recent numbers.
        U k = header, v = first, col = prevline ? back(pos - prevline) : 0;
        U tables[24] = {k,
                        k * 257 + a,
                        k * 65536 + h[2],
                        k * 371 + word,
                        k * 31 + line,
                        0,
                        0,
                        0,
                        v * 371 + word,
                        v * 31 + line,
                        oldfirst * 257 + a,
                        (cols & 255) * 256 + a,
                        col * 256 + a,
                        col * 256 + line,
                        col * 65536 + h[2],
                        stack * 256 + a,
                        stack * 65536 + h[2],
                        stack * 31 + word,
                        cline * 256 + a,
                        number * 256 + a,
                        (line & 7) * 65536 + h[2],
                        (pair & 255) * 256 + a,
                        (punct & 255) * 256 + a,
                        (col * 256 + line) * 256 + a};
        if (fields)
            for (int j = 0; j < 24; ++j)
                ctx[j + 32] = tables[j];
        const bool text = !binary && !pic;
        if (text) {
            recall.step(pos ? back(1) : 0, net, ppm.prob + 256);
            words.step(pos ? back(1) : 0, net, ppm.prob + 256);
        }
        bool on[N];
        for (int j = 0; j < N; j++)
            on[j] = j < 88 || (text && j >= 96) || (binary && j < 102 && (pos >= 2300363 || (pos >= 2274529 && j < 91))) || (vax && j < 94);
        if (fields) {
            // Program and news structure: indentation, the bytes above and
            // the first word and keyword of the line.
            U ai = prev2line + 1 + line;
            auto above = [&](U i) -> U {
                return prevline && i > prev2line && i < prevline ? buffer[i & mask] : 0;
            };
            U A0 = above(ai - 1), A = above(ai), A2 = above(ai + 1), li = std::min(ind, 63u);
            U extra[8] = {(lead * 64 + li) * 256 + a,
                          (std::min(pind, 63u) * 64 + li) * 65536 + (fw & 65535),
                          fw * 257 + word,
                          fw * 65536 + h[2],
                          A * 65536 + A2 * 256 + a,
                          (A0 * 256 + A) * 256 + A2,
                          kw * 311 + word,
                          (li * 256 + A) * 256 + a};
            for (int j = 0; j < 8; j++) {
                on[88 + j] = true;
                ctx[88 + j] = extra[j];
            }
        }
        // Look up the run maps. Their remembered bytes also form four
        // indirect contexts.
        // Bitmap rows: cursors, icons and the font strike.
        U R = 0, o = pos - 2274529;
        if (binary)
            R = o >= 13787 && o < 14071 ? 2 : o >= 14075 && o < 14983 ? 4 : o >= 22236 && o < 24972 ? 144 : 0;
        Run *run[16];
        bool known[16];
        if (text) {
            ctx[96] = word * 31 + follow[last & 65535];
            ctx[97] = word * 31 + lastcap;
            constexpr int from[16] = {1, 2, 3, 4, 5, 6, 7, 14, 15, 25, 28, 41, 43, 47, 55, 59};
            for (int k = 0; k < 16; k++) {
                U key = hash(ctx[from[k]] + (k + 77) * 0x9e3779b9u);
                run[k] = &runs[key & ((1 << 20) - 1)];
                known[k] = run[k]->tag == (key >> 16) && run[k]->count;
                if (run[k]->tag != (key >> 16)) {
                    run[k]->tag = key >> 16;
                    run[k]->count = run[k]->old = 0;
                }
            }
            auto rb = [&](int k) -> U { return known[k] ? run[k]->byte : 256u; };
            ctx[98] = rb(7) * 512 + rb(8);
            ctx[99] = rb(3) * 512 + rb(7);
            ctx[100] = (rb(7) * 512 + rb(9)) * 4 + (known[7] ? std::min<U>(3, run[7]->count) : 0);
            ctx[101] = rb(1) * 512 + rb(2);
            // Pairs of the last two different bytes seen after a context.
            auto two = [&](int k) -> U {
                return rb(k) * 512 + (known[k] && run[k]->old ? run[k]->was : 256u);
            };
            ctx[102] = two(0) * 256 + a + 127 * 0x2545f491u;
            ctx[103] = two(7) + 126 * 0x2545f491u;
            ctx[104] = two(7) * 512 + rb(1) + 128 * 0x2545f491u;
            ctx[105] = two(2) + 131 * 0x2545f491u;
        }
        U bestByte = 0;
        if (!pic)
            for (U i = 1; i < 256; i++)
                if (net[0].pred[256 + i] > net[0].pred[256 + bestByte])
                    bestByte = i;
        U pixels[13] = {};
        if (pic)
            for (int i = 1; i <= 12; i++) {
                U dist = 216 * i;
                pixels[i] = (back(dist + 1) << 16) | (back(dist) << 8) | back(dist - 1);
            }
        unsigned prefix = 1;
        for (int start : {7, 3}) {
            Bucket *rows[N];
            for (int j = 0; j < (pic ? 12 : N); ++j)
                if (on[j])
                    rows[j] = &lookup(ctx[j] + (prefix * 53 + j) * 0x9e3779b9u);
            unsigned path = 1;
            for (int s = start; s > start - 4; --s) {
                U near = pic ? pixel_contexts(rows, pixels, s) : 0;
                // Each context supplies log odds, a one-sided indicator,
                // and two features from its learned count calibration.
                float x[D] = {};
                State *states[N];
                U order = 0;
                for (int j = 0; j < N; ++j) {
                    states[j] = nullptr;
                    if (!on[j])
                        continue;
                    const auto &history = rows[j]->tree[pic && j >= 12 ? 0 : path - 1];
                    int l = history.n(0), r = history.n(1);
                    if (!(l | r) || (pic && j < 3))
                        continue;
                    if (j < 10)
                        order = j;
                    State &v = st[j][256 * (history.code & 7) + quant(l) * 16 + quant(r)];
                    states[j] = &v;
                    if (!v.age)
                        v.p = (r + .25f) / (l + r + .5f);
                    x[4 * j] = (logs[r] - logs[l]) * (binary ? .833f : 1.f);
                    x[4 * j + 1] = (!l - !r) * 3.f;
                    x[4 * j + 2] = odds[int(v.p * 4096 + .5f)] * (pic ? 1.f : fields ? .714f : .364f);
                    x[4 * j + 3] = (v.p - .5f) * (pos < 767389 ? 2.78f : 4.f);
                }
                // A run map votes while its byte agrees with the bits so far.
                // The count and bit position select a learned confidence.
                State *votes[16] = {};
                if (text)
                    for (int k = 0; k < 16; k++) {
                        U rb = run[k]->byte;
                        if (!known[k] || ((rb | 256) >> (s + 1)) != prefix)
                            continue;
                        // Also split by the time since the context was seen
                        // and the length of the run that this one replaced.
                        U d = ((pos >> 6) - run[k]->time) & 65535, o = run[k]->old;
                        State &v = runState[k][std::min<U>(31, run[k]->count) +
                                               32 * ((d > 3) + (d > 31) + (d > 255)) * 4 +
                                               32 * ((o > 0) + (o > 1) + (o > 3))][s];
                        votes[k] = &v;
                        if (!v.age)
                            v.p = 1 - .5f / (run[k]->count + 1);
                        float sign = (rb >> s) & 1 ? 1.f : -1.f;
                        x[D - 17 - 2 * k] = sign * odds[int(v.p * 4096 + .5f)] * (fields ? .833f : 1.f);
                        x[D - 18 - 2 * k] = sign * (v.p - .5f) * (pos < 767389 ? 4.f : 6.91f);
                    }
                // Direct predictions from pixel neighborhoods.
                State *direct[8] = {};
                if (R) {
                    auto row = [&](U n) { return back(n * R + 1) << 16 | back(n * R) << 8 | back(n * R - 1); };
                    U up = row(1), up2 = row(2), up3 = row(3);
                    U n5 = up >> (6 + s) & 31, n7 = up >> (5 + s) & 127, m3 = up2 >> (7 + s) & 7,
                      m5 = up2 >> (6 + s) & 31, l3 = up3 >> (7 + s) & 7;
                    U w = ((back(2) << 16 | back(1) << 8 | ((prefix << (s + 1)) & 255)) >> (s + 1)) & 15;
                    U cx[8] = {n5 | (w & 3) << 5,
                               n5 | w << 5 | m3 << 9,
                               (n5 >> 1 & 7) | (w & 1) << 3 | (m3 & 2) << 3,
                               n5 | (w & 1) << 5 | m3 << 6,
                               n7 | w << 7 | m5 << 11,
                               n5 | (w & 3) << 5 | m3 << 7 | l3 << 10,
                               n7 | (w & 3) << 7,
                               n5 | (w & 7) << 5 | m5 << 8 | l3 << 13};
                    for (int k = 0; k < 8; k++) {
                        State &v = pixel[k][cx[k] + (R == 144 ? 0 : 32768 * (k != 4 && k != 7))];
                        direct[k] = &v;
                        if (!v.age)
                            v.p = .5f;
                        x[D - 17 - 2 * k] = odds[int(v.p * 4096 + .5f)];
                        x[D - 18 - 2 * k] = (v.p - .5f) * 4;
                    }
                }
                if (!pic) {
                    float rn = ppm.prob[prefix * 2 + 1] / ppm.prob[prefix];
                    x[D - 8] = odds[int(4096 * rn + .5f)];
                    x[D - 7] = (rn - .5f) * 4;
                    x[D - 6] = x[D - 8] * (order < 4);
                    x[D - 5] = x[D - 8] * (order >= 4);
                }
                if (!pic) {
                    // Average conditional log odds at this bit prefix.
                    float z = 0;
                    for (auto &model : net) {
                        float p = model.pred[prefix * 2 + 1] / model.pred[prefix];
                        z += float(std::log((p + 1e-7) / (1 - p + 1e-7)));
                    }
                    z /= networks;
                    float rn = 1.f / (1.f + float(std::exp(-double(z))));
                    x[D - 16] = odds[int(4096 * rn + .5f)] * 2.f;
                    x[D - 15] = (rn - .5f) * 5;
                }
                if (pic)
                    patch(x, near);
                if (length) {
                    float sign = ((remap(buffer[match & mask]) >> s) & 1) ? 1.f : -1.f;
                    x[D - 4] = sign * logs[std::min(255u, length)];
                    x[D - 3] = sign * (pic ? 3.f : 1.74f);
                    x[D - 2] = length >= U((fields ? 21.f : 8.f)) ? sign * (pic ? 4.f : fields ? 9.68f : 5.76f) : 0;
                }
                x[D - 1] = 1;
                x[D - 9] = float(order) * .25f;
                x[D - 10] = float(s) * .15f;
                x[D - 11] = length > 0;
                x[D - 12] = float(wlen & 7) * .125f;
                x[D - 13] = binary;
                x[D - 14] = pic;
                if (text) {
                    float wn = words.prob[prefix * 2 + 1] / (words.prob[prefix] + 1e-30f);
                    x[N * 4] = odds[int(4096 * wn + .5f)] * (fields ? 1.39f : pos < 767389 ? 2.f : 1.67f);
                    x[N * 4 + 1] = (wn - .5f) * 11.f;
                    // The cube speaks only where the networks and the word
                    // model disagree strongly.
                    float w2 = odds[int(4096 * wn + .5f)] * 2, gap = (x[D - 16] - w2) * .5f;
                    x[N * 4 + 3] = std::clamp(gap * gap * gap * .02f, -4.f, 4.f);
                    x[N * 4 + 2] = odds[int(4096 * recall.prob[prefix * 2 + 1] / recall.prob[prefix] + .5f)] * 2;
                    // The weakest of several predictions that agree in sign:
                    // networks and word model, then with the PPM or the recall.
                    auto same = [](float p, float q) { return p * q > 0 ? std::fabs(p) < std::fabs(q) ? p : q : 0; };
                    float both = same(x[D - 16], w2);
                    x[N * 4 + 4] = same(both, 2 * x[D - 8]);
                    x[N * 4 + 5] = same(both, x[N * 4 + 2]);
                }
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
                           41600 + (prefix * 16 + (classes & 15)),
                           55000 + (hash(word) & 8191),
                           64000 + (types & 4095),
                           69000 + (hash(h[3]) & 8191),
                           78000 + (pattern & 4095),
                           83000 + (hash(h[4]) & 8191),
                           92000 + ((a & 31) * 256 + prefix),
                           101000,
                           110000,
                           115000 + ((b & 15) * 256 + prefix),
                           120000 + ((a & 31) * 128 + (b & 15) * 8 + s),
                           125000 + ((c & 15) * 256 + a),
                           130000 + ((type & 255) * 8 + s),
                           133000 + ((wlen & 15) * 256 + prefix),
                           138000 + ((order * 8 + s) * 32 + (a & 31)),
                           141000 + ((unsigned(s) * 256) + b),
                           144000 + (recent & 1023)};
                // Share image mixers across progressively shorter edge prefixes.
                if (pic) {
                    for (int j = 0; j < 16; j++)
                        id[j] = 45000 + 256 * j +
                                (j < 8 ? (near & (255 >> j)) + 4096 * ((now - 50000) % 1728 < 820)
                                       : near >> (j - 8));
                }
                if (binary) {
                    id[4] = 768 + (op & 4095);
                    id[11] = 30100 + ((prior * 17 + ((pos + 1) & 1)) & 4095);
                    id[13] = 37000 + (group & 4095);
                    id[14] = 41200 + ((pos + 1) & 1) * 200 + nkd * 8 + s;
                    id[15] = 41600 + (prefix * 16 + (op >> 12));
                }
                if (!pic)
                    id[30] = 141000 + bestByte * 8 + s;
                // Eight more experts follow punctuation, the match byte,
                // column, previous word, line start, sentence and keyword.
                const int Mr = text ? M : 32;
                U keys[8] = {};
                if (text) {
                    U k2[8] = {(punct & 255) * 256 + prefix,
                                 length ? 32768 + ((remap(buffer[match & mask]) * 256 + prefix) & 32767)
                                        : prefix,
                                 (std::min(63u, line) * 4 + std::min(3u, wlen)) * 256 + prefix,
                                 hash(last * 31 + prefix) & 65535,
                                 lstart * 256 + prefix,
                                 (hash(punct & 65535) & 8191) * 8 + s,
                                 ((quote * 2 + sent) * 2 + capw) * 256 + prefix,
                                 (hash(keyw) & 255) * 256 + prefix};
                    for (int j = 0; j < 8; j++) {
                        keys[j] = k2[j];
                        id[32 + j] = 146000 + (j << 14) + (hash(keys[j] + 99) & ((1 << 14) - 1));
                    }
                }
                float *blend = mix2[order * 64 + m * 8 + s + (binary ? 1024 : pic ? 2048 : 0)];
                // Combine experts for this prefix, byte history and word state.
                float *b2 = mix3;
                float *b3 = mix4[((a << 4) ^ b) & 4095];
                float *b4 = mix5[((classes & 4095) * 8 + s)],
                      *b5 = mix6[((binary ? hash(nkd) * 256 + prefix : word * 31 + prefix) & 65535)];
                float boost = (pic ? x[D - 8] * .25f : x[D - 16] * .5f);
                if (!pic)
                    x[D - 16] = boost * (binary ? 2.14f : fields ? 2.14f : 3.f);
                float z[M], weight[M], sum = 0;
                for (int j = 0; j < Mr; ++j) {
                    z[j] = std::clamp(dot<D>(nullptr, mixers[id[j]], 0, x) + boost * (pic ? .4f : (pos < 767389 ? .2f : .0729f)), -(pic ? 12.f : 32.9f), (pic ? 12.f : 23.5f));
                    weight[j] = blend[j] + b2[j] + b3[j] + b4[j] + b5[j];
                    if (text)
                        for (int k = 0; k < 8; k++)
                            weight[j] += mix7[k][keys[k]][j];
                    sum += weight[j] * z[j];
                }
                // Scale updates by feature energy and each mixer's
                // exponentially decayed sum of squared prediction errors.
                float norm = 0;
                for (int k = 0; k < D; k++)
                    norm += x[k] * x[k];
                float scale = std::sqrt(
                    (pic ? 200.f : 800.f) /
                    (norm + (binary ? 30.f : pic ? 120.f : pos < 767389 || fields ? 180.f : 450.f)));
                float p = squash(sum);
                // Fit small corrections to the final log odds. Neighboring
                // bins share an observation in proportion to its position.
                constexpr int maps = 4;
                static float residual[maps][65536][33];
                float nz = boost;
                U key[] = {prefix * 128 + 4 * std::clamp(int(16 + (fields ? .5f : .182f) * (sum - nz)), 0, 31) +
                               (binary ? (nkd > 0) + (nkd > 7) : std::min(3u, wlen)),
                           (prefix * 256 + (a << 4) + b) & 65535,
                           prefix * 32 + std::clamp(int(16 + (pos < 767389 ? 2.4f : .729f) * nz), 0, 31),
                           prefix * 256 + bestByte};
                float u = std::clamp(sum * (pos < 767389 ? 1.05f : .536f) + 5.83f, 0.f, 31.999f);
                float frac = u - int(u), *bins[maps], score = sum;
                for (int k = 0; k < maps; k++) {
                    float *v = bins[k] = residual[k][key[k]] + int(u);
                    score += v[0] * (1 - frac) + v[1] * frac;
                }
                float adjusted = pic ? p : squash(score);
                unsigned p0 = std::clamp(int((1 - adjusted) * 65536 + .5f), 1, 65535);
                unsigned bit = coder.bit(p0, (input >> s) & 1);

                if (pic) {
                    bits[now] = bits[now - 1] * 2 + bit;
                    // The current training target only becomes available
                    // here. Replays are sampled from this prefix of the page.
                    if (used && pool[used - 1] == now) {
#ifdef _OPENMP
#pragma omp parallel for num_threads(2)
#endif
                        for (auto &f : fax) {
                            float lr = .005f / (1 + used * .0000035f);
                            f.train(bit, lr, *this);
                            // Replay more while the page is new.
                            f.drop = used < 300000;
                            for (int k = 4 + int(32 * std::exp((1. - used) / 2e5) + .5); k--;) {
                                U at = pool[(std::uint64_t(f.random()) * used) >> 32];
                                f.forward(bits + at);
                                f.train(bits[at], lr, *this);
                            }
                            f.drop = false;
                        }
                    }
                    now++;
                }
                float correction =
                    (binary ? .0009f : .000313f) * (bit - adjusted) / ((binary ? 1.f : fields ? .51f : .364f) / 256 + adjusted * (1 - adjusted));
                for (auto v : bins) {
                    v[0] += correction * (1 - frac);
                    v[1] += correction * frac;
                }
                // Train both layers only after the real bit is known.
                for (int j = 0; j < Mr; ++j) {
                    // Combine each expert's own error with the gradient
                    // of the final prediction through its mixing weight.
                    float local = (bit - squash(z[j]));
                    float joint = (bit - p) * weight[j];
                    float &err = acc[id[j]];
                    err = err * (pic            ? .99975f
                                 : binary       ? .999895f
                                 : pos < 767389 ? .999989f
                                                : .999895f) +
                          local * local;
                    float multiplier =
                        scale / std::sqrt((pic ? 1.f : binary ? .3f : .15f) + err * (binary ? .015f : .06f));
                    dot<D>(mixers[id[j]], mixers[id[j]],
                            multiplier *
                                (local * (binary   ? .0014f
                                          : fields ? .0006f
                                                   : (pos < 767389 ? 5.1e-05f : .0002f)) +
                                 joint * (binary || fields ? .09f : (pic ? .045f : .063f))) *
                                (j < 4 ? (pos < 767389 || pic || fields || binary ? (fields ? .137f : .65f) : .583f)
                                       : (pic ? 1.1f : binary ? 1.32f : pos < 767389 ? 1.1f : 3.73f)),
                            x);
                    float delta = z[j] * (bit - p) *
                                  (pic            ? .000025f
                                   : binary       ? .0001f
                                   : pos < 767389 ? .000015f
                                                  : 1.79e-05f);
                    blend[j] += delta;
                    b2[j] += delta;
                    b3[j] += delta;
                    b4[j] += delta;
                    b5[j] += delta;
                    if (text)
                        for (int k = 0; k < 8; k++)
                            mix7[k][keys[k]][j] += delta;
                }
                for (auto v : direct)
                    if (v) {
                        v->age = 1;
                        v->p += (int(bit) - v->p) / 2.5f;
                    }
                for (int k = 0; k < 16; k++)
                    if (votes[k]) {
                        State &v = *votes[k];
                        v.age = std::min(v.age + 1, int((fields ? 115.f : 200.f)));
                        v.p += ((bit == ((run[k]->byte >> s) & 1)) - v.p) / (v.age + 1.5f);
                    }
                for (int j = 0; j < N; ++j) {
                    if (on[j])
                        rows[j]->tree[pic && j >= 12 ? 0 : path - 1].update(bit);
                    if (states[j]) {
                        State &v = *states[j];
                        v.age = std::min(v.age + 1, int(binary || pic ? 400.f : 115.f));
                        v.p += (bit - v.p) / (v.age + 4);
                    }
                }
                if (length && ((remap(buffer[match & mask]) >> s) & 1) != bit)
                    length = 0;
                path = 2 * path + bit;
                prefix = 2 * prefix + bit;
            }
        }
        U byte = prefix - 256;
        if (text)
            for (auto r : run) {
                r->time = pos >> 6;
                if (r->count && r->byte == byte)
                    r->count += r->count < 255;
                else {
                    r->old = r->count;
                    r->was = r->byte;
                    r->byte = byte;
                    r->count = 1;
                }
            }
        if (!pic)
            ppm.update(byte);
        target = byte;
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
static Model model;

// The books and papers share a space/newline symbol. Once all normalized
// text is available, word length and line width help restore each break.
struct Breaks {
    // The largest normalized book, four lookahead bytes and a second
    // region for the event flags while encoding. Also used by news.
    unsigned char text[2 * 767389 + 4];
    int counts[1 << 21][2];
    float w[8384][21];
    U rows[2];
    float logs[65536];
    Breaks() {
        for (int i = 0; i < 65536; i++)
            logs[i] = std::log(i + 0.05);
    }

    template <class Coder>
    bool predict(Coder &coder, U *contexts, unsigned section, unsigned value) {
        int *c[21];
        float x[21];
        float z = 0;
        // More rows follow the characters around the space and the
        // lengths of the last two lines.
        auto row = w[section], row2 = w[rows[0]], row3 = w[rows[1]];
        for (U i = 0; i < 21; i++) {
            c[i] = counts[Model::hash(contexts[i] + i * 1234567u + 0x719a341) & ((1 << 21) - 1)];
            auto n = c[i];
            x[i] = logs[n[1]] - logs[n[0]];
            z += x[i] * (w[0][i] + row[i] + row2[i] + row3[i]);
        }
        float p = 1 / (1 + float(std::exp(-double(z))));
        int b = coder.bit(std::clamp(int(65536 * (1 - p) + .5), 1, 65535), value);
        for (int i = 0; i < 21; i++) {
            auto n = c[i];
            if (++n[b] == 65535) {
                n[0] >>= 1;
                n[1] >>= 1;
            }
            w[0][i] += 0.0012f * x[i] * (b - p);
            row[i] += 0.003f * x[i] * (b - p);
            row2[i] += 0.0015f * x[i] * (b - p);
            row3[i] += 0.0015f * x[i] * (b - p);
        }
        return b;
    }

    template <bool encoding, class Coder>
    bool process(Coder &coder, unsigned char *dst, U originalSize, U file) {
        auto *data = text;
        const U size = file ? originalSize : 767389;
        // Collapse normal line endings into spaces. Also join each of
        // book1's split words and remember the offset from its preceding space.
        U marker = 0;
        if constexpr (encoding) {
            auto *events = data + size + 4;
            U used = 0, last = size;
            for (U i = 0; i < originalSize; ++i) {
                if (!file && dst[i] == '+') {
                    if (last >= used || events[last] || used - last >= 64 ||
                        i + 1 == originalSize || dst[++i] != 10)
                        return false;
                    events[last] = used - last + 1;
                } else {
                    if (used >= size)
                        return false;
                    U a = dst[i];
                    data[used] = a == 10 ? 32 : a;
                    if (data[used] == 32)
                        last = used;
                    events[used++] = a == 10;
                }
            }
            if (used != size)
                return false;
            std::memset(data + size, 0, 4);
            for (U i = 0; i < size; ++i)
                if (model.process(coder, data[i]) != data[i])
                    return false;
        } else {
            std::memset(data + size, 0, 4);
            for (U i = 0; i < size; ++i)
                data[i] = model.process(coder, 0);
        }
        U freq[24][64][2] = {}, split[24][8][2] = {}, out = 0, stop = 0;
        U history = 0, col = 0, lines = 0, position = 0;
        for (U i = 0; i < size; ++i) {
            U a = data[i], b = data[i + 1], c = data[i + 2], d = data[i + 3];
            U f = a * 256 + b, g = f * 256 + c, h = g * 256 + d;
            U prev = history & 255, ctx = history & 65535, prev3 = history & 0xffffff;
            if (a == 32) {
                U len = 0;
                while (i + 1 + len < size && data[i + 1 + len] != 32 && len < 80)
                    len++;
                U width = col + len + 1;
                int size1 = 0, size2 = 0;
                for (U j = i - col; j < i + len + 1; j++) {
                    U ch = data[j];
                    // Fitted character widths in units relative to K.
                    int adjust = ch >= 32 && ch <= 122
                                     ? "IMXKKKKKKKKIDBSKKIKKKKKKKKJJJKJNKSSOMMMOTNKKMOOSLKLOWLLSKNK"
                                       "KKKKKKLMJNLELNFINFUNMNLHHGNKQKLJ"[ch - 32] -
                                           75
                                 : ch < 65 ? -6
                                           : 7;
                    if (j < i)
                        size1 += adjust;
                    size2 += adjust;
                }
                U u = col + (file ? 0 : (size1 + 700) / 14);
                U v = width + (file ? 0 : (size2 + 700) / 14);
                auto classify = [](U v) {
                    return v >= 'a' && v <= 'z'   ? 1
                           : v >= 'A' && v <= 'Z' ? 2
                           : v >= '0' && v <= '9' ? 3
                                                  : 4 + v;
                };
                U t = classify(b), y = classify(prev);
                U k[] = {1u << 28,
                         file,
                         col,
                         width,
                         col * 128 + len,
                         col * 65536 + ctx,
                         prev,
                         ctx,
                         prev3,
                         g,
                         h,
                         u,
                         position,
                         v,
                         ((u + v) / 4) * 65536 + t * 256 + y,
                         (t * 256 + y) * 128 + u,
                         col / 5 * 65536 + t * 256 + y,
                         t * 256 + y,
                         t * 65536 + ctx,
                         ((lines & 255) / 5) * 128 + width,
                         ((lines & 255) / 5) * 128 + col};
                if constexpr (encoding) {
                    marker = data[size + 4 + i];
                    if (marker > 1)
                        marker += 64;
                }
                rows[0] = 192 + (t * 263 + y) % 4096;
                rows[1] = 4288 + (lines & 255) / 4 * 64 + (lines >> 8 & 255) / 4;
                // Predict a line ending before or within the next word.
                // Zero means a normal newline. Nonzero positions split the word.
                if (predict(coder, k,
                            128 + file * 16 + std::min(15u, (u + v - (file ? 0 : 100)) / 12),
                            marker != 0)) {
                    U n = 0;
                    // A split is likely when much of the line is left, and
                    // its place follows the width that remains.
                    U left = std::clamp(100 - int(u), 0, 23);
                    for (int k = 6; !file && k >= 0 && n + k > 5; --k) {
                        auto *v = k > 5 ? split[left][std::min(7u, len / 2)] : freq[left][n];
                        U bit = coder.bit(
                            std::clamp(int(65536 * (v[0] + .15f) / (v[0] + v[1] + .3f) + .5f), 1, 65535),
                            (marker - 1) >> k & 1);
                        ++v[bit];
                        n = 2 * n + bit;
                    }
                    if (n)
                        n -= 64;
                    if (n)
                        stop = i + n;
                    else
                        data[i] = a = 10;
                }
            }
            bool splitHere = i + 1 == stop;
            if constexpr (encoding) {
                if (out + 2 * splitHere >= originalSize)
                    return false;
            }
            if constexpr (encoding) {
                if (dst[out] != a || (splitHere && (dst[out + 1] != '+' || dst[out + 2] != 10)))
                    return false;
                out += 1 + 2 * splitHere;
            } else {
                dst[out++] = a;
                if (splitHere) {
                    dst[out++] = '+';
                    dst[out++] = 10;
                }
            }
            history = history * 256 + a;
            if (a == 10 || splitHere) {
                lines = lines * 256 + col + splitHere;
                col = 0;
            } else
                col++;
            position = (a == '.' || a == '?' || a == '!') ? 0 : position + 1;
        }
        return out == originalSize;
    }
};

static Breaks breaks;

// The encoder starts with the source bytes, the decoder with a zeroed buffer.
// Both follow the same schedule and the encoder checks the inverse transform.
// VAX longword-relative operands follow the mode byte 0xef in the obj1 text
// segment. Replace each displacement by its target address so that repeated
// references look alike. Values outside the image keep a distinct code.
inline void vax(unsigned char *p, bool forward) {
    for (U i = 1024; i < 17404; ++i)
        if (p[i] == 0xef) {
            U v = 0, at = i + 5, S = 65536;
            for (int j = 4; j; --j)
                v = v * 256 + p[i + j];
            if (forward)
                v = v + at < S ? v + at : v < S ? v - S : v;
            else
                v = v < S ? v - at : v >= 0u - at ? v + S : v;
            for (int j = 1; j < 5; ++j, v >>= 8)
                p[i + j] = v;
            i += 4;
        }
}
// A Pascal LINK usually reserves exactly down to the lowest A6 offset its
// body uses. Mark those in the original obj2 layout, or restore them.
static unsigned char ltag[246814], fold[246814], plain[246814];
constexpr U folded = 221496;
// Rebuild obj2 from its stream form. A forward branch has no displacement;
// the marker word F000 at its target closes the innermost open branch, or
// the one below it straight after a branch other than BEQ (if/else). Other
// branch displacements are relative to the innermost open branch or LINK.
// A PEA literal follows its instruction and moves to the pool after the next
// return or jump.
inline bool unfold(unsigned char *tag) {
    const unsigned char *t = fold;
    unsigned char *p = plain;
    U o = 0, i = 0, h = 39452, end = 1, depth = 0, second = 0, waiting = 0, base = 0;
    U open[64], pea[64][2];
    auto put = [&](U v) {
        p[o++] = v >> 8;
        p[o++] = v;
    };
    auto length = [&](U c) { return c == 63 || c == 64 || c == 192 ? 10 : (c + 2) & ~1u; };
    while (o < 246814 && i < folded) {
        if (o == 26594) {
            for (; o < 29474; o += 8)
                tag[o] = t[i++];
            continue;
        }
        if (o == h && h < 245484)
            end = h - 4 + p[h - 6] * 256 + p[h - 5];
        else if (o == end)
            h = end + 8;
        const bool code = o >= h && o < end;
        U w = t[i] * 256 + t[i + 1], n = 0;
        i += 2;
        if (code && w == 0xf000) {
            if (depth <= second)
                return false;
            U a = open[depth - 1 - second], v = o - a - 2;
            p[a + 2] = v >> 8;
            p[a + 3] = v;
            open[depth - 1 - second] = open[depth - 1];
            --depth;
            continue;
        }
        second = 0;
        if ((w & 0xfe00) == 0xda00) {
            put(0x4ead);
            put((w & 511) * 8 + 2);
            n = code ? w == 0xda5c ? 2 : w == 0xda5d ? 4 : 0 : 0;
        } else if ((w & 0xff00) == 0xed00) {
            put(0x3f3c);
            put(w & 255);
        } else if (w == 0x4e57) {
            ltag[base = o] = 1;
            put(0x4e56);
            o += 2;
        } else if (!code)
            put(w);
        else if ((w & 0xf0ff) == 0x60fe) {
            if (depth == 64)
                return false;
            open[depth++] = o;
            second = w != 0x67fe;
            put(w & 0xff00);
            o += 2;
        } else if (w == 0x487a) {
            if (waiting == 64)
                return false;
            pea[waiting][0] = o;
            pea[waiting++][1] = i;
            i += length(t[i]);
            put(w);
            o += 2;
        } else if ((w & 0xf0ff) == 0x6000 || (w & 0xf0f8) == 0x50c8) {
            U v = (depth ? open[depth - 1] : base) - o - t[i] * 256 - t[i + 1];
            i += 2;
            put(w);
            put(v);
        } else {
            unsigned char k[8];
            if (w == 0x4e56)
                base = o;
            put(w);
            n = ext68(w, k);
        }
        for (n = std::min(n, (end - o) / 2); code && n; n--, i += 2)
            put(t[i] * 256 + t[i + 1]);
        if (code && (w == 0x4e75 || (w | 1) == 0x4ed1 || w == 0x4efa)) {
            for (U j = 0; j < waiting; j++) {
                U a = pea[j][0], v = o - a - 2, m = length(t[pea[j][1]]);
                p[a + 2] = v >> 8;
                p[a + 3] = v;
                std::memcpy(p + o, t + pea[j][1], m);
                o += m;
            }
            waiting = 0;
        }
    }
    return o == 246814 && i == folded && !depth && !waiting;
}
inline void links(unsigned char *p, bool mark) {
    U cur = 0;
    int low = 0;
    bool data = true;
    auto close = [&] {
        U v = low & 65535;
        if (mark)
            ltag[cur] = cur && p[cur + 2] * 256u + p[cur + 3] == v;
        else if (ltag[cur]) {
            p[cur + 2] = v >> 8;
            p[cur + 3] = v;
        }
    };
    for (U o = 39452; o + 1 < 245484;) {
        U w = p[o] * 256 + p[o + 1];
        if (data && w != 0x4e56) {
            o += 2;
            continue;
        }
        unsigned char k[8];
        int n = ext68(w, k);
        if (w == 0x4e56) {
            close();
            cur = o;
            low = 0;
        }
        for (int i = 0; i < n; i++)
            if (k[i] == 14)
                low = std::min(low, int(std::int16_t(p[o + 2 + 2 * i] * 256 + p[o + 3 + 2 * i])));
        data = w == 0x4e75 || w == 0x4ed0;
        o += 2 + 2 * n;
    }
    close();
}
template <bool encoding, class Coder> bool process_corpus(Coder &coder, unsigned char *data) {
    Geo geo;
    // These markers describe addresses in the original obj2 byte layout.
    // Resolve them only after the variable-width words are expanded.
    unsigned char tag[246814] = {};

    // The file order is part of the format. The recurrent models start
    // over at obj1. The history tables stay warm for the entire corpus.
    for (const auto &file : files) {
        int index = &file - files;
        if (index == 10)
            for (auto &net : model.net) {
                net.initialize();
                net.window = 16;
                net.stride = 8;
                net.slow = 1;
            }
        model.fields = index >= 4 && index < 10;
        model.pic = index == 13;
        model.binary = index >= 10 && !model.pic;
        // Mixers trained on text and code only slow the image down.
        if (model.pic)
            std::memset(model.mixers, 0, (char *)model.st - (char *)model.mixers);
        model.geoFile = index == 12;
        if (index < 4) {
            if (!breaks.process<encoding>(coder, data, file.size, index))
                return false;
            data += file.size;
            continue;
        }
        if (index == 4) {
            // Replace each rnews byte count with an article boundary. The
            // Lines field only needs the error in the actual body line count.
            constexpr U size = 373828;
            auto *s = breaks.text;
            if constexpr (encoding) {
                U pos = 0;
                for (U off = 0; off < file.size;) {
                    if (off && pos < size)
                        s[pos++] = 0;
                    if (file.size - off < 11 || std::memcmp(data + off, "#! rnews ", 9))
                        return false;
                    off += 9;
                    auto number = [&](U &p) {
                        U result = 0;
                        while (p < file.size && data[p] >= '0' && data[p] <= '9')
                            result = 10 * result + data[p++] - '0';
                        return result;
                    };
                    U len = number(off);
                    if (off >= file.size || data[off++] != 10 || !len || len > file.size - off)
                        return false;
                    U end = off + len, k = off, body = off;
                    while (k + 8 < end && std::memcmp(data + k, "\nLines: ", 8))
                        ++k;
                    k += 8;
                    while (body + 1 < end && (data[body] != 10 || data[body + 1] != 10))
                        ++body;
                    if (k >= body || body + 1 >= end)
                        return false;
                    U after = k;
                    int lines = int(number(after));
                    if (after > body || after == k || data[after] != 10)
                        return false;
                    int delta = int(std::count(data + body + 2, data + end, 10)) - lines;
                    if (delta <= -64 || delta > 191 || pos + (k - off) + 1 + (end - after) > size)
                        return false;
                    std::memcpy(s + pos, data + off, k - off);
                    pos += k - off;
                    s[pos++] = 64 + delta;
                    std::memcpy(s + pos, data + after, end - after);
                    pos += end - after;
                    off = end;
                }
                if (pos != size)
                    return false;
            }
            for (U i = 0; i < size; ++i)
                s[i] = model.process(coder, encoding ? s[i] : 0);
            s[size] = 0;
            U out = 0;
            if constexpr (encoding) {
                std::memcpy(s + size + 1, data, file.size);
            }
            for (U j = 0; j < size; ++j) {
                U end = j, k = 0, body = 0;
                int lines = 0;
                while (s[end]) {
                    if (!body && end + 8 < size && !std::memcmp(s + end, "\nLines: ", 8))
                        k = end + 8;
                    if (body)
                        lines += s[end] == 10;
                    else if (end > j && s[end - 1] == 10 && s[end] == 10)
                        body = 1;
                    ++end;
                }
                if constexpr (encoding) {
                    if (!k || k >= end)
                        return false;
                }
                char a[32], b[32];
                int m = std::snprintf(a, 32, "%d", lines + 64 - s[k]);
                int n = std::snprintf(b, 32, "#! rnews %u\n", end - j + m - 1);
                if constexpr (encoding) {
                    if (out + n + m + end - j - 1 > file.size)
                        return false;
                }
                auto append = [&](const void *p, U n) {
                    std::memcpy(data + out, p, n);
                    out += n;
                };
                append(b, n);
                append(s + j, k - j);
                append(a, m);
                append(s + k + 1, end - k - 1);
                j = end;
            }
            if constexpr (encoding) {
                if (out != file.size)
                    return false;
            }
            if constexpr (encoding) {
                if (std::memcmp(s + size + 1, data, file.size))
                    return false;
            }
            data += file.size;
            continue;
        }
        // Visit the fax rows bottom-up while keeping the output in its
        // original top-down orientation.
        const bool object = index == 11;

        if constexpr (encoding) {
            if (object) {
                U entry = 26594;
                for (U h = 39452, k = 2; k <= 14; ++k, h += 4 + data[h - 6] * 256 + data[h - 5]) {
                    U rank = 0;
                    for (U n = 0; n < data[h - 1]; ++n, entry += 8) {
                        U d = data[entry] * 256 + data[entry + 1], total = 0;
                        for (U j = 0; j < d; j += 2)
                            total += (data[h + j] == 78 && data[h + j + 1] == 86);
                        if (data[h + d] != 78 || data[h + d + 1] != 86 || data[entry + 5] != k ||
                            total > 254)
                            return false;
                        tag[entry] = total - rank;
                        rank = total + 1;
                    }
                }
                if (entry != 29474)
                    return false;
                links(data, true);
                static unsigned char start[246814];
                U n = 0;
                auto W = [&](U o) { return data[o] * 256u + data[o + 1]; };
                auto emit = [&](U v) {
                    fold[n++] = v >> 8;
                    fold[n++] = v;
                };
                auto length = [&](U c) { return c == 63 || c == 64 || c == 192 ? 10 : (c + 2) & ~1u; };
                auto token = [&](U o) -> bool {
                    U w = W(o), v = o + 3 < file.size ? W(o + 2) : 65536;
                    if (ltag[o] && w == 0x4e56)
                        emit(0x4e57);
                    else if (w == 0x4ead && (v & 7) == 2 && v < 4096)
                        emit(0xda00 + (v >> 3));
                    else if (w == 0x3f3c && v < 256)
                        emit(0xed00 + v);
                    else
                        return false;
                    return true;
                };
                auto words = [&](U o, U b) {
                    while (o < b)
                        if (token(o))
                            o += 4;
                        else {
                            emit(W(o));
                            o += 2;
                        }
                };
                words(0, 26594);
                for (U e = 26594; e < 29474; e += 8)
                    fold[n++] = tag[e];
                words(29474, 39452);
                for (U h = 39452, k = 2; k <= 14; ++k) {
                    U end = h - 4 + W(h - 6);
                    for (int pass = 0; pass < 2; pass++) {
                        U target[64], from[64], depth = 0, second = 0, base = 0, waiting = 0;
                        for (U o = h; o < end;) {
                            U w = W(o), v = o + 3 < end ? W(o + 2) : 0;
                            unsigned char kk[8];
                            U m = ext68(w, kk);
                            if (w == 0x4ead && (v == 0x2e2 || v == 0x2ea))
                                m += v == 0x2e2 ? 2 : 4;
                            m = std::min(m, (end - o - 2) / 2);
                            if (!pass)
                                start[o] = 1;
                            else {
                                while (depth > second && target[depth - 1 - second] == o) {
                                    emit(0xf000);
                                    target[depth - 1 - second] = target[depth - 1];
                                    from[depth - 1 - second] = from[depth - 1];
                                    --depth;
                                }
                                second = 0;
                                const bool branch = (w & 0xf0ff) == 0x6000, counted = (w & 0xf0f8) == 0x50c8;
                                int sv = std::int16_t(v);
                                U to = o + 2 + sv;
                                if (w == 0xf000)
                                    return false;
                                if (w == 0x4e56)
                                    base = o;
                                if (token(o)) {
                                    for (U j = 1; j < m; j++)
                                        emit(W(o + 2 + 2 * j));
                                } else if (branch && m == 1 && sv > (w == 0x6700 ? 0 : 2) && to < end && start[to] &&
                                           depth < 64 &&
                                           (!depth || to <= target[depth - 1] ||
                                            (target[depth - 1] == o + 4 && w != 0x6700 &&
                                             (depth < 2 || to <= target[depth - 2])))) {
                                    emit(w + 0xfe);
                                    target[depth] = to;
                                    from[depth++] = o;
                                    second = w != 0x6700;
                                } else if ((branch || counted) && m == 1) {
                                    emit(w);
                                    emit((depth ? from[depth - 1] : base) + 2 - to);
                                } else if (w == 0x487a && m == 1) {
                                    emit(w);
                                    U l = length(data[to]);
                                    std::memcpy(fold + n, data + to, l);
                                    n += l;
                                } else
                                    for (U j = 0; j <= m; j++)
                                        emit(W(o + 2 * j));
                            }
                            waiting += w == 0x487a;
                            o += 2 + 2 * m;
                            if (w == 0x4e75 || (w | 1) == 0x4ed1 || w == 0x4efa)
                                for (; waiting; waiting--)
                                    o += length(data[o]);
                        }
                    }
                    h = end + 8;
                    words(end, k < 14 ? h : file.size);
                }
                if (n != folded)
                    return false;
            }
            if (index == 10)
                vax(data, true);
        }
        for (unsigned offset = 0; offset < file.size;) {
            if (model.pic && offset % 216 == 0)
                data += offset ? -432 : int(file.size) - 216;
            unsigned width = 1;
            U result;
            if (object) {
                for (U i = 0; i < folded; i++) {
                    // LABFOLD
                    fold[i] = model.process(coder, fold[i]);
                }
                if (!unfold(tag))
                    return false;
                data += file.size;
                break;
            } else if (index == 12 && Geo::sample(offset)) {
                if constexpr (encoding) {
                    if (file.size - offset < 4)
                        return false;
                }
                width = 4;
                U raw = 0;
                if constexpr (encoding) {
                    for (unsigned j = 0; j < 4; ++j)
                        raw = raw * 256 + data[j];
                }
                result = geo.process(coder, raw);
            } else {
                result = model.process(coder, encoding ? data[0] : 0);
            }
            for (unsigned j = width; j-- > 0;) {
                if constexpr (encoding) {
                    if (data[j] != (result & 255))
                        return false;
                } else
                    data[j] = result;
                result >>= 8;
            }
            offset += width;
            data += width;
        }
        if (index == 10)
            vax(data - file.size, false);
        if (object) {
            unsigned char *p = plain;
            U entry = 26594;
            for (U h = 39452, k = 2; k <= 14; ++k, h += 4 + p[h - 6] * 256 + p[h - 5]) {
                U rank = 0;
                for (U n = 0; n < p[h - 1]; ++n, entry += 8) {
                    rank = (rank + tag[entry]) & 255;
                    U j = 0;
                    for (U t = ++rank; t; j += 2) {
                        if constexpr (encoding) {
                            if (h + j + 1 >= file.size)
                                return false;
                        }
                        t -= p[h + j] == 78 && p[h + j + 1] == 86;
                    }
                    j -= 2;
                    unsigned char a[] = {(unsigned char)(j >> 8),
                                         (unsigned char)(j),
                                         63,
                                         60,
                                         0,
                                         (unsigned char)(k),
                                         169,
                                         240};
                    std::memcpy(p + entry, a, 8);
                }
            }
            links(p, false);
            if constexpr (encoding) {
                if (std::memcmp(p, data - file.size, file.size))
                    return false;
            } else {
                std::memcpy(data - file.size, p, file.size);
            }
        }
    }
    return true;
}
