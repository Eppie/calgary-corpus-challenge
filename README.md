# Calgary self-extractor

The challenge entry is **537,152 bytes** including the decoder. It restores
all 14 [Calgary corpus](https://mattmahoney.net/dc/calgary.html) files,
3,141,622 bytes in total. The challenge page lists it as the smallest
entry, added on December 24, 2026.

The entry at `81f0e05` took 538,646 bytes, the one at `1c86e72` 542,159, the one at `c083a59` 542,581, the one at `628a36f` 544,737, the one at `235c872` 546,357,
the one at `1de0577` 548,985 and
the one at `7729a8c` took 559,835 bytes.

Run maps, 14 more contexts and 8 more mixer sets for the text files,
and a network loss that also follows the error of the coded probability,
saved 3,294 bytes of data for 666 more bytes of decoder. Restoring
`obj1` call targets as absolute addresses, an exact 68000 instruction
parser for `obj2` with operand kinds in its contexts and mixer keys, and
row contexts for the `obj2` font and the `geo` headers saved another
2,283 bytes of data for 663 bytes of decoder. Twelve `pic` networks
with early replay, text networks that train on the last 48 bytes after
every 16, object-file networks that train on the last 16 after every 8,
and more final-layer weight sets for text saved 2,519 bytes of data for
363 bytes of decoder. Four more `obj2` instruction contexts, a finer
run-map confidence state and two retuned mixer steps for text saved 551
bytes of data for 129 bytes of decoder.

A word-level network for text, block-structured branches for `obj2`
with contexts from that structure, and a bitmap model for its cursors,
icons and font saved 5,133 bytes of data for 1,620 bytes of decoder.
The word network predicts the next word from the four LSTM states and
the two previous words over a vocabulary that grows as text is decoded.
The bounded restore took 1h 01m on a machine running other jobs, with a
peak resident size of 3,531 MiB, so the memory cap for that test is now
3,789 MiB.

Removing parts that no longer paid saved 932 bytes of data and 498
bytes of decoder: the residual loss for the LSTMs, some duplicated
contexts and per-context weight rows, and decoder-side validity checks.
Word scores are also recomputed after each separator, and object files
train the LSTM matrices at full rate. The decoder no longer rejects a
damaged archive at the removed checks. The bounded restore took 51
minutes on a machine running other jobs, with a peak resident size of
3,531 MiB. Extraction time
and memory have not been remeasured on an idle machine. The timings
below are for `1de0577`.

The five-network version at `fdec76c` takes 548,833 bytes. Using four
networks added 152 bytes to the archive and reduced extraction time
from 45m 52s to 23m 32s on the test machine. Peak resident memory
fell by about 396 MiB.

| Part of `build/source.7z` | Bytes |
| --- | ---: |
| Arithmetic-coded data `d`, stored verbatim | 524,963 |
| C++17 decoder `d.cpp`, PPMd order 7 | 12,063 |
| 7z headers | 126 |
| **Complete archive** | **537,152** |

Archive SHA-256 for the Linux build with p7zip 16.02 is
`2a336b8fdfbd4b45fe02d2877f81ddcf1159f080e4c72f4581c795ca2ac36106`.
The uncompressed decoder is 30,795 bytes.

## Extract the entry

Run in an empty directory with `source.7z` one level above it. On x86-64
Linux with GCC, use these commands.

```sh
7z x ../source.7z
g++ -std=c++17 -O3 -march=westmere -ffp-contract=off -fno-math-errno -fopenmp d.cpp -o restore
./restore d
```

The challenge page records the entry as run this way. The full tests
here set `OMP_STACKSIZE=2M OMP_PROC_BIND=spread`, which is optional.

The decoder takes exactly one file argument. It learns from the bytes
it reconstructs. It checks input length and creates the 14 output files
exclusively. Model updates depend on consistent rounding, so keep
`-ffp-contract=off` and avoid fast math.

On macOS, use `7zz x` or `bsdtar -xf` and compile with Apple Clang.
Omitting OpenMP runs the independent predictors serially. The full
test ran on Linux. This macOS command remains untested for this version.

```sh
bsdtar -xf ../source.7z
clang++ -std=c++17 -O3 -ffp-contract=off -fno-math-errno d.cpp -o restore
./restore d
```

## Verification and limits

The [challenge rules](https://mattmahoney.net/dc/calgary.html) permit
a C++ source program and its input in one 7z archive. The specified
machine is a Core i7 M620 with 4 GB of memory and a six-hour time limit.

Rebuilding from the original files reproduced the archive byte for
byte. On two physical cores with four hardware threads, `make test-bounded`
restored all 14 files in **23m 32s** and used **2,969 MiB** of peak
resident memory. Every file matched its original, and the combined
SHA-256 matched the published value. The timer excludes compilation.

The Linux test used GCC 11.4 on a Ryzen 9 7950X under WSL2. The Westmere
target restricts the instruction set. The actual time on a Core i7 M620
remains unmeasured. The decoder's main allocations total about 3,035 MiB,
including 1,024 MiB for the byte histories and 1,542 MiB for recurrent
embeddings and their optimizer state.

## Rebuild from the original corpus

Use Make, C++17, Python 3, `unzip` and either `7zz` or `7z`. A local
`build/7zz` takes precedence. To select a tool explicitly, pass
`SEVENZIP=/absolute/path/to/7zz`. For a fresh Linux build with parallel
encoding, run the following from the repository root.

```sh
curl -fLO https://mattmahoney.net/dc/calgary.zip
unzip -LL -n calgary.zip -d corpus
make CXX=g++ ENCODE_FLAGS="-march=native -fopenmp" check-size
make unpack-source
make CXX=g++ test-bounded
```

Skip the first two commands if `corpus/` already contains the originals.
For a serial build, including on macOS, use `make check-size` without
the extra flags. Make does not track changes to compiler flags.

- `make check-size` builds `build/source.7z` and requires fewer than
  550,000 bytes. `make unpack-source` copies the exact archive members
  to `build/entry/d.cpp` and `build/entry/d`.
- `make test-bounded` compiles the packed decoder on x86-64 Linux,
  runs it under a 3,789 MiB address space cap and a six-hour timeout,
  and reports time and peak resident memory using GNU time.
- `make test-source` runs a host build of the same decoder with no
  resource limits. Use `DECODE_FLAGS=-fopenmp` with GCC to enable parallelism.
- `make test-linux` runs the check in a Linux x86-64 Docker container
  with a 3,500 MiB memory limit, swap disabled and networking off.
  The default image is `gcc:12.4`. Only the entry directory is mounted.
- `make` builds a native self-extracting executable at `build/calgary`.
  `make test` checks the earlier 600,000-byte ZPAQ target for that executable.
  `make archives` compares native executable wrappers.
- `make source` also creates ZIP and ZPAQ packages. `make test-wrappers`
  checks that all three packages have identical contents. These two
  targets and the native archive comparisons require ZPAQ.

Each restore test runs in a fresh directory, compares every output with
`cmp`, then uses `shasum` to check the published SHA-256 of all files in
alphabetical order. The originals are only used for encoding and comparison.

## How the archive works

The C++ codec performs the prediction, online training and 32-bit
arithmetic coding. `source_archive.py` combines `source_decoder.cpp` with
the shared `codec.hpp`, removes encoder branches, then shortens names in
the standalone decoder. `decoder_names.json` records those substitutions.
The packager checks the source digest before applying the table and the
decoder digest afterwards. A changed translation unit skips the tuned
names and can produce a larger package.

The order in the Makefile is part of the format.

```text
book1 book2 paper1 paper2 news bib trans progc progp progl obj1 obj2 geo pic
```

- Up to 88 contexts track byte histories, words, character classes,
  structural patterns and previous continuations. A two-way hash table
  holds 15 prefixes per four-bit tree. Each prefix records two counts
  and the last three bits. A match predictor follows repeated strings.
  A byte trie interpolates predictions from suffixes up to order ten.
- Four 512-unit LSTMs each use 14 sparse inputs and a different mapping
  from contexts to embeddings. A coupled gate divides each cell update
  between the previous state and the new candidate. Training uses
  32-byte windows. At the start of `obj1` the LSTMs reset, while the
  context histories survive. The archive contains no trained network weights.
- Embeddings and their squared gradients use 16-bit storage. Arithmetic
  uses 32-bit floats. The matrix updates accumulate gradients one row
  at a time, visiting saved frames in reverse order. With OpenMP, four
  threads train the byte predictors and two train the image predictors.
  Their log odds are combined in a fixed order.
- For each bit, 32 logistic regressions combine the input features.
  Another layer weights their predictions by recent context. Four
  calibration tables correct the final log odds.

### File-specific models

- The books and papers retain their original text order. The language
  model sees spaces in place of line endings and the joined words in
  `book1`. A second pass predicts breaks at spaces or within words,
  including 691 instances of `+` followed by a newline. The 91 fitted
  character widths in `codec.hpp` can be reproduced with `fit_widths.cpp`.
- `news` retains its article order. The decoder infers article lengths
  from boundaries and restores line counts using a small correction.
  News, bibliography and program files share field, delimiter, numeric
  and bracket contexts.
- In `obj2`, function offsets are recovered by counting entry instructions.
  Unused word ranges stand in for common operands, branch targets,
  paired loops and references to constants. Three LSTMs use instruction
  contexts in the code section and one retains fixed byte strides.
- Five recursive least-squares predictors model the floating-point
  samples in `geo`. They adapt to signal strength and downweight
  outliers. Their mixture weights depend on the probability assigned
  to the recovered sample. The byte models handle the headers.
- The fax image `pic` is coded bottom to top in 216-byte rows. The
  decoder restores each row in its original position. The bit models
  use the previous twelve rows and distinguish the two columns at
  pixel 820. A patch predictor examines up to 9,000 earlier candidates.
  Six neural networks with two 192-unit hidden layers learn from each
  selected pixel and four replayed examples. The byte trie and LSTMs
  skip the image.

[Experiment notes](EXPERIMENTS.md) give the per-file costs, comparisons
and tradeoffs behind these choices.
