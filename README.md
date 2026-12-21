# Calgary self-extractor

The complete `build/source.7z` entry is **564,553 bytes**, 447 bytes under
the 565,000-byte goal. It contains `d.cpp`, a C++17 decoder, and `d`, its
only input. Together they reconstruct the 14 [Calgary corpus](https://mattmahoney.net/dc/calgary.html)
files, totaling 3,141,622 bytes.

## Extract the challenge entry

Run in a new directory with the archive one level above it. These commands
target the instruction set of the Intel Core i7 M620. On Apple Silicon,
omit `-march=westmere` and use Apple Clang. Either `bsdtar` or `7zz x` can
unpack the archive.

```sh
bsdtar -xf ../source.7z
g++ -std=c++17 -O3 -march=westmere -ffp-contract=off -fno-math-errno d.cpp -o restore
./restore d
```

Keep `-ffp-contract=off` and avoid fast math. The encoder and decoder
update their models from the same bytes, and differences in floating-point
rounding can change the arithmetic coding interval. The decoder runs in
one thread, checks the input length and creates output files exclusively.

## Challenge limits

The [challenge rules](https://mattmahoney.net/dc/calgary.html) allow a
C++ program with a single input file. They specify six hours on a Core
i7 M620 with 4 GB of memory. The listed 567,847-byte result on December 20,
2026 requires an improvement of at least 1,000 bytes. This package is
3,294 bytes smaller.

The complete x86-64 Linux test passed in **20 minutes 58 seconds** of
decoder time with a peak of **2,989,273,088 bytes** for the container.
This used GCC 12.4 and x86-64 translation on an Apple M4 Max. The exact
runtime on the judge's Core i7 M620 remains unmeasured.

The four networks use about 943 MB for their sparse embeddings and
optimizer state. The history table takes 1,611 MB. The main allocations,
including both of those tables, total about 2.97 GB. See
[the experiment notes](EXPERIMENTS.md) for the memory and size tradeoffs.

## Measured sizes

| Contents | Format | Bytes |
| --- | --- | ---: |
| Decoder source and coded input | 7z, PPMd and store | 564,553 |
| Decoder source and coded input | ZPAQ, method 5 | 565,434 |
| Decoder source and coded input | ZIP | 565,617 |
| macOS self-extractor | 7z, LZMA2 | 580,008 |
| macOS self-extractor | ZPAQ, method 5 | 580,009 |
| macOS self-extractor | ZIP, level 9 | 582,967 |
| macOS self-extractor | bzip2, level 9 | 590,463 |
| macOS self-extractor | Unwrapped | 595,784 |

The source package saves 413 bytes over the Apple Silicon entry at
`6eb4ec5`. These sizes use Apple Clang 17.0.0 and 7-Zip 26.06. Compiler
versions and packaging metadata can change the measured sizes.

## Build and verify

To rebuild the challenge archive from the repository, use Make, a C++17
compiler, Python 3, `unzip` and the [7-Zip command-line tool](https://www.7-zip.org/download.html)
`7zz`. The Makefile accepts `build/7zz`, an installed `7zz`, or
`SEVENZIP=/absolute/path/to/7zz`. Verification uses `bsdtar`, `cmp`
and `shasum`. The native and multi-format tests also require ZPAQ.

```sh
curl -fLO https://mattmahoney.net/dc/calgary.zip
unzip -LL -n calgary.zip -d corpus
make check-size
make test-linux
```

- `make check-size` builds `build/source.7z` and enforces the strict
  565,000-byte limit. The Python packager combines `source_decoder.cpp`
  with the shared model, removes encoder-only branches and shortens
  identifiers. 7z uses PPMd for the source and stores the stream verbatim.
- `make test-linux` requires Docker with `linux/amd64` support and the
  `gcc:12.4` image. It unpacks the archive into an empty directory, mounts
  only that directory, disables networking and swap, and sets a 3,500 MiB
  memory limit. It compiles the decoder and runs it with a six-hour timeout.
- `make source` also produces `build/source.zip` and `build/source.zpaq`.
  `make test-source` checks all three formats contain the same two files
  and compiles and runs the source from the 7z on the host.
- `make` builds the native self-extractor `build/calgary`. `make test`
  checks the 600,000-byte milestone for `build/entry.zpaq`, extracts it,
  compares the executable with the build and runs it in an empty directory.
  `make archives` also wraps the executable with ZIP, 7z and bzip2.

All three extraction tests compare each file byte for byte with the
original and check the published SHA-256 of the files concatenated in
alphabetical order. On an Apple M4 Max the clean encode took 895 seconds.
The native and source tests finished in 889 seconds running concurrently.
The maximum resident set size was about 2.90 GB per process.

## Model

The codec implements its own predictors, online training and arithmetic
coding. External archivers package the finished executable or the decoder
source and its coded input. The networks learn from recovered bytes. The
source includes all constants, including 26 fitted letter widths.

The Makefile's `pack_order` groups similar files together. Both passes
use the same floating-point operations and inclusive 32-bit arithmetic
coding interval.

- Up to 88 contexts track byte sequences, words, character classes,
  structural patterns and previous continuations. Each four-bit tree
  stores counts and the last three outcomes. A two-way hash table
  retains frequently used histories.
- A byte trie predicts by partial matching with exclusion. A separate
  match model follows repeated strings.
- Four 224-unit LSTMs use different seeds, hash mappings and sets of
  14 sparse context embeddings. Each model trains in windows of 16 bytes
  and supplies conditional bit probabilities through a binary tree over
  256 output scores. The mixer receives the average log odds converted
  back to a probability. Only the LSTMs reset at the start of `obj1`.
- The embedding weights and squared gradients use 16-bit storage. The
  network performs arithmetic in 32-bit floats. Eight independent sums
  in each dot product let compilers vectorize while preserving a fixed
  reduction order.
- Thirty-two logistic regressions combine the signals per bit. Updates
  scale with feature energy and the recent squared error of each expert.
  The second layer adapts to bit prefixes, byte histories, character
  classes and words.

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
