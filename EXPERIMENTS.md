# Tuning the Calgary entry

All sizes below are bytes. A stream includes arithmetic coder termination.
A package includes everything needed for extraction on the tested platform,
including either the executable or the C++ decoder. The target applies to
the package.

## Where the bytes went

The 7z entry contains 561,938 bytes of coded data, 8,106 bytes of compressed
decoder source and 126 bytes of 7z headers. Holding the last two costs fixed
leaves a budget of 556,767 bytes for the stream. The ARM64 executable
archive takes 580,650 bytes.

### Per-file stream sizes

The counts come from the arithmetic coder at each file boundary. The first
row includes the four termination bytes in both runs. The models share
state across files, so each row includes the effects of all previous files.

| File | `63c25e6` | 224 units | Saved |
| --- | ---: | ---: | ---: |
| book1 | 190,910 | 185,359 | 5,551 |
| book2 | 116,687 | 112,701 | 3,986 |
| paper1 | 10,290 | 9,913 | 377 |
| paper2 | 16,529 | 15,896 | 633 |
| news | 83,304 | 79,932 | 3,372 |
| bib | 18,284 | 17,313 | 971 |
| trans | 10,072 | 9,574 | 498 |
| progc | 8,264 | 7,880 | 384 |
| progp | 6,927 | 6,631 | 296 |
| progl | 9,832 | 9,346 | 486 |
| obj1 | 7,674 | 7,587 | 87 |
| obj2 | 47,025 | 42,128 | 4,897 |
| geo | 38,634 | 38,489 | 145 |
| pic | 21,030 | 19,189 | 1,841 |
| Total | 585,462 | 561,938 | 23,524 |

## LSTM trials

The final trials held the corpus order, bit models, mixer settings and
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
