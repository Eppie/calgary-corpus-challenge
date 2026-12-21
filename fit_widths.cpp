// Reproduce the 26 lowercase letter adjustments in Breaks from book1.
// This experiment runs offline. The decoder only needs its output string.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <iostream>
#include <vector>

int main() {
    std::vector<unsigned char> text(std::istreambuf_iterator<char>(std::cin), {});
    double width[256] = {}, total[256] = {};
    unsigned count = 0;
    for (unsigned pass = 1; pass <= 12; ++pass) {
        std::size_t start = 0;
        for (std::size_t i = 0; i + 1 < text.size(); ++i) {
            if (text[i] != ' ' && text[i] != '\n')
                continue;
            // A lowercase continuation is less likely to start a paragraph.
            if (i - start >= 34 && i - start < 64 && text[i + 1] >= 'a' && text[i + 1] <= 'z') {
                auto end = i + 1;
                while (end < text.size() && text[end] != ' ' && text[end] != '\n' && end - i < 16)
                    ++end;
                // Give the prospective next word three quarters of its width.
                double used = 0;
                for (auto j = start; j < end; ++j)
                    used += (1 + width[std::max(32, int(text[j]))]) * (j < i ? 1 : .75);
                double p = 1 / (1 + std::exp((53 - used) * 1.2));
                double error = (text[i] == '\n') - p;
                for (auto j = start; j < end; ++j)
                    width[std::max(32, int(text[j]))] += error * (j < i ? 1 : .75) * .002 / pass;
                if (pass > 6) {
                    for (int c = 'a'; c <= 'z'; ++c)
                        total[c] += width[c];
                    ++count;
                }
            }
            if (text[i] == '\n')
                start = i + 1;
        }
    }
    if (!count)
        return 1;
    // Round to hundredths, then encode steps of 0.05 relative to 'K'.
    for (int c = 'a'; c <= 'z'; ++c)
        std::putchar('K' + std::lround(std::round(100 * total[c] / count) / 5));
    std::putchar('\n');
}
