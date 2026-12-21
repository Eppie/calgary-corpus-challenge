# Tuning the Calgary entry

All sizes below are bytes. A stream includes arithmetic coder termination.
A package includes everything needed for extraction on the tested platform,
including either the executable or the C++ decoder. The target applies to
the package.

## Portable four-network entry

The complete archive measures 564,553 bytes. Its two 7z blocks contain
556,337 bytes of arithmetic-coded data and 8,090 bytes of PPMd-compressed
source. The headers take 126 bytes. Compared with `6eb4ec5`, the stream
saved 233 bytes and the source saved 180.

### Memory budget

| Component | Bytes |
| --- | ---: |
| History buckets, 2²⁵ × 48 | 1,610,612,736 |
| Four embedding tables, including optimizer state | 943,194,112 |
| Model including byte trie, recurrent matrices and mixers | 391,104,736 |
| Line break model | 20,199,420 |
| Input and output buffers | 3,697,959 |
| Total before stack, allocator and runtime overhead | 2,968,808,963 |

These sizes use the measured C++ layouts on the development Mac. The
previous encoder used 7.08 GiB of resident memory. Each new network
has 65,536 hashed embedding rows plus 256 direct byte rows. Each row
stores 896 weights and 896 accumulated squared gradients in 16 bits each.
A load restores the upper 16 bits of a 32-bit float and zeros the lower
half. A store rounds before discarding the low half. Explicit `memcpy`
avoids type-punning assumptions. The network performs the calculations in
single precision.

The byte trie reached 8,063,757 nodes before `pic`. Reducing the reserved
capacity from 30 million to nine million saved 252 MB of address space.
Only pages actually touched contribute to resident memory. The table size
stays fixed when the neural model resets before `obj1`.

### Full-corpus trials

The first set used the same three network input patterns as the previous
entry. All used portable arithmetic. The groups below isolate the effect
of changing the history table or neural storage within this set.

| History buckets | Embedding rows per network, excluding byte rows | Storage | Coded bytes |
| ---: | ---: | --- | ---: |
| 2²⁴ | 65,536 | Float32 | 558,114 |
| 2²⁵ | 65,536 | Float32 | 557,582 |
| 2²⁴ | 65,536 | Float32 with row eviction on collision | 561,279 |
| 2²⁴ | 131,072 | Rounded 16-bit | 557,800 |
| 2²⁵ | 131,072 | Rounded 16-bit | 557,294 |

I kept the larger history table, gave each network its own mapping from
contexts to embedding rows and tested groups of networks with different
inputs. The next sweep kept the same five networks and varied only the
learning rate of the final correction tables.

| Correction rate | Coded bytes |
| ---: | ---: |
| 0.024 | 557,036 |
| 0.012 | 556,348 |
| 0.008 | 556,152 |
| 0.005 | 556,032 |
| 0.002 | 555,965 |
| Tables removed | 556,051 |

Four networks left more headroom for the operating system. With the
selected four, the 0.002 correction rate saved 89 stream bytes but cost
97 more bytes for source and headers. Removing the tables won by eight
bytes overall. Adding a fifth network to the version without corrections
saved 286 coded bytes but needed another 242 MB of network state.

### Per-file changes

The first row includes the four arithmetic termination bytes in both
runs. Negative savings mark regressions. Earlier files affect later ones
because the models share state.

| File | Mac `6eb4ec5` | Portable | Saved |
| --- | ---: | ---: | ---: |
| book1 | 183,777 | 183,267 | 510 |
| book2 | 111,820 | 111,791 | 29 |
| paper1 | 9,839 | 9,857 | -18 |
| paper2 | 15,780 | 15,782 | -2 |
| news | 79,274 | 79,474 | -200 |
| bib | 17,196 | 17,209 | -13 |
| trans | 9,452 | 9,490 | -38 |
| progc | 7,815 | 7,879 | -64 |
| progp | 6,568 | 6,609 | -41 |
| progl | 9,285 | 9,324 | -39 |
| obj1 | 7,373 | 7,378 | -5 |
| obj2 | 41,382 | 41,296 | 86 |
| geo | 38,449 | 38,444 | 5 |
| pic | 18,560 | 18,537 | 23 |
| Total | 556,570 | 556,337 | 233 |

