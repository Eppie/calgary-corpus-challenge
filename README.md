# Calgary self-extractor

This C++17 program reconstructs the 14 [Calgary corpus](https://mattmahoney.net/dc/calgary.html)
files from a single executable. The project implements its own compression
model and arithmetic coder. ZPAQ wraps the finished executable to reach
the current goal of **under 600,000 bytes for the complete archive**.

## Build and verify

The tested platform is Apple Silicon macOS with Clang. Use Make, a C++17
compiler, ZPAQ, and `shasum`. For a fresh clone, fetch the input files once.

```sh
curl -fLO https://mattmahoney.net/dc/calgary.zip
unzip -LL -n calgary.zip -d corpus
make test
```

- `make` builds `build/calgary` without an external compressor.
- `make test` creates `build/entry.zpaq`, checks the archive size, extracts
  it into a temporary directory, compares the executable with the build,
  and runs it. It compares all 14 files byte for byte and checks the
  published SHA-256 in alphabetical order.
- `make archives` also tests packaging with ZIP, 7z via bsdtar, and bzip2.
  Each archive contains only the executable. The encoder and source stay
  outside the archive.

The measured ARM64 executable was 611,992 bytes, including 585,462 bytes
of coded data. Archive sizes include the entire executable.

| Format | Bytes |
| --- | ---: |
| ZPAQ, method 5 | 599,020 |
| 7z, LZMA2 | 599,355 |
| ZIP, level 9 | 599,594 |
| bzip2, level 9 | 603,960 |

## Extract

From the repository root, use a fresh directory.

```sh
mkdir output
(cd output && zpaq x ../build/entry.zpaq && ./calgary)
```

The executable takes no arguments. It checks the stream length and an
FNV-1a checksum before creating files. It stops if a destination exists,
leaving earlier outputs intact. The macOS build is for local testing.
The official challenge accepts compiled entries for Linux and Windows.

## How it works

The encoder groups books and papers, then other text, programs, binaries
and the image. The decoder uses the same `pack_order` from the Makefile.
The model retains its state between files. In the ordering experiment,
an earlier version produced 620,452 bytes with shared state and 639,186
bytes with a full reset before each file.

Up to 56 contexts describe recent bytes, words, character classes, record
strides and other patterns. A match search predicts repeated strings. A
byte trie uses prediction by partial matching to estimate a distribution
over the next byte. Sixteen logistic regressions combine these signals at
each bit. A second layer blends their predictions, and both layers learn
from the decoded bit. The model needs no pretrained weights.

The image model looks at pixels to the left and in the previous three
216-byte rows. For `geo`, the codec preserves the record headers and uses
recursive least squares to predict numeric samples on their original
quantization grid. The encoder checks that the transform is reversible.

ARM64 builds use NEON fused multiply-add instructions for the mixer.
Both halves use the same floating-point operations and 32-bit arithmetic
coding interval. Rebuild both together when changing architectures.
The main context table uses 1 GiB. An extraction on the development Mac
took about 37 seconds and used 1.17 GiB of peak resident memory.
