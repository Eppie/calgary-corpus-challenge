# Tuning the Calgary entry

All sizes below are bytes. A stream includes arithmetic coder termination.
A package includes everything needed for extraction on the tested platform,
including either the executable or the C++ decoder. The target applies to
the package.

## Article lengths and object alignment

The `news` transform reconstructs 241 article lengths from boundaries.
Only 27 articles have line counts that differ from the number of body
newlines. The transformed file has 373,828 bytes, down 3,281. At the
start of `obj1` the global position is now odd. The object model
pairs the wrong bytes unless it compensates for that shift.

| Complete run | Stream | PPMd source | Headers | Archive |
| --- | ---: | ---: | ---: | ---: |
| Baseline at `9c4bfc3` | 550,618 | 9,406 | 126 | 560,150 |
| Rebuild article counts | 551,107 | 9,647 | 126 | 560,880 |
| Keep a final article delimiter | 550,062 | 9,648 | 126 | 559,836 |
| Adjust binary positions by one | 550,058 | 9,651 | 126 | 559,835 |

Adding one to the position before extracting the low one or two bits
restores both phases because 3,281 is congruent to one modulo four.
This saved 1,049 stream bytes against the initial article transform
with four additional bytes of compressed source. Both alignment
variants passed full extraction in Linux. The smaller version took
1,358.43 seconds with 2,864,128 KiB peak resident memory.

Adjusting mixer error decay to 0.9998 and the normalization constant
to 800 saved 275 bytes on `book1` in a separate experiment starting
at `9c4bfc3`. Applying the same settings throughout the corpus grew
the archive by 742 bytes to 560,892. The best adaptive neural cache
trial saved 92 bytes on `book1` before accounting for source size.

## Branches, split words and seismic samples at `9c4bfc3`

| Complete run | Coded data | PPMd source | Headers | Total |
| --- | ---: | ---: | ---: | ---: |
| Scanned page at `b2d6845` | 553,875 | 8,589 | 126 | 562,590 |
| New `obj2` transform | 551,658 | 9,018 | 126 | 560,802 |
| Also join split words and mix five seismic predictors | 550,618 | 9,406 | 126 | 560,150 |

The first change saved 1,788 bytes on the complete entry. The other
two changes together saved 652 more. Their individual tests below
start from different model states. The two full runs measure how changes
to earlier files affect the rest of the corpus.

### Recovering instruction operands in `obj2`

These tests trained on `obj1` and then measured `obj2` alone, starting
each trial with fresh models. The method recognizes big-endian 16-bit
words from offset 36,000 onward. At that boundary the object code becomes
regular enough to infer many addresses. The encoder checks its recovered
values against the original bytes.

The program contains 470 nested or disjoint pairs of branches. The
forward displacement plus the signed backward displacement is eight
bytes for the 433 loops starting with 0x6d00 and ten for the 37 loops
starting with 0x6e00. A stack of opening addresses restores both
displacements when the closing branch arrives. The deepest loop nests
seven levels.

| Cumulative transform | Isolated `obj2` | Saved |
| --- | ---: | ---: |
| Model at `b2d6845` | 41,473 | 0 |
| Paired loop markers | 40,470 | 1,003 |
| Mark jumps past the next unconditional jump | 40,337 | 1,136 |
| Reuse the previous destination for the same branch opcode | 40,223 | 1,250 |
| Recognize function exits | 40,109 | 1,364 |
| Recognize the next 0x526e instruction | 40,061 | 1,412 |
| Also recognize jumps past a 0x4ead call | 40,057 | 1,416 |
| Rebuild PC-relative references to strings and numbers | 39,281 | 2,192 |

The last step recovered 641 displacements for 0x487a. The first literal
follows a return or jump. Later references advance through the pool
according to the string length plus padding or a ten-byte numeric format.
The resulting input to the arithmetic coder was 219,620 bytes. All
246,814 original bytes survived a separate inverse test. Ten attempts to
recode stack frame accesses added between 123 and 4,183 coded bytes.

In a separate run using earlier files to initialize the model, the
branch rules alone reduced `obj2` from 41,296 to 39,860 and saved one
byte on `geo`. The last branch rule saved 24 bytes through `geo` at a
cost of about ten bytes of source. That difference was just four bytes
in the isolated test.

### Printed line endings in `book1`

The text has 691 occurrences of a plus sign immediately followed by a
newline. Removing both characters before prediction lets the model see
the two parts of each split word together. After restoring ordinary line
breaks, the decoder reads the position of the next split or zero to stop.
Two adaptive binary trees distinguish lines with more than 63 characters
remaining from shorter ones. This method took 182,912 bytes including
split positions, down 355 from 183,267. Its extra decoder cost about 199
bytes with a placeholder input length.

