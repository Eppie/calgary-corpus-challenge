#include <cstdio>
#include <bzlib.h>

struct File {
    const char* name;
    unsigned int size;
};

#include "corpus.inc"

constexpr unsigned int corpus_size() {
    unsigned int total = 0;
    for (const File& file : files) total += file.size;
    return total;
}

int main() {
    // Verify the complete stream, including its CRC, before creating any files.
    static char data[corpus_size()];
    unsigned int size = sizeof(data);
    const int status = BZ2_bzBuffToBuffDecompress(
        data, &size, reinterpret_cast<char*>(compressed), sizeof(compressed), 0, 0);
    if (status != BZ_OK || size != sizeof(data)) {
        std::fprintf(stderr, "Invalid embedded corpus\n");
        return 1;
    }

    const char* next = data;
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
