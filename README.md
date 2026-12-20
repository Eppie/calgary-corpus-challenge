# Calgary self-extractor

This C++17 codec reconstructs the 14 [Calgary corpus](https://mattmahoney.net/dc/calgary.html)
files. The current goal is **under 565,000 bytes for the complete archive**.
The coded data takes 563,404 bytes. The smallest complete package takes
572,800 bytes and needs a further 7,801-byte reduction.

The codec implements its own models, online training and arithmetic coding.
External archivers only package the finished executable or the decoder
source and its coded input. No trained weights or corpus files are needed
at extraction time.

## Measured sizes

| Contents | Format | Bytes |
| --- | --- | ---: |
| Decoder source and coded input | ZPAQ, method 5 | 572,800 |
| Decoder source and coded input | ZIP | 572,909 |
| macOS self-extractor | ZPAQ, method 5 | 582,164 |
| macOS self-extractor | 7z, LZMA2 | 582,532 |
| macOS self-extractor | ZIP, level 9 | 583,522 |
| macOS self-extractor | bzip2, level 9 | 589,863 |
| macOS self-extractor | Unwrapped | 612,376 |

The previous executable archive at `63c25e6` took 599,020 bytes. Packaging
metadata and compiler versions can change the measured sizes. The local
target is Apple Silicon macOS with Clang. The challenge accepts compiled
entries for Linux and Windows. The source package also uses ARM NEON
and has only been tested on this Mac.

## Build and verify

Use Make, Clang with C++17 support, ZPAQ and `shasum`. The optional source
package needs Python 3 and `unzip`. Fetch the input files once in a fresh
clone, then allow several minutes per encode or decode.

```sh
curl -fLO https://mattmahoney.net/dc/calgary.zip
unzip -LL -n calgary.zip -d corpus
make -j2 test test-source
```

- `make` builds `build/calgary` without an external compressor.
- `make test` packages the executable as `build/entry.zpaq`, checks the
  previous 600,000-byte milestone, extracts it, compares the executable
  with the build and runs it in an empty directory.
- `make archives` also wraps the executable with ZIP, 7z via bsdtar and bzip2.
- `make source` produces `build/source.zip` and `build/source.zpaq`.
  Each contains the standalone decoder `d.cpp` and its binary input `d`.
  The Python script compacts the C++ text and packages the files.
- `make test-source` checks that the two source packages contain the
  same files, compiles the extracted C++ and runs it with `d` as its argument.

Both tests compare every output byte with the original and check the
published SHA-256 of the concatenated files in alphabetical order.
The decoder checks stream length and refuses to overwrite existing files.
The tests handle verification of file contents.

## Extract

From the repository root, choose one package and use a fresh directory.
The macOS executable takes no arguments.

```sh
mkdir output
(cd output && zpaq x ../build/entry.zpaq && ./calgary)
```

The smaller source entry requires one compilation step.

```sh
mkdir source-output
cd source-output
zpaq x ../build/source.zpaq
c++ -std=c++17 -O3 -ffp-contract=off d.cpp -o restore
./restore d
```

## Model

The Makefile's `pack_order` groups similar files together. Both passes
use the same floating-point operations and inclusive 32-bit arithmetic
coding interval. The decoder updates its predictors from recovered data
in exactly the same order as the encoder.

- Up to 88 contexts track byte sequences, words, character classes,
  structural patterns and previous continuations. Each four-bit tree
  stores counts and the last three outcomes. A two-way hash table
  retains frequently used histories.
- A byte trie predicts by partial matching with exclusion. A separate
  match model follows repeated strings.
- A 192-unit LSTM combines eight sparse context embeddings and learns
  online in windows of 32 bytes. It supplies conditional bit probabilities
  through a binary tree over its 256 output scores. Only the LSTM resets
  at the transition to object code.
- Thirty-two logistic regressions combine these signals per bit. A second
  layer blends the predictions and learns from each decoded bit. The
  LSTM and mixers use ARM NEON fused multiply-add instructions. Keep
  `-ffp-contract=off` on both passes to preserve the remaining rounding.

### File-specific predictions

- The books and papers share a symbol for spaces and newlines. After
  decoding the normalized text, a separate model recovers the breaks
  from column position, upcoming word length and nearby characters.
- News, bibliography and program files use header, number, delimiter
  and bracket contexts.
- Object files use 16-bit instruction and operand histories. Two common
  opcode/operand pairs in `obj2` fit in unused word ranges. The encoder
  checks the inverse substitution against the input.
- The `geo` predictor uses recursive least squares and a heavy-tailed
  residual distribution over the original sample grid. Record headers
  go through the byte models.
- The `pic` bit model looks left and along vertical and diagonal paths
  in seven preceding 216-byte rows. It skips the byte trie and LSTM.
