# Calgary self-extractor

This is an entry for the
[Calgary corpus compression challenge](https://mattmahoney.net/dc/calgary.html).
The archive is **529,104 bytes** including the decoder and restores all
14 corpus files, 3,141,622 bytes in total. The 537,152-byte archive built
from commit `9241bbf` was added to the challenge page on December 24, 2026.

| Part of `build/calgary.zpaq` | Bytes |
| --- | ---: |
| Arithmetic-coded data `d`, in a stored block | 519,123 |
| C++17 decoder `d.cpp`, under its own ZPAQ model | 9,981 |
| **Complete archive** | **529,104** |

Archive SHA-256 is
`69ab68289e29e788d806c13e409e02b148260c48232fdff989bb846ff544add2`.
The data is 519,064 bytes and the uncompressed decoder 32,233. The
archive contains no trained weights, dictionaries or other prior data:
every model starts empty and learns from the bytes it has already decoded.

## Extract the entry

Run in an empty directory with `calgary.zpaq` one level above it. On
x86-64 Linux with GCC and ZPAQ 7.15, use these commands.

```sh
zpaq x ../calgary.zpaq
g++ -std=c++17 -O3 -march=haswell -ffp-contract=off -fno-math-errno -fopenmp d.cpp -o restore
./restore d
```

The decoder takes exactly one file argument, checks the input length
and creates the 14 output files exclusively. It has few checks against
a damaged archive. Model updates depend on consistent rounding, so keep
`-ffp-contract=off` and avoid fast math. Without OpenMP the networks
run one after another and the output is the same. `-march=haswell`
needs a processor with AVX2. With `-march=westmere` the output is the
same and the restore took 77 minutes in place of 70.

The decoder includes `<bits/stdc++.h>`, so it needs GCC. A GCC build of
the codec on Apple Silicon produces the same data as the Linux build.

## Time and memory

The [challenge rules](https://mattmahoney.net/dc/calgary.html) permit
a C++ source program and its input in one 7z or ZPAQ archive. The
specified machine is a Core i7 M620 with 4 GB of memory and a six-hour
time limit.

The decoder from the archive restored all 14 files in **70 minutes**
with a peak resident size of **3,637 MiB**. Every file matched its
original. That run used GCC 11.4 on four cores of a Ryzen 9 7950X with
two other restores running. The timer excludes compilation. The time on
a Core i7 M620 is unmeasured.

## Rebuild from the original corpus

Use Make, C++17, Python 3, `unzip`, `curl` and `zpaq`. For a fresh Linux
build with parallel encoding, run the following from the repository root.

```sh
curl -fLO https://mattmahoney.net/dc/calgary.zip
unzip -LL -n calgary.zip -d corpus
make CXX=g++ ENCODE_FLAGS="-march=native -fopenmp" build/calgary.zpaq
make CXX=g++ test-zpaq
```

Skip the first two commands if `corpus/` already contains the originals.
For a serial build, including on macOS, omit `ENCODE_FLAGS`. Make does
not track changes to compiler flags.

- `make build/calgary.zpaq` encodes the corpus and writes the entry. The
  first run downloads the libzpaq 7.15 source and checks its digest;
  writing a custom model needs the library, and extracting does not.
  `make test-zpaq` extracts the entry with `zpaq`, compiles the decoder
  with the flags above, restores the files and reports time and peak
  resident memory using GNU time.

The remaining targets build the 7z package of the generated decoder,
which is 6,372 bytes larger at 535,476. They need `7zz` or `7z`; a local
`build/7zz` takes precedence, and `SEVENZIP=/absolute/path/to/7zz`
selects a tool explicitly.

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
  `make test` packs that executable with ZPAQ and requires fewer than
  600,000 bytes.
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
the standalone decoder. `decoder_names.json` records substitutions tuned
for the decoder at `9241bbf`; the packager checks the source digest
before applying the table, so this version's generated decoder keeps
untuned names.

The decoder in the entry is `packing/decoder.cpp.in`, the generated
decoder shortened further by hand, with the data length filled in at
packing time. It does not compile to the same executable as the
generated decoder, and a change to `codec.hpp` needs the same change
there. `packing/zpack.cpp` writes it under the model in
`packing/decoder.cfg`, which travels in the block header, and appends the
data as a stored block.

The order in the Makefile is part of the format.

```text
book1 book2 paper1 paper2 news bib trans progc progp progl obj1 obj2 geo pic
```

Each bit is predicted by several models whose outputs are mixed.

- **Context histories.** Up to 106 contexts track byte histories,
  words, character classes, columns, structural patterns and previous
  continuations. A hash table of 2^25 buckets holds 15 prefixes per
  four-bit tree, each with two counts and the last three bits. Run maps
  record the last byte seen in a context and how often it repeated.
- **Match and suffix models.** A match predictor follows the longest
  repeated string. A byte trie interpolates predictions from suffixes
  up to order ten.
- **Recurrent networks.** Four 512-unit LSTMs each read 14 sparse
  inputs through a different mapping from contexts to embeddings. A
  coupled gate divides each cell update between the previous state and
  the new candidate, and the gate biases start spread across the units
  so that they cover a range of memory lengths. On text they train on
  the last 48 bytes after every 16, and on object files on the last 16
  after every 8; at the start of a run the window is 12 bytes after
  every 4 and grows over the first 30,000 bytes. At the
  start of `obj1` the networks reset while the context histories
  survive. Embeddings and their squared gradients use 16-bit storage,
  and arithmetic uses 32-bit floats.
- **Word network.** On text, a second head predicts the next whole
  word from the four LSTM states and the two previous words. Its
  vocabulary grows as text is decoded, and its scores are recomputed
  after each separator. The byte-level prediction it implies is one
  more input to the mixer.
- **Retrieval.** On text, each position's summed LSTM state is kept as
  128 signed bytes. The newest 32,000 or so positions that share the
  previous byte are searched for the states closest to the present one,
  and the bytes that followed them form one more input to the mixer.
- **Mixing.** For each bit, 40 logistic regressions selected by
  different contexts combine the inputs. Another layer weights their
  predictions by recent context, and four calibration tables correct
  the final log odds.

With OpenMP, four threads run the byte networks and the image networks
run in parallel. Results are combined in a fixed order, so the thread
count does not change the output.

### File-specific models

- **Books and papers** keep their original text order. The language
  model sees spaces in place of line endings and the joined words in
  `book1`. A second pass predicts breaks at spaces or within words from
  fitted character widths, which `fit_widths.cpp` reproduces.
- **`news`** keeps its article order. The decoder infers article
  lengths from boundaries and restores line counts using a small
  correction. News, bibliography and program files share field,
  delimiter, numeric and bracket contexts.
- **`obj1`** is a VAX executable. Relative call targets are coded as
  absolute addresses, and an instruction walk tells the contexts which
  operand of which instruction each byte belongs to.
- **`obj2`** is a Macintosh 68000 application. An exact instruction
  parser supplies operand kinds to the contexts and mixer keys.
  Function offsets are recovered by counting entry instructions, and
  unused word ranges stand in for common operands, branch targets and
  references. The resource blocks have their own branches, and a bitmap
  model covers the cursors, icons and font.
- **`geo`** holds seismic samples as floating-point numbers. Five
  recursive least-squares predictors adapt to signal strength and
  downweight outliers, and their mixture weights follow the probability
  each gave to the recovered sample. The byte models handle the headers.
- **`pic`** is a fax image, coded bottom to top in 216-byte rows and
  restored in its original position. The bit models use the previous
  twelve rows. A patch predictor examines up to 9,000 earlier
  candidates. Twelve small networks with two 192-unit hidden layers
  learn from each selected pixel and replayed examples. The byte trie
  and LSTMs skip the image.

## History

| Commit | Archive bytes |
| --- | ---: |
| This version | 529,104 |
| `9241bbf` | 537,152 |
| `81f0e05` | 538,646 |
| `1c86e72` | 542,159 |
| `c083a59` | 542,581 |
| `628a36f` | 544,737 |
| `235c872` | 546,357 |
| `1de0577` | 548,985 |
| `7729a8c` | 559,835 |

[Experiment notes](EXPERIMENTS.md) give the per-file costs, the
comparisons behind these choices and the trials that did not work.

## License

GPL-3.0. See [LICENSE](LICENSE).
