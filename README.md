# Calgary self-extractor

This C++17 codec reconstructs the 14 [Calgary corpus](https://mattmahoney.net/dc/calgary.html)
files. The complete `build/source.7z` archive is **564,966 bytes**,
34 bytes under the 565,000-byte target. It contains the C++ decoder and
one binary input. Compile the decoder once, then run it in the directory
where you want the files. See [Extract](#extract) for commands.

The codec implements its own models, online training and arithmetic coding.
External archivers only package the finished executable or the decoder
source and its coded input. The networks learn from recovered bytes. The
source includes all constants, including 26 fitted letter widths.

## Measured sizes

| Contents | Format | Bytes |
| --- | --- | ---: |
| Decoder source and coded input | 7z, PPMd and store | 564,966 |
| Decoder source and coded input | ZPAQ, method 5 | 565,625 |
| Decoder source and coded input | ZIP | 565,999 |
| macOS self-extractor | ZPAQ, method 5 | 575,931 |
| macOS self-extractor | 7z, LZMA2 | 576,335 |
| macOS self-extractor | ZIP, level 9 | 578,385 |
| macOS self-extractor | bzip2, level 9 | 583,912 |
| macOS self-extractor | Unwrapped | 595,928 |

The 7z source package saves 5,204 bytes over `9b97db7`. See
[the experiment notes](EXPERIMENTS.md) for per-file results. These sizes
use Apple Clang 17.0.0 and 7-Zip 26.06. Compiler versions and packaging
metadata can change the measured sizes.

This is an Apple Silicon macOS result. It uses ARM NEON and Grand Central
Dispatch, and exceeds the 4 GB memory budget of the Intel test machine in
the [official challenge rules](https://mattmahoney.net/dc/calgary.html).

## Build and verify

Use Make, Clang with C++17 support, ZPAQ and `shasum`. The source
package needs Python 3, `unzip`, `bsdtar` and the [7-Zip command-line
tool](https://www.7-zip.org/download.html) `7zz`. The Makefile accepts
`build/7zz`, an installed `7zz`, or `SEVENZIP=/absolute/path/to/7zz`.
Fetch the input files once in a fresh clone. On an M4 Max, encoding took
392 seconds with a peak resident set of 7.08 GiB. Allow several minutes
for extraction as well. The commands below run the tests sequentially.
With sufficient memory, `make -j2 test test-source` runs both extraction
tests together. They finished in 458 seconds on the same Mac.

```sh
curl -fLO https://mattmahoney.net/dc/calgary.zip
unzip -LL -n calgary.zip -d corpus
make test-source
make test
```

- `make` builds `build/calgary` without an external compressor.
- `make test` packages the executable as `build/entry.zpaq`, checks the
  previous 600,000-byte milestone, extracts it, compares the executable
  with the build and runs it in an empty directory.
- `make archives` also wraps the executable with ZIP, 7z via bsdtar and bzip2.
- `make source` produces `build/source.7z`, `build/source.zip` and `build/source.zpaq`.
  Each contains the standalone decoder `d.cpp` and its binary input `d`.
  The Python script combines the model with `source_decoder.cpp`, removes
  encoder-only branches and shortens identifiers.
  The 7z package uses PPMd on the source and stores the stream verbatim.
- `make test-source` enforces the strict 565,000-byte limit on `source.7z`,
  checks that all three source packages contain identical files, compiles the
  extracted C++ and runs it with `d` as its argument.

Both tests compare every output byte with the original and check the
published SHA-256 of the concatenated files in alphabetical order.
The decoder checks stream length and refuses to overwrite existing files.

## Extract

From the repository root, choose one package and use a fresh directory.
The smallest entry requires one compilation step.

```sh
mkdir source-output
cd source-output
bsdtar -xf ../build/source.7z
c++ -std=c++17 -O3 -ffp-contract=off d.cpp -o restore
./restore d
```

The larger precompiled macOS executable takes no arguments.

```sh
mkdir output
(cd output && zpaq x ../build/entry.zpaq && ./calgary)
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
- Three 224-unit LSTMs train in parallel with different seeds and sets of
  14 sparse context embeddings. Each model learns in windows of 16 bytes
  and supplies conditional bit probabilities through a binary tree over
  256 output scores. The mixer receives the average log odds converted
  back to a probability. Only the LSTMs reset at the start of `obj1`.
- Thirty-two logistic regressions combine these signals per bit. Updates
  scale with feature energy and the recent squared error of each expert.
  The second layer adapts to bit prefixes, byte histories, character
  classes and words. The LSTMs and mixers use ARM NEON fused multiply-add
  instructions. Keep `-ffp-contract=off` on both passes to preserve the
  remaining rounding.

### File-specific predictions

- The books and papers share a symbol for spaces and newlines. After
  decoding the normalized text, a separate model recovers the breaks
  from column position, upcoming word length and nearby characters. For
  `book1` it also estimates how much space each letter takes on the line.
- News, bibliography and program files use header, number, delimiter
  and bracket contexts.
- Object files use 16-bit instruction and operand histories. Two common
  opcode/operand pairs in `obj2` fit in unused word ranges. The encoder
  checks the inverse substitution against the input.
- The `geo` predictor uses recursive least squares and a heavy-tailed
  residual distribution over the original sample grid. Record headers
  go through the byte models.
- The `pic` bit model looks left and along vertical and diagonal paths
  and uses four widths of vertical strips over up to twelve preceding
  216-byte rows. It skips the byte trie and the LSTMs.
