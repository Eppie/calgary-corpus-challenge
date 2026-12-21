# Tuning the Calgary entry

All sizes below are bytes. A stream includes arithmetic coder termination.
A package includes everything needed for extraction on the tested platform,
including either the executable or the C++ decoder. The target applies to
the package.

## Where the bytes went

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

## Choosing the network ensemble

To compare groups cheaply, I recorded predictions for each network at the
eight bit prefixes actually visited per byte. Replaying those probabilities
through the adaptive mixers and arithmetic coder gave a stream size for
each group. The final encoder and decoder compute predictions directly.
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

### What helped and what hurt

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
