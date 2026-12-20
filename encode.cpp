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
    static Model model;
    Encoder encoder;
    std::puts("static constexpr unsigned char compressed[] = {");
    for (int c; (c = std::getchar()) != EOF; )
        model.process(encoder, c);
    if (std::ferror(stdin)) return 1;

    // End with a complete code value inside the final interval.
    for (int i = 0; i < 4; ++i) encoder.emit();
    std::printf("\n};\nstatic constexpr unsigned checksum = %uu;\n",
                unsigned(model.checksum));
    return std::fflush(stdout) || std::ferror(stdout);
}