Removing page numbers, shortening chapter headings and joining the
words together brought the trial to 181,943 bytes before restoring
the markers. The positions cost an estimated 619 bytes. That trial
would also need code to regenerate the page and chapter sequences.

| Other `book1` trial | Change in bytes |
| --- | ---: |
| Embedding rates .22 and .09 | +41 |
| Embedding rates .25 and .11 | +139 |
| Embedding rates .17 and .095 | +22 |
| 128 common words expanded before line recovery | +24 |
| 128 letter-pair substitutions expanded before line recovery | +1,848 |

The dictionary comparisons include 585 bytes of raw words or 256 bytes
of pair definitions. Replacing words before normalizing line endings
cost another 5,280 bytes over the original model even without the
dictionary. For the rate trials, .17 and .07 were the baseline. The
.22 and .09 combination improved a single LSTM by 538 bytes but lost
with the full mixer.

### Seismic predictor mixture

The five recursive least-squares filters look back 3, 8, 24, 28 and
32 samples. Four use logistic residual distributions. The shortest uses
a heavier tail. The decoder calculates each filter's probability for
the recovered grid cell and moves its weight 35% toward the posterior,
then redistributes 0.8% of the mass uniformly.

| Filters | Sample bytes | Extra compressed source, estimated | Estimated saving |
| ---: | ---: | ---: | ---: |
| 1 | 38,048 | 0 | 0 |
| 2 | 37,706 | 161 | 181 |
| 3 | 37,529 | 171 | 348 |
| 4 | 37,464 | 181 | 403 |
| 5 | 37,410 | 190 | 448 |

These tests exclude record headers and include four termination bytes.
Each predictor configuration reproduced all 24,350 samples and matched
each conditional bit probability in both directions. Source estimates
use a one-byte placeholder. Reversing the sample order added about 189
bytes of log loss and visiting even samples before odd ones added about
3,887 in the best single-filter comparison for each order.

### Further trials outside the candidate

Four stacked two-layer LSTMs with 192 units per layer took 1,444
seconds and saved 149 bytes on `book1`. With 224 units per layer they
took 1,764 seconds and saved 392. These results include the full mixer
and line breaks, and exclude the extra decoder code.

In an isolated test on `news`, all 241 article byte counts were
recoverable from boundaries. Only 27 line counts needed corrections.
The transformed stream fell from 85,682 to 85,077 bytes. A C++ test
restored the exact file and added about 236 bytes of compressed source.
Grouping headers and bodies separately saved only 434 stream bytes.

The first full run with the transformed `news` produced 551,107 coded
bytes and a 560,880-byte archive. That is 489 extra stream bytes and
241 extra bytes of compressed source compared with `9c4bfc3`. The
transformation removes 3,281 bytes before entropy coding. Because the
object predictors use the low bits of the global byte position, this
also changes how they group the later object files into 16-bit words.

The neural cache retrieved up to 128 previous positions with the same
word prefix and weighted their continuations by the similarity of 128
LSTM activations. At a 7.8125% mixture weight, it saved an estimated
837 bytes in the single-network test. The full four-network mixer
with line recovery instead went from 182,912 to 183,086 bytes on
`book1`. Giving each match equal weight cost 1,269 bytes. At about
1.95% neural cache weight, the estimated saving was 43 bytes before
the extra decoder code. Of nine changes to the way the mixer used the
four network outputs, supplying the smallest and largest log odds
alongside the mean gave the best result at 182,898 bytes.

## Scanned page in `pic` at `b2d6845`

The 513,216 bytes represent a 1,728 × 2,376 monochrome fax. Each row
has 216 bytes, most significant bit first. The left column contains
several diagrams and the right column contains the densest paragraph.
The first 13 files still emit exactly 537,796 bytes before the image.
For consistency with the per-file table below, the four final arithmetic
coder bytes are counted in the first file.

### Font experiment

I extracted four-connected ink components and kept shapes 4–25 pixels
wide, 10–26 pixels high with more than 20 ink pixels. In the right
paragraph (x > 823 and top row 643–1044), 475 such components gave 474
distinct bitmaps. Across the page, 1,181 components gave 1,179 distinct
bitmaps. Allowing shifts of up to two pixels on each axis, the median
distance to the nearest other shape in the paragraph was ten pixels.

I tested a separate glyph dictionary on a broader set of components
(up to 26 × 28 pixels and at least 16 ink pixels). Greedy selection
minimized the number of differing pixels with a cutoff of 30. I supplied
a raster made from those glyphs as a predictor to the image coder, which
still had to restore every pixel of the original scan. The comparison
uses the 555,221-byte stream from the 1,400-candidate trial below.

| Glyphs | Placements | Stream saving | Estimated dictionary, IDs and positions | Estimated net cost |
| ---: | ---: | ---: | ---: | ---: |
| 32 | 962 | 1,723 | 2,507 | 784 |
| 64 | 1,108 | 2,458 | 3,264 | 806 |
| 128 | 1,205 | 3,334 | 4,430 | 1,096 |

