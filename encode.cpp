#include "codec.hpp"
#include <cstdio>

struct Encoder : Interval {
    unsigned column = 0;

    void emit() {
        std::printf("0x%02x,", unsigned(low >> 24));
        if (++column == 16) {
            std::putchar('\n');
            column = 0;
        }
        shift();
    }

    unsigned bit(unsigned p0, unsigned value) {
        narrow(split(p0), value);
        while (byte_ready()) emit();
        return value;
    }
};

int main() {
    static unsigned char data[corpus_size()];
    Encoder encoder;
    // Share the Mach-O constant data segment with the file table. This
    // avoids padding the code and compressed array together to a page.
    std::puts("#if defined(__APPLE__) && defined(__MACH__)\n"
              "__attribute__((section(\"__DATA_CONST,__const\")))\n"
              "#endif\n"
              "static constexpr unsigned char compressed[] = {");
    if (std::fread(data, 1, sizeof data, stdin) != sizeof data ||
        std::getchar() != EOF || std::ferror(stdin)) return 1;
    if (!process_corpus<true>(encoder, data)) {
        std::fputs("Corpus transform failed to round-trip\n", stderr);
        return 1;
    }

    // End with a complete code value inside the final interval.
    for (int i = 0; i < 4; ++i) encoder.emit();
    std::printf("\n};\nstatic constexpr unsigned checksum = %uu;\n",
                digest(data));
    return std::fflush(stdout) || std::ferror(stdout);
}
