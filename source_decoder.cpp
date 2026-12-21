// Template for the standalone entry. source_archive.py supplies the array
// size and the decoder-only portion of the shared model.
#include <algorithm>
#include <arm_neon.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <dispatch/dispatch.h>

using namespace std;
using U = unsigned;
using C = unsigned char;
static C compressed[PAYLOAD_SIZE];

struct Coder {
    U lo = 0, hi = ~0u, pos = 0, code = 0;

    void read() {
        code = code * 256 + (pos < sizeof compressed ? compressed[pos] : 0);
        ++pos;
    }

    U bit(U p, U) {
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
};

#include "codec.hpp"

int main(int argc, char **argv) {
    Coder decoder;
    static C data[corpus_size()];
    auto in = argc == 2 ? fopen(argv[1], "rb") : nullptr;
    U n = sizeof compressed;
    if (!in || fread(compressed, 1, n, in) != n || getc(in) != EOF || fclose(in))
        return 1;
    for (int i = 0; i < 4; i++)
        decoder.read();
    if (!process_corpus(decoder, data) || decoder.pos != n)
        return 1;
    C *ptr = data;
    for (auto file : files) {
        auto out = fopen(file.name, "wbx");
        if (!out || fwrite(ptr, 1, file.size, out) != file.size || fclose(out))
            return 1;
        ptr += file.size;
    }
}