### Portability checks

All matrix and mixer reductions use a fixed order. The ordinary C++ loops
allow vectorization without requiring the Apple ARM intrinsics. The
network weights are initialized from fixed seeds. Logs and exponentials
use double-precision library calls before conversion to float, which
reduces sensitivity to platform-specific math libraries. The two compilers
still need matching floating-point options. Avoid `-ffast-math`.

A fresh Apple Clang encode reproduced the entire 556,337-byte stream.
Both the native executable and the source extracted from the 7z passed
all 14 comparisons and the combined SHA-256 check on macOS.

The `make test-linux` run used the `gcc:12.4` Linux amd64 image under
translation on the M4 Max. GCC targeted Westmere with FP contraction
disabled. The decoder ran in one thread for 1,257.69 seconds. The cgroup
peaked at 2,989,273,088 bytes against a hard limit of 3,670,016,000 bytes
with zero swap allowance. All 14 outputs matched the originals, and the
combined SHA-256 matched the published value. An actual Core i7 M620 was
unavailable for timing.

The tested `source.7z` has SHA-256
`7f064654e7879b77049b5e36c5f1e4719e5ec10f13fa8183686a1519e4644c2c`.

## Previous Apple Silicon entry at `6eb4ec5`

The 7z entry contains 556,570 bytes of coded data, 8,270 bytes of compressed
decoder source and 126 bytes of 7z headers. The complete package measures
564,966 bytes. Compared with `9b97db7`, the stream shrank by 5,368 bytes and
the compressed decoder grew by 164. The net saving is 5,204 bytes.

Using the earlier decoder packaging with the new three-network model
produced 565,251 bytes. Combining the interval operations with the bit
reader, using shorter type names and removing unused binary contexts
cut the package by 285 bytes. The input stream stayed byte-identical.

### Per-file stream sizes

The counts come from the arithmetic coder at each file boundary. The first
row includes the four termination bytes in each run. The models share
state across files, so each row includes the effects of all previous files.

| File | `63c25e6` | `9b97db7` | Three networks | Saved since `9b97db7` |
| --- | ---: | ---: | ---: | ---: |
| book1 | 190,910 | 185,359 | 183,777 | 1,582 |
| book2 | 116,687 | 112,701 | 111,820 | 881 |
| paper1 | 10,290 | 9,913 | 9,839 | 74 |
| paper2 | 16,529 | 15,896 | 15,780 | 116 |
| news | 83,304 | 79,932 | 79,274 | 658 |
| bib | 18,284 | 17,313 | 17,196 | 117 |
| trans | 10,072 | 9,574 | 9,452 | 122 |
| progc | 8,264 | 7,880 | 7,815 | 65 |
| progp | 6,927 | 6,631 | 6,568 | 63 |
| progl | 9,832 | 9,346 | 9,285 | 61 |
| obj1 | 7,674 | 7,587 | 7,373 | 214 |
| obj2 | 47,025 | 42,128 | 41,382 | 746 |
| geo | 38,634 | 38,489 | 38,449 | 40 |
| pic | 21,030 | 19,189 | 18,560 | 629 |
| Total | 585,462 | 561,938 | 556,570 | 5,368 |

### Choosing the network ensemble

To compare groups cheaply, I recorded predictions for each network at the
eight bit prefixes actually visited per byte. Replaying those probabilities
through the adaptive mixers and arithmetic coder gave a stream size for
each group. The encoder and decoder compute predictions directly.
No prediction cache is part of the package.

