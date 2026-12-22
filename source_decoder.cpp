// source_archive.py supplies the array size and decoder specialization.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

using namespace std;
using U = unsigned;
using C = unsigned char;
C compressed[PAYLOAD_SIZE];

struct Coder {
    U lo, hi = ~0u, pos, code;

    void read() {
        code = code * 256 + (pos < sizeof compressed ? compressed[pos] : 0);
        ++pos;
    }

    U bit(U p) {
        U cut = lo + ((uint64_t(hi - lo) * p) >> 16);
        U b = code > cut;
        if (b)
            lo = cut + 1;
        else
            hi = cut;
        while ((lo ^ hi) < 16777216) {
            lo *= 256;
            hi = hi * 256 + 255;
            read();
        }
        return b;
    }
} coder;

#include "codec.hpp"

int main(int argc, char **argv) {
    static C data[corpus_size()];
    auto in = argc == 2 ? fopen(argv[1], "rb") : nullptr;
    U n = sizeof compressed;
    if (!in || fread(compressed, 1, n, in) != n || getc(in) != EOF || fclose(in))
        return 1;
    for (int i = 0; i < 4; i++)
        coder.read();
    if (!process_corpus(data) || coder.pos != n)
        return 1;
    C *ptr = data;
    for (auto file : files) {
        auto out = fopen(file.name, "wbx");
        if (!out || fwrite(ptr, 1, file.size, out) != file.size || fclose(out))
            return 1;
        ptr += file.size;
    }
}
