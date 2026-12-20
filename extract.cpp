#include <cstdio>
#include "codec.hpp"

#include "corpus.inc"

constexpr unsigned int corpus_size() {
    unsigned int total = 0;
    for (const File& file : files) total += file.size;
    return total;
}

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
    static Model model;
    static unsigned char data[corpus_size()];
    Decoder decoder;
    for (int i = 0; i < 4; ++i) decoder.read();
    unsigned offset = 0;
    for (const File& file : files) {
        model.start_file(file.name);
        for (unsigned i = 0; i < file.size; ++i)
            data[offset++] = model.process(decoder);
    }
    if (decoder.pos != sizeof(compressed) || model.checksum != checksum) {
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
