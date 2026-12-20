#include <cstdio>
#include "codec.hpp"

#include "corpus.inc"

struct Decoder : Interval {
    std::uint32_t code = 0;
    std::size_t pos = 0;

    void read() {
        code = (code << 8) | (pos < sizeof(compressed) ? compressed[pos] : 0);
        ++pos;
    }

    unsigned bit(unsigned p0, unsigned) {
        const auto cut = split(p0);
        unsigned value = code > cut;
        narrow(cut, value);
        while (byte_ready()) {
            shift();
            read();
        }
        return value;
    }
};

int main() {
    static unsigned char data[corpus_size()];
    Decoder decoder;
    for (int i = 0; i < 4; ++i) decoder.read();
    if (!process_corpus<false>(decoder, data) ||
        decoder.pos != sizeof(compressed) || digest(data) != checksum) {
        std::fprintf(stderr, "Invalid embedded corpus\n");
        return 1;
    }

    const unsigned char* next = data;
    for (const File& file : files) {
        // Exclusive creation keeps a second run from overwriting existing files.
        std::FILE* out = std::fopen(file.name, "wbx");
        if (!out) {
            std::perror(file.name);
            return 1;
        }
        const auto written = std::fwrite(next, 1, file.size, out);
        if (std::fclose(out) != 0 || written != file.size) {
            std::fprintf(stderr, "Failed to write %s\n", file.name);
            std::remove(file.name);
            return 1;
        }
        next += file.size;
    }
}
