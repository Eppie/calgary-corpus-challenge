// Write the entry as a streaming ZPAQ archive. The decoder's model travels
// in its block header, so the stock zpaq program extracts it.
#include "libzpaq.h"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <string_view>

void libzpaq::error(const char *message) {
    std::cerr << message << '\n';
    std::exit(1);
}

static std::string read_file(const char *path) {
    std::ifstream file(path, std::ios::binary);
    if (!file || file.peek() == EOF)
        libzpaq::error(path);
    return {std::istreambuf_iterator<char>(file), {}};
}

// The PCOMP program in decoder.cfg reverses this mapping. Bytes below
// 128 define the punctuation table. The top bits of each subsequent
// byte distinguish lowercase, uppercase, digits and punctuation.
static void encode(const std::string &source, libzpaq::StringBuffer &input) {
    const std::string_view punctuation = "!),;/*-+^&><|?%:(\" {~=.[_\\\n#";
    input.write(punctuation.data(), punctuation.size());
    for (char c : source) {
        if (c >= 'a' && c <= 'z')
            input.put(128 + c - 'a');
        else if (c >= 'A' && c <= 'Z')
            input.put(160 + c - 'A');
        else if (c >= '0' && c <= '9')
            input.put(197 + c - '0');
        else {
            // PCOMP remembers the matching closer on a stack.
            auto index = punctuation.find(c == ']' || c == '}' ? ')' : c);
            if (index == punctuation.npos)
                libzpaq::error("Unsupported character in d.cpp");
            input.put(224 + index);
        }
    }
}

// Usage: zpack d.cpp decoder.cfg d > archive.zpaq
// The first block holds the decoder under the custom model. The second
// stores the arithmetic-coded data without modelling it.
int main(int argc, char **argv) {
    if (argc != 4)
        libzpaq::error("usage: zpack d.cpp decoder.cfg d");
    const auto source = read_file(argv[1]);
    const auto model = read_file(argv[2]);
    const auto data = read_file(argv[3]);
    libzpaq::StringBuffer input, output;
    encode(source, input);
    {
        libzpaq::Compressor compressor;
        compressor.setInput(&input);
        compressor.setOutput(&output);
        compressor.startBlock(model.c_str(), nullptr);
        compressor.startSegment("d.cpp");
        compressor.compress();
        compressor.endSegment();
        compressor.endBlock();
    }
    const auto source_bytes = output.size();
    {
        libzpaq::StringBuffer stored;
        stored.write(data.data(), data.size());
        libzpaq::Compressor compressor;
        compressor.setInput(&stored);
        compressor.setOutput(&output);
        compressor.startBlock("comp 0 0 0 0 0 hcomp halt end", nullptr);
        compressor.startSegment("d");
        compressor.compress();
        compressor.endSegment();
        compressor.endBlock();
    }
    std::cerr << "d.cpp " << source.size() << " -> " << source_bytes << ", d "
              << data.size() << " -> " << output.size() - source_bytes << '\n';
    // Delimiters inside string literals or new syntax can invalidate the
    // stack transform. Never publish an archive that fails to round-trip.
    const std::string archive(output.c_str(), output.size());
    libzpaq::StringBuffer restored;
    libzpaq::decompress(&output, &restored);
    if (std::string_view(restored.c_str(), restored.size()) != source + data)
        libzpaq::error("ZPAQ output differs from the inputs");
    std::cout.write(archive.data(), archive.size()).flush();
    return !std::cout;
}