| Configuration | Coded bytes |
| --- | ---: |
| Previous single network, 8 inputs, window 24 | 561,938 |
| Single network, 14 inputs, window 16 and adjusted rates | 561,251 |
| Same, plus adaptive mixer scaling and deeper image contexts | 560,224 |
| Selected trio with all changes | 556,570 |
| Four networks with the same window and input count | 556,202 |
| Six networks averaging probabilities | 556,165 |
| Same six averaging log odds | 556,064 |
| Eight networks with mixed settings | 555,880 |

The eight-network trial saved another 690 stream bytes over the trio.
Each additional 224-unit network needs about 1.75 GiB just for the
embedding weights and their optimizer state. Three networks fit the
archive budget with a much smaller memory footprint.

### What helped and what hurt in the Apple Silicon trials

- Scaling the mixer updates by feature energy and recent errors saved
  440 bytes against the previous single-network baseline. The most
  expensive variant in the same sweep added 2,018 bytes.
- Four ASCII bit permutations added between 581 and 1,398 bytes. The
  codec keeps the previous byte mapping.
- In isolated `pic` tests, accumulating vertical strips across twelve
  rows reduced the cost from 19,119 to 18,460 bytes. Looking up those
  rows separately cost 18,626. The full-stream numbers above also
  reflect state inherited from earlier files.
- Averaging log odds saved 101 bytes over averaging probabilities when
  tested on the same six networks.

### Reproducing the book1 letter widths

`fit_widths.cpp` fits a small line-break predictor to spaces and newlines
before lowercase continuations in `book1`. The fit averages the second
half of twelve passes over the book. Each letter's width adjustment is quantized in
steps of 0.05 and encoded relative to the character `K`. The resulting
26 characters are included in the measured decoder size.

```sh
mkdir -p build
c++ -std=c++17 -O3 -ffp-contract=off fit_widths.cpp -o build/fit_widths
build/fit_widths < corpus/book1
# MNIPLCMPDHOCYPNOLGGEOJTKLJ
```

## Earlier single-network trials

These trials held the corpus order, bit models, mixer settings and
seismic predictor fixed. The window is the number of bytes between weight
updates. The rate applies to the recurrent and output matrices. Times are
approximate wall seconds for encoding on the development Mac with other
trials running in parallel.

| Units | Window | Rate | Stream | Source 7z | Seconds |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 192 | 32 | 0.0020 | 562,874 | 571,104 | 265 |
| 192 | 24 | 0.0016 | 563,145 | 571,376 | 253 |
| 224 | 24 | 0.0016 | **561,938** | **570,170** | 290 |
| 224 | 32 | 0.0016 | 562,888 | 571,120 | 289 |
| 256 | 24 | 0.0014 | 562,134 | 570,364 | 329 |

At 224 units the shorter window saved 950 bytes. The 256-unit trial
changed both width and learning rate. Its result does not isolate width.

## Earlier trials

These measurements used earlier configurations. Their effects overlap and
should not be added to predict the final size.

- On the first 500,000 bytes of `book1`, five replay schedules increased
  the cost from 127,104 bytes to between 127,543 and 127,845 bytes.
- Resetting the LSTM at `obj1` saved 394 bytes in the 128-unit run.
  Resetting it at `news` and `trans` as well added 849 bytes in a
  192-unit run.
- Normalizing newlines and coding their positions separately brought the
  first four files from 329,176 to 327,504 bytes with 192 units. The
  complete stream fell from 571,419 to 569,842 bytes.
- Folding two frequent `obj2` instructions saved 480 bytes in an isolated
  test and 276 bytes in the 88-context, 32-mixer run. The third instruction
  tested would have given back 390 of the 480 bytes in isolation.
- Adding the last three bits to each count state took the 192-unit stream
  from 563,817 to 563,404 bytes. Slower first-layer and calibration updates
  with a faster second-layer update then brought it to 562,952 bytes.
- The revised `geo` error scale saved another 78 bytes. A more complex
  variance estimate saved about one extra byte on the samples.
