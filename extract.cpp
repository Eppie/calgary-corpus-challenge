#include <cstdio>

struct File {
    const char* name;
    const unsigned char* data;
    std::size_t size;
};

#include "corpus.inc"

int main() {
    for (const File& file : files) {
        // Exclusive creation keeps a second run from overwriting existing files.
        std::FILE* out = std::fopen(file.name, "wbx");
        if (!out) {
            std::perror(file.name);
            return 1;
        }
        const auto written = std::fwrite(file.data, 1, file.size, out);
        if (std::fclose(out) != 0 || written != file.size) {
            std::fprintf(stderr, "Failed to write %s\n", file.name);
            std::remove(file.name);
            return 1;
        }
    }
}