The estimates use adaptive counts for the dictionary pixels, symbol IDs
and coordinate differences. They exclude the cost of decoding the font.
Even aligning placements by the bottom of a glyph saved only 98 bytes
of side information in the 32-glyph case.

### Reusing decoded pixels

The patch matcher searches a chain of earlier pixels with the same local
edge pattern. It compares 19 pixels on each of 14 preceding rows and ten
pixels to the left. The central area has extra weight. Each candidate
votes for its observed bit with weight exp(−distance / 7). The mixer
also sees the difference in distances to the closest zero and one.
No list of matches travels in the stream.

| Trial | Stream bytes |
| --- | ---: |
| Previous entry at `11480e2` | 556,337 |
| Top down, 1,400 candidates | 555,563 |
| Separate strip counts at x = 820 | 555,406 |
| Separate counts, mixers and patch index | 555,455 |
| Bottom up, shared counts | 555,339 |
| Bottom up, separate strip counts | 555,221 |
| Same, 4,000 candidates | 555,128 |
| Same, 9,000 candidates | 555,084 |

The 9,000-candidate version uses a quarter as many candidates in flat
regions. It skips blank margins, precomputes the exponential weights,
and replaces a longer set of hand-written contexts with six strip
widths at twelve depths. It codes `pic` in 17,284 bytes. The compressed
source grew by 71 bytes, so the complete 7z fell from 564,553 to
563,371. A search with 18,000 candidates and an early cutoff would save
another three bytes in the package at a cost of 13 extra seconds on
the development Mac.

### Learning from earlier parts of the page

Four fully connected networks each have two hidden layers with 192
clipped rectified units per layer. The inputs are 188 neighboring bits,
a bias and 16 counts of black pixels. Two networks represent white as
zero and two represent it as −1. For each selected pixel the mixer uses
the average network logit and its probability. After that bit is known,
each network trains on it and then on four examples picked from the
decoded prefix, with replacement. Both ends generate the same sequence
of examples. The archive contains no trained weights or replay data.

The following tests all start from the same state after `geo`. The
complete archive size includes the compressed decoder and 7z headers.
The 128-unit four-network trial uses zero for white in all networks.
The wider trials use both encodings.

| Networks × hidden width | `pic` bytes | Stream | Complete 7z |
| --- | ---: | ---: | ---: |
| Patch matcher alone | 17,284 | 555,084 | 563,371 |
| 4 × 128 | 16,226 | 554,026 | 562,727 |
| 5 × 128 | 16,125 | 553,925 | 562,641 |
| 4 × 160 | 16,131 | 553,931 | 562,646 |
| 4 × 192 | 16,075 | 553,875 | 562,590 |

To accelerate comparisons I cached the state at the start of `pic`
and recorded candidate predictors' scores separately. An isolated
neural log loss counts only pixels evaluated by that model. A mixed
stream measurement includes the cost of coding the entire page. Some
experiments used a more expensive estimate of each line's baseline
from page coordinates. In one comparison this saved 47 bytes in the
stream but added about 210 bytes of source. The smaller entry uses
progressively shorter masks of the local edge pattern instead.

In a repeat of the font test with the stronger predictors, 128 glyphs
saved 2,694 bytes in the stream. Grouping glyphs by their bottom edge
and modeling small coordinate changes separately brought the estimated
side cost down to 4,175 bytes. This still lost 1,481 bytes before adding
the font decoder.

An additional test mixed cached predictions from a variety of different
image networks, with a page-specific baseline feature. Four networks
gave 15,946 bytes for the page, seven gave 15,843, fourteen gave 15,770,
and twenty-two gave 15,784. These are stream comparisons only. They
omit code for the different input windows, model sizes, training
schedules and auxiliary predictions. The 14,794-byte figure from the
forum post remains 1,281 bytes below the page in the complete entry.

### Size accounting and verification

The new entry contains 553,875 bytes of data, 8,589 bytes of decoder
source compressed with PPMd, and 126 bytes of headers. Varying the
first letter of the two-character identifiers fastest saved 27 bytes
on the final build. Compared with `11480e2`, the page saved 2,462 bytes
and the decoder grew by 499. The overall saving was 1,963 bytes.

The new `Model` occupies 443,001,072 bytes on the Mac. Adding the other
allocations in the previous memory table, adjusted for the new stream,
gives 3,020,702,837 bytes before stack and runtime overhead. The patch
index and replay buffer are fixed-size arrays. Each has room for all
4,105,728 pixels plus the zero padding used by the patch search.

The SHA-256 of the complete archive is
`5cd968f4f375f4262072e2941536f594f6ff3fa739fe142a17dd90bff7f7754b`.

## Portable four-network entry at `11480e2`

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
