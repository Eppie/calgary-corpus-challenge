# Tuning the Calgary entry

All sizes below are bytes. A stream includes arithmetic coder termination.
A package includes everything needed for extraction on the tested platform,
including either the executable or the C++ decoder. The target applies to
the package.

## Retrieval, retuned constants and a ZPAQ package after `9241bbf`

Each row is a complete encode of the 14 originals followed by a restore
that matched every file. The package is a streaming ZPAQ archive: the
decoder under its own model, then the data in a stored block that costs
59 bytes.

| Data | Decoder | Complete ZPAQ | Added |
| ---: | ---: | ---: | --- |
| 524,963 | 10,476 | 535,498 | The data of `9241bbf` with the decoder shortened by hand and packed under a custom model |
| 521,030 | 9,995 | 531,084 | Retrieval over past network states, wider line-break model, spread of forget-gate biases, disagreement input |
| 520,623 | | | `obj1` walked as VAX instructions |
| 519,321 | | | Retuned constants, two consensus inputs |
| 519,136 | 9,999 | 529,194 | Growing training window, ten per-class constant branches removed |
| 519,064 | 9,981 | **529,104** | 21 more constant branches removed |

Rows without a decoder size were restored with the decoder that
`source_archive.py` generates and were not packed. The restore of the
last row took 70 minutes on four cores of a Ryzen 9 7950X with two other
restores running, built with GCC 11.4 and `-march=haswell`, and peaked
at 3,637 MiB resident.

### What each addition does

- **Retrieval.** After each text byte the four LSTM states are summed
  into 128 values and kept as signed bytes. The newest 32,000 or so
  earlier positions that share the previous byte are searched exactly
  for the closest states, with a penalty for age. The bytes that
  followed them, weighted by score, form one distribution, which is one
  more mixer input. It costs about 113 MiB and 6% of the run time. In a
  replay of the ten text files it saved 2,342 bytes, 899 of them on
  `book2` and 599 on `book1`.
- **Line breaks.** The side model that places line breaks in the books
  and papers gained two weight rows, one chosen by the character classes
  either side of the space and one by the lengths of the last two lines.
  Split words in `book1` are coded with a split bit before the offset.
  The side streams fell from 5,217 to 4,933 bytes.
- **Forget-gate biases.** Unit `j` of 512 starts with its gate offset by
  `3j/511 - 0.5`, so the units cover a range of memory lengths from the
  first byte. This saved 1,205 bytes on the 13 files that use the networks.
  A wider spread was no better.
- **Disagreement and consensus inputs.** One input is the cubed
  difference between the log odds of the networks and of the word
  model, which saved 51 bytes on text in a replay. Two more carry the
  weakest log odds among predictions that agree in sign and zero
  otherwise: networks, word model and suffix model for one, networks,
  word model and retrieval for the other. They saved another 92.
- **`obj1` instruction walk.** Operand specifiers are parsed from the
  VAX opcode table so the contexts know which operand of which
  instruction a byte belongs to. This saved 407 bytes.
- **Constants.** A coordinate search over learning rates, count limits
  and mixer scales, measured by replaying recorded network outputs
  through the rest of the model, saved about 1,200 bytes. Per-class
  branches worth less than their source cost were then removed.
- **Growing window.** The networks start with a 12-byte training window
  every 4 bytes and reach 48 every 16 after the first 30,000 bytes of a
  run. This saved 106 bytes on `book1` and cost 8 on `book2`.

### Packing the decoder

The decoder in the archive is `packing/decoder.cpp.in`, a version of the
generated decoder shortened by hand: 32,233 bytes against 43,647. Its
ZPAQ model, `packing/decoder.cfg`, is written into the block header, so
the stock `zpaq` program extracts it. A preprocessing step maps letters,
digits and punctuation to separate byte ranges and writes every closing
bracket as one symbol, which the postprocessor resolves from a stack. PPMd order 7
packs the generated decoder for the 524,963-byte data to 12,063 bytes;
the same decoder shortened and modelled this way takes 10,476.

The compact decoder does not compile to the same executable as the
generated one, so each package was verified by a full restore with the
compact decoder itself.

### Build flags

`-march=haswell` and `-march=westmere` produce the same output. The
packed decoder restored the corpus in 70 minutes with the first and 77
with the second; on the version before the constants were retuned the
difference was about 20%. Run side by side on four cores each, the
decoder at `9241bbf` built with `-march=westmere` took 65 minutes and
13,480 s of user time against 70 minutes and 15,424 s for this one
built with `-march=haswell`. `-march=native` on a
Ryzen 9 7950X with GCC 11.4 was 20% slower than `-march=haswell`.
Prefetching the history table gave no gain. Requesting huge pages from
inside the program was about 5% slower. The four networks take 76% of
the wall time on text, the context models and mixer 15%, retrieval 6%
and the word network 2%.

### Trials that did not help

Replays on a prefix of `book1` disagreed with the full file several
times. The results below are from full files unless noted.

- Replacing the LSTMs with light gated recurrent units cost 990 bytes on
  `book1` with all four replaced and 199 with one.
- Restricting the recurrent matrices to diagonal blocks cost 323 bytes
  on `book1` with two blocks, 648 with four and 866 with eight.
- Decaying the learning rate over the file, with or without a warm-up,
  lost on full `book1` after winning on the first 120,000 bytes.
- Lower learning rates for the recurrent matrices cost 14 to 22 bytes.
- Normalising the gate inputs lost at all ten settings tried.
- A recurrent corrector on the final bit, a second match model, a
  number predictor, aligned-line contexts, match recovery after a
  mismatch, word-kind mixer keys for `obj2` and longer lags for `geo`
  each changed the total by under 30 bytes or lost.
- A second pass of the constant search on `book1` found 21 bytes.

## Verified packages from `1de0577` to `9241bbf`

Each row is a complete package: one stored data stream, the C++ decoder
compressed with PPMd, and 126 bytes of 7z headers. The sections below
take the commits in reverse order.

| Commit | Data | Decoder | Complete 7z | Restore | Peak MiB | Added at this commit |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| `1de0577` | 539,675 | 9,184 | 548,985 | 23m 32s | 2,969 | Starting point |
| `235c872` | 536,381 | 9,850 | 546,357 | | 3,161 | Text run maps, contexts and mixer sets, residual LSTM loss |
| `628a36f` | 534,098 | 10,513 | 544,737 | | 3,164 | Exact 68000 parser for `obj2`, absolute VAX call targets in `obj1` |
| `c083a59` | 531,579 | 10,876 | 542,581 | 1h 31m | 3,388 | Overlapping training windows, more final-layer sets for text, twelve `pic` networks |
| `1c86e72` | 531,028 | 11,005 | 542,159 | 2h 08m | 3,390 | Finer run-map confidence, four more `obj2` contexts |
| `81f0e05` | 525,895 | 12,625 | 538,646 | 1h 01m | 3,531 | Word-level network and four indirect contexts for text, structured `obj2` branches, 14 structure contexts, bitmap model |
| `7170323` | 524,963 | 12,127 | 537,216 | 51m | 3,531 | Removals, word scores after separators, object-file LSTM rate, pixel-state rate |
| `9241bbf` | 524,963 | 12,063 | **537,152** | | | Longer decoder name search |

Every package comes from a full encode of the 14 originals on x86-64
Linux. `make test-bounded` then restored all 14 files from the packed
decoder and matched each one. The restores from `235c872` on shared
the machine with other jobs. The address space cap for the test is
3,500 MiB up to `1c86e72` and 3,789 MiB from `81f0e05`. The decoder at
`9241bbf` compiles to the same executable as the one at `7170323` apart
from the linker's build ID. The decoder source grew from 22,754 to
30,795 bytes. The packages use PPMd order 8 up to `1c86e72`, order 6
at `81f0e05` and order 7 after that.

The model cost per file at `81f0e05` sums to 525,891 bytes. The final
four arithmetic-coder bytes are charged to `pic`.

| File | `1de0577` | `81f0e05` |
| --- | ---: | ---: |
| `book1` | 179,835 | 177,917 |
| `book2` | 109,478 | 107,527 |
| `paper1` | 9,611 | 9,425 |
| `paper2` | 15,408 | 15,151 |
| `news` | 77,406 | 75,355 |
| `bib` | 16,997 | 16,882 |
| `trans` | 9,305 | 9,137 |
| `progc` | 7,657 | 7,433 |
| `progp` | 6,413 | 6,065 |
| `progl` | 9,105 | 8,767 |
| `obj1` | 7,182 | 6,219 |
| `obj2` | 37,687 | 33,598 |
| `geo` | 37,609 | 37,506 |
| `pic` | 15,982 | 14,913 |
| **Data** | **539,675** | **525,895** |

### How the trials were measured

Most trials below replay a recorded run. The four LSTMs' per-bit
predictions are written out once, and a single-threaded build runs
the contexts, mixers and calibration against that record. With no
change the replay reproduces the encoder's per-file sizes exactly.
For the first text stack it predicted −3,122 bytes and the full
encode gave −3,130. Once the networks train partly on the coded
probability, a better mixture changes what they learn. The word
network measured −3,236 by replay and −2,873 in a full encode.

A cheaper screen codes only the first 100,000 bytes of `book1`, `book2`
and `news`, 30,000 of `bib` and `trans` and 40,000 of `progc` and
`progl`, 100,718.9 bytes at `1de0577`. Changes that act on every file
move the full text about 4.4 times as far. A screen on `book1` alone
misleads. Run maps saved 27 bytes on its first 300,000 bytes and 1,027
on the ten files.

Encodes on Apple Silicon and on x86-64 Linux gave the same data size
byte for byte. A text stream encoded on Apple Silicon decoded to identical
files on Linux.

## Removals and decoder names at `7170323` and `9241bbf`

Each part of the model at `81f0e05` was switched off in turn and the
stream replayed. Parts whose removal cost fewer data bytes than their
source were taken out. Together the removals saved 730 data bytes and
476 bytes of compressed decoder before name tuning.

- The residual loss for the LSTMs, described under `c083a59`. It saved
  476 bytes on its own at `1de0577` and 164 on the first text stack.
  Beside the word network it cost 246.
- One final-layer weight set now shares a single row, and two
  first-layer mixer sets are never selected.
- Contexts that duplicated others for text, structured files, `obj2`
  and line breaks.
- Validity checks that only the encoder needs. The decoder no longer
  rejects a damaged archive at those points.

The word network now recomputes its scores after every byte that is
not a letter, so the next word's prediction sees the LSTM states after
`. `, `, ` or a line break. Training still uses one target per word.
That saved 178 bytes by replay on the ten text files. A full encode
gave 528,060 bytes against 528,155 with scores computed at word ends
only, both with the object-file models of `1c86e72`.

After the reset at `obj1` the LSTM matrices train at the full rate, not
0.7 of it. The bitmap pixel states in `obj2` adapt at a fixed step of
1/2.5. With an age limit of 8, 5, 3, 2 or 1 the replay gave 0, −17,
−32, −41 and −53 bytes. A second, slower state per context saved 11
more. The two changes took `obj1`, `obj2` and `geo` from 77,322.7 to
77,250.9 bytes after the text files of `81f0e05`.

### Decoder names and token edits

A search tool builds the name table. It parses the generated decoder
with libclang, lets two declarations share a name unless one is
visible where the other is used, and prices each trial with PPMd in
memory. After every round GCC compiles the best decoder, and the
stripped executable must match the reference byte for byte. Renames
that change it are found by bisection and banned. Six minutes of this
search on the `1de0577` decoder beat the earlier staged search by 232
bytes.

| Decoder | Untuned | Names tuned | Names and token edits |
| --- | ---: | ---: | ---: |
| `1de0577` | | 8,952 | |
| `235c872` | 12,343 | 9,850 | 9,737 |
| `628a36f` | 13,000 | 10,513 | 10,434 |
| `81f0e05` | 15,548 | 12,625 | |

Token edits drop `const`, `static`, `inline`, redundant `else`, cast
type names, grouping parentheses and braces, and shorten float
literals. Each is kept only if the executable is unchanged. On the
`235c872` decoder they removed 345 tokens, 539 source bytes. The
packages use them from `7170323`.

GCC's output depends on one identifier. In the `81f0e05` decoder a
constant-propagated clone of the model's main routine comes out 290
bytes larger for most spellings of the global model object. No single
letter reproduces the reference executable. Of 144 spellings tried, 16
do, and the table is restricted to those.

Packed alone, the `d.cpp` of `9241bbf` takes 12,177 bytes in 7z with
PPMd order 7, headers included. ZPAQ's best preset gave 12,468, bzip2 13,369, xz
13,480 and LZMA 13,567.

### Where the text bytes are

Replay of the ten text files at `7170323` gives 432,832.6 bytes.

| Symbol class | Bytes | Bits per symbol |
| --- | ---: | ---: |
| Letters inside words | 180,994 | 1.16 |
| First letter of a word | 160,224 | 3.42 |
| Punctuation after a word | 26,094 | |
| Spaces | 22,069 | |
| Other symbols | 21,716 | |
| Digits | 12,721 | |
| Line breaks | 9,013 | |

Line breaks split into 3,797 bytes for newlines left in the text and
5,216.5 for the break streams of the books and papers. In `book1` the
598 bytes of six-bit offsets are paid at each of 16,622 breaks, of
which 691 are split words.

### Line-break model trials

The break streams do not depend on the main model, so the break model
alone measures them exactly. None of this is in the package.

Two more weight rows, one chosen by the character classes either side
of the space and one by the lengths of the last two lines, save 197
bytes. A split bit keyed by remaining width and word length, coded
before the offset tree, takes the `book1` offsets from 598 to 510.
Together they give 4,932.8 bytes against 5,216.5 for 107 more bytes of
compressed decoder before name tuning. Sixteen other break contexts
saved at most ten bytes each.

Leaving paragraph-end newlines in the `book1` text cost 233 bytes in a
full run with a 48-character threshold and 650 with 52. A flag byte
before capitalised words saved 99 bytes on `book1`. Before every
word-initial capital it cost 112.

## Word-level network and structured `obj2` at `81f0e05`

### Word network

The vocabulary holds every word of letters seen so far, case-sensitive
and up to 23 letters. At a word end a 48-unit tanh layer reads the
2,048 hidden values of the four LSTMs with embeddings of the last
word, the word before it and a hash of the pair. A softmax scores each
known word, with a learned bias on the log of the time since its last
use. Training runs every eight words with Adam at 0.003, and at a
twentieth of that for the matrix on the LSTM states.

Inside a word, the candidates that agree with the letters so far give
a next-byte distribution. The byte trie spells unknown words, weighted
by the probability of an unknown word. The distribution enters the
mixers as one pair of inputs.

A full encode on `1c86e72` with the network and the four indirect
contexts gave 528,155 bytes against 531,028. The compressed decoder
grew from 13,564 to 14,784 bytes before name tuning. Peak resident
memory on Apple Silicon rose by 134 MiB. The rows below are replays of the
ten text files from a base of 436,530.

| Word network variant | Text bytes |
| --- | ---: |
| Last word and pair hash only, no LSTM state | 434,690 |
| State of one LSTM, matrix at the full rate | 434,449 |
| States of all four, full rate | 435,225 |
| All four, matrix at 0.1 / 0.03 of the rate | 433,874 / 433,856 |
| All four with three embeddings, matrix at 0.05 | 433,711 |
| Same without a per-separator bias table | 433,638 |
| Adam over all seen words, not only touched rows | 433,294 |
| 32 / 64 hidden units in that form | 433,457 / 433,246 |
| New word starts from its other-case twin | 433,340 |

On `book1` without LSTM state, removing the recency bias cost 193
bytes.

The four indirect contexts hash the last byte that followed a context
with the byte before that byte last changed. Beside the word network
they save 255 bytes for 76 bytes of source.

A second partial-match model over hashed word chains saved 358 bytes
on the `1c86e72` stack, or 387 with an escape scale of 0.7. Beside the
word network it saves 293 for 181 bytes of source and about 150 MiB.
Shorter chains saved 123 to 220. It is left out.

Signals from the word network were tried as ordinary model inputs. As
contexts, the top candidate with the position in the word saved 66.5
bytes and four such contexts together 102.2. A final-layer set keyed
by the network's top byte saved 14.6 and a calibration map 0.3.
Computing the signals takes about 250 source characters, so none is
used.

### Branch structure in `obj2`

A forward conditional branch with a word displacement loses the
displacement. A marker word at its target closes it. Other word
branches and loop instructions are coded relative to the innermost
open branch or frame setup. Pushed literals are coded in place. This
took `obj2` from 35,839.0 to 34,920.4 bytes.

| Change on top of the branch structure | `obj2` |
| --- | ---: |
| 14 contexts: procedure number, enclosing branch types and age, block hash, last call, rolling opcode hash, last operand of this opcode and kind | −763 |
| Bitmap bit model with eight pixel contexts for cursors, icons and the font | −432 |
| Three zero-mask and stride contexts before the code | −101 |
| Marker words kept out of the opcode history | −18 |
| Font row contexts removed | +2.6 |

A full run confirmed the total at 33,609.9. Giving three LSTMs stride
contexts in `obj1`, not one, saved 19.2 bytes there.

| Left out | `obj2` | Source bytes |
| --- | ---: | ---: |
| Operand candidates as direct mixer inputs | −73 | +324 |
| Record model for dialog item lists | −149 | +382 |
| Mixer sets through the text selectors, 16 keys one at a time | +200 to +365 | |
| Calibration keys with branch state | −10 to −22 | |
| Pixel-keyed mixer sets for bitmaps | −24 | |
| Deterministic-state input replacing the one-sided indicator | +60 | |
| Fresh model at the start of `obj2` | +318 | |
| More stride networks outside the code | +4 | |

The operand candidates saved 125 bytes before the 14 contexts existed.
A fresh model at `obj1` gave 6,453 against 6,239. Without the frame-size
token `obj2` costs 263 bytes more in a full run. Frame-size contexts
recover 54 to 67 of that. The remaining 200 or so match what the
transform's source costs, so the transform stays.

## Run-map confidence and `obj2` contexts at `1c86e72`

The run-map confidence state is also indexed by the time since the
context was last seen and by the length of the run the current byte
replaced, four buckets each. The final-layer step is halved for text,
the mixer step normaliser is 1.5 times larger, and the confidence age
cap is 200. Replay gave 437,539 bytes for the ten text files against
437,851.

Splitting the confidence by agreement with the LSTMs' top byte cost
216 bytes, and by agreement with the match byte 85. The time since the
context was seen saved 26 alone and the replaced run length 52.

A sweep of 14 constants on that stack moved the total by at most 163
bytes each. Halving the final-layer step gave the most.

Zeroing one context slot at a time showed twelve slots that do nothing
for `obj2`. Four contexts chosen greedily now use them: the last two
opcodes masked to operation bits (−54.0), the last immediate (−43.8),
the last operand of the due kind with the opcode (−37.4) and the
opcodes one, three and five back (−34.9). A fifth would have saved
22.5. The four cost 31 bytes of compressed decoder.

### The stage after the mixers

On this stack the LSTM mean alone codes the ten text files in about
466,800 bytes, the context models alone in about 448,500 and the
mixture in 437,539.5. For each of 31 keys built from signals available
after the mixers, we fitted an additive log-odds correction per cell
in hindsight on the screen's 3.5 million bits. Fitted on the first
half of each file and applied to the second, the keys ranged from −5
to +148 bytes, and 28 were worse than no correction. Fitted and tested
on the same bits, the best saved 457 bytes with 11,849 cells. The
coded probability is already calibrated against those signals.

| Final-stage design, on the screen | Bytes |
| --- | ---: |
| Second mixer trained on the first stage's error, step 0.0003 / 0.0001 | +221 / +26 |
| Same with steps from 0.001 to 0.01 | +1,000 to +50,000 |
| First layer also trained through that cascade | +13,448 |
| Independent final-layer outputs and a learned third layer | +67 to +445 |
| Mixer set keyed by LSTM confidence, spread or agreement, 21 keys | +6 to +16 |
| Calibration maps on the same keys | −9 to +2 |
| Mixers with 10% / 20% / 40% of contexts hidden | +32 / +81 / +259 |

Doubling the step of the word-hash final-layer set saved 39.6 bytes on
the full text. A per-weight Adagrad step beside the plain one gave −3
on the screen at its smallest rate and +31 to +1,265 at larger ones.
Per-weight RMS-normalised steps cost 240 to 1,430. A deterministic-state
input in place of the one-sided indicator cost 291 on the full text.

## Overlapping windows and twelve `pic` networks at `c083a59`

### LSTM training

Text networks train on the last 48 bytes after every 16, with matrix
rates at 0.7, so each byte is trained three times. Object files train
on the last 16 bytes after every 8. The residual loss replaces each
node's error `bit − q` with an equal blend of that and `bit − p`, where
`p` is the probability the coder used. In full encodes on `1de0577`,
text only, the residual loss gave 539,199 bytes and both changes
538,256, against 539,675.

On `book1` a blend weight of 0.25 saved 114 bytes, 0.5 saved 223 and
0.65 saved 198. At 1.0 the stream grew by 5,557. Applied to every file
the loss cost 51 on `obj2`, so it ran on text only. Overlap alone saved
188 bytes on `book1` and 320 with the residual loss. A screen on the
first 245,760 bytes had shown a 53-byte loss for a 32-byte window
updated every 16.

| Window / stride / matrix rate after `obj1` | `obj1` | `obj2` | `geo` |
| --- | ---: | ---: | ---: |
| 32 / 32 / 1 | 6,330 | 36,326 | 37,516 |
| 16 / 16 / 1 | 6,280 | 36,207 | 37,517 |
| 8 / 8 / 1 | 6,256 | 36,184 | 37,517 |
| 16 / 8 / 0.7 | 6,254 | 36,126 | 37,514 |
| 32 / 8 / 0.7 | 6,271 | 36,125 | 37,514 |

Four mixer constants for object files changed with it and saved 8.4,
87.9 and 1.8 bytes on the three files by replay.

One network with the real mixer codes `book1` in 180,894 bytes, four in
179,835 and eight in 179,653. The context models alone need 184,640.

| Network trial on `book1` | Change |
| --- | ---: |
| Predict with averaged output weights, one network | −10 |
| Partial-match top byte and confidence as an input, one network | −96 |
| Same on the text stack with overlap, four networks | +53 |
| Contexts built from the LSTMs' top byte | −5 |
| No recurrent matrix, one network | +1,941 |
| Embedding tables of 131,072 rows in all four, +1.54 GiB | −109 |
| Same in two of the four, +770 MiB | −50 |

On the first 245,760 bytes one network alone changed by −6 bytes at
320 units, +100 at 768 and +3,854 at 1,024. Two stacked 320-unit
layers cost 241. Feeding the partial-match distribution to a network
improved it by up to 1,700 bytes alone and by nothing after mixing.

Replaying stored windows on `obj1` one, two, four or eight times gave
7,336, 7,334, 7,331 and 7,326 bytes against 7,376 for a fresh model,
at 1.5 to 4 times the network time. Rate changes after the reset cost
75 to 270 bytes on `obj2`, except doubled embedding rates at −35 there
and +11 on `obj1`.

### Text final layer

The eight keys that select the extra first-layer sets also select
eight final-layer weight sets. The fixed LSTM share in every mixer
drops from 0.4 to 0.2 and the count-state age limit from 400 to 200.
Replay gave 437,851 against 438,093, with `book1`, `paper1` and
`paper2` 33 bytes worse between them.

### Image model

| Image model, `pic` coded alone | `pic` |
| --- | ---: |
| Six networks with one input window | 15,753 |
| Twelve image-specific mixer contexts | 15,608 to 15,619 |
| Six networks with different windows | 15,510 |
| Twelve networks with different windows | 15,423 |
| Each network's log odds also sent to the mixers | 15,360 |
| Learning rate 0.005, not 0.003 | 15,245 |
| Up to 8 extra early replays, 10% of early inputs hidden | 14,940 |
| Up to 32 extra early replays, no extra mixer contexts | 14,899 |

The extra replays per active pixel decay as `32 * exp(-used / 2e5)`.
Mixers trained on text and code are zeroed when the image starts,
which alone took the image from 15,998 to 15,774 after the other
thirteen files. The packaged model gave 14,913 there against 15,982.
The image step took 4,486 CPU seconds to encode against 1,104 on a
loaded machine, with no change in peak memory.

Sixteen more mixer sets saved 135 bytes for about 173 bytes of source
and are left out. A match on glyph shapes predicted the next row with
9.5% to 10% pixel error against 8.8% for repeating the row above. A
calibration stage saved 11 bytes, a second stage of residual networks
25, and a thirteenth network of 24 kinds at most 40. Averaged weights,
384 hidden units and weight decay helped single networks only.

## Exact 68000 parsing and `obj1` call targets at `628a36f`

`obj1` is a VAX executable with code in bytes 1,024 to 17,408. Its 716
longword-relative operands reach only 183 distinct targets. Coding
each as an absolute address took the file from 7,182 to 6,338 bytes.
`obj2` has 105 PC-relative calls costing 118 bytes, so the same
transform has nothing to act on there.

An exact count of 68000 extension words replaces the earlier skip
heuristic and gives the kind of each operand word that is due. The
parser took `obj2` from 37,687 to 37,439 bytes. One token for a frame
size equal to the lowest frame offset, true of 350 of 365 frame
setups, took it to 37,224. Further changes were replayed on the
parser's stream.

Hashing the operand kind into the 42 instruction contexts saved 223.8
bytes. With a final-layer set by kind and bit prefix that became 267.9,
and with three contexts on recent operands of the kind 367.1. Treating
bytes after a return as data until the next frame setup cost 4.4.

The package took `obj1`, `obj2` and `geo` from 82,478 to 80,172 bytes
in a run forked after the text files. Decoder cost was measured before
name tuning.

| Part | Decoder bytes | Data bytes saved |
| --- | ---: | ---: |
| VAX transform | +119 | 844 |
| Frame-size token | +227 | 215 |
| Parser, kinds, kind keys and four contexts | +453 | about 950 |
| Six row contexts for the font and `geo` headers | +182 | about 200 |
| Opcode-skeleton match with 8- and 12-opcode hashes | +247 | about 165 |

The skeleton match is left out and the row contexts are cut to two.
Predicting frame offsets by move-to-front rank saved about 100 bytes
for about 500 of source. Kind-keyed selectors for seven other mixer
sets ranged from −10.4 to +56.6 on `obj2`. The LSTMs' top byte or
separate log odds as mixer inputs cost 4.5 to 23.1.

For the `geo` samples, a sixth predictor stacking the other five saved
26 bytes of 37,201.8. A second, wider logistic per filter cost 6 to
305, and warping the mixture by a histogram of its own probability
transform 0.7 to 413.

## Run maps, contexts and mixer sets for text at `235c872`

A run map stores, for one hashed context, the byte that followed it
last and a confidence state for that byte. Sixteen maps each give the
mixers two inputs. The package also adds eight contexts for structured
files, a word with the word that followed the previous word, a word
with the last capitalised word, four contexts built from run-map
bytes, and eight first-layer mixer sets. Their keys are the last
punctuation, the match byte, column with word length, the previous
word, the byte at line start, the last two punctuation marks, quote
and sentence state, and a keyword.

All rows are replays of the ten text files from 441,215 bytes.

| Trial | Text bytes | Change |
| --- | ---: | ---: |
| History table of 2^26 / 2^27 buckets | 441,188 / 441,209 | −27 / −6 |
| Final-layer set keyed by LSTM top byte and confidence | 441,289 | +73 |
| Eight first-layer mixer sets, first choice of keys | 440,598 | −617 |
| Sixteen run maps | 440,188 | −1,027 |
| Run maps, mixer sets and structured-file contexts | 439,127 | −2,088 |
| Also the six word and run-byte contexts | 438,481 | −2,735 |
| Best eight mixer keys | 438,005 | −3,210 |
| Keys hashed to 14 bits each, as packaged | 438,093 | −3,122 |
| Space moved into the lowercase block of the symbol tree | 442,694 | +1,479 |
| Letters in frequency order / vowels first | 441,517 / 441,371 | +302 / +156 |

A full encode of that stack gave 536,545 bytes against 539,675, and
the residual LSTM loss brought the package to 536,381. Paired replays
under load took 795 and 1,249 seconds, 57% more single-threaded model
time on text.

The eight structured-file contexts alone saved 315 bytes, all on
`trans` and the three program files. A second candidate byte per run
map cost 15 on the screen, and a 17th map saved two to three. A
duplicate mixer bank at 3 or 0.3 times the rate cost 287 or 76 on a
300,000-byte prefix of `book1`.

The same run maps, contexts and mixer sets applied to the object files
at `1de0577` gave +17 on `obj1`, −236 on `obj2` and −2 on `geo`. On top
of the parser changes of `628a36f` they cost 81 bytes, so they run on
text only.

Without the networks, the ten text files cost 455,681.7 bytes in the
Makefile order. Seven other orders cost between 455,715.0 and
456,738.2. A history table of 2^24 buckets cost 340.9 more there, and
2^26 or 2^27 saved 74.2 or 72.5 against the 2^25 in use.

## Crossing 550,000 bytes

These figures include a C++ decoder, one stored data stream and all 7z
headers. Each row is a measured package. Decoder and container costs vary
with the implementation, identifier choices and PPMd order. The data
column isolates changes to the predictions and transforms.

| Configuration | Data | Decoder and headers | Complete 7z |
| --- | ---: | ---: | ---: |
| Previous commit `7729a8c` | 550,058 | 9,777 | 559,835 |
| Six 416-unit LSTMs, mixed object contexts and recalibrated predictors | 540,608 | 9,755 | 550,363 |
| Interpolate the byte trie across suffixes | 540,411 | 9,749 | 550,160 |
| Combine the two kinds of `book1` line break | 540,237 | 9,709 | 549,946 |
| Eight image networks, column-aware mixers and two decoder threads | 540,134 | 9,776 | 549,910 |
| Five 512-unit LSTMs and 2 × 16 matrix updates | 539,556 | 9,966 | 549,522 |
| Six image networks with revised pixel values and 4 × 8 updates | 539,457 | 9,894 | 549,351 |
| Four 512-unit LSTMs and one matrix row per update | 539,675 | 9,794 | 549,469 |
| Five 512-unit LSTMs, names reused across separate scopes | 539,457 | 9,376 | **548,833** |
| Four 512-unit LSTMs, names reused across separate scopes | 539,675 | 9,310 | **548,985** |

The first two changes to cross the line saved 197 and 174 data bytes
respectively. The byte trie used to exclude symbols already predicted by
a longer suffix. It now adds contributions from all matching orders,
discounting observed counts and passing residual probability down the
trie. The line model gets one opportunity per space to predict a normal
break or a break in the following word. For a break in `book1`, a small
tree conditioned on word length encodes the offset. Offset zero gives a
newline in place of the space. Other offsets insert a plus and newline.

The move from six 416-unit networks to five 512-unit networks saved
662 bytes on the ten text files. It gave back 77 on the objects,
four on `geo` and three on `pic`, a net saving of 578. With the larger
networks, using instruction contexts in every network cost 195 data
bytes compared with retaining fixed-stride contexts in two of them.

### Image trials

Starting every image trial from the same 523,476-byte prefix kept the
other thirteen files and the arithmetic coder state fixed. The first
trial reproduced the original 539,556-byte stream exactly. The current
pixel is learned once, followed by four draws with replacement from the
examples seen so far. The networks have two 192-unit hidden layers.

| Neural input for a white pixel | Networks | Separate columns in mixer | `pic` |
| --- | ---: | --- | ---: |
| 0 or −1, depending on seed | 8 | Yes | 16,080 |
| −0.5 | 4 | Yes | 16,028 |
| −0.5 | 6 | Yes | 15,981 |
| −0.5 | 8 | Yes | 15,958 |
| −0.5 | 6 | No | 16,009 |

The revised inputs also use the same learning rate for all seeds.
Moving from six to eight networks saved another 23 bytes at the cost of
two more sets of forward passes, updates and replay for 845,609 pixels.

For a second test we kept four LSTMs for text, then started a fifth
at `obj1`, where the networks reset. The first thirteen files took
523,602 bytes. Adding the fifth network back saved 91 bytes across the
two objects and `geo` relative to the four-network model. A first
implementation skipped the third of five loop iterations for text.
OpenMP assigned two active networks to one thread and none to another.
Iterating over just the four active networks fixed that imbalance.

The wider image networks also changed replay sampling. Two draws came
from the latest 32,768 eligible examples and two from the whole history.
The cost difference includes both changes. The last column includes
the decoder and headers before the identifier search.

| Image model on this second prefix | `pic` | Data | Complete 7z before name tuning |
| --- | ---: | ---: | ---: |
| 4 × 192 units, uniform replay | 16,028 | 539,630 | 550,007 |
| 6 × 192 units, uniform replay | 15,980 | 539,582 | 549,965 |
| 4 × 256 units, mixed replay | 15,915 | 539,517 | 549,910 |
| 6 × 256 units, mixed replay | 15,870 | 539,472 | 549,869 |

### Decoder size and speed

The 539,457-byte stream initially gave a 549,881-byte archive. Searching
for shorter PPMd encodings of identifier names and equivalent numeric
spellings saved another 530 bytes. The search checked the stripped GCC
builds for equivalence. The repository stores the winning identifier
table so that rebuilding requires no search.

For the four-network version, the same procedure brought the package
from 550,017 to 549,469 bytes. The extra 218 data bytes relative to five
networks are partly offset by the 100-byte reduction in decoder size.

We then used Clang's syntax tree to identify local variables and fields
that could share a short name. We tried renaming them one at a time,
then in groups, measuring the compressed C++ each time. The first
attempt missed a collision with a static array. The search now accounts
for static declarations in the same scope. We only kept a set of names
after GCC produced the same executable byte for byte.

| Search stage | Five networks | Four networks |
| --- | ---: | ---: |
| Original identifier search | 549,351 | 549,469 |
| Individual names, respecting scope | 548,985 | 549,115 |
| Joint changes to related names | 548,861 | 549,018 |
| Repeat joint changes with a different seed | 548,834 | 548,985 |
| Final package, selected PPMd order | **548,833** | **548,985** |

Both final packages use PPMd order 8 and 126 bytes of headers. The
five-network decoder went from 22,927 source bytes to 9,250 compressed
bytes. Four networks took 22,754 and 9,184 bytes respectively. Each
version retains its original arithmetic-coded input. The decoder for
five networks also gained explicit braces around the image training
loop, which cleared a compiler warning in serial builds.

Defining macros for common integer literals added between 7 and 15
bytes in a separate trial. Changing the source compressor's memory
from 512 KiB to 16 MiB made no difference to a 9,268-byte compressed
decoder. Reducing it to 256 KiB raised that cost to 9,850 bytes.

### Rebuilding from the corpus

The tuning runs reused saved predictions so that each candidate did
not need another full training run. For each finalist we then ran the
C++ encoder from the 14 original files with no prediction cache. The
fresh stream, generated C++ decoder, ZIP and complete 7z all matched
their intended versions byte for byte.

| Networks | Encode time | Coded bytes | C++ bytes | Complete 7z |
| --- | ---: | ---: | ---: | ---: |
| Five | 2h 35m 49s | 539,457 | 22,927 | 548,833 |
| Four | 2h 09m 45s | 539,675 | 22,754 | 548,985 |

The encoders used GCC 11.4 with `-march=native -fopenmp` on Linux.
Each compiled encoder matched the binary used for its fresh run.
These times include contention with the other experiments. The
challenge time limit applies to extraction.

### Timed restores

These tests used a Ryzen 9 7950X under WSL2 with GCC 11.4 targeting
Westmere. Each run started in its own empty directory, extracted the
two archive members, compiled the decoder and passed it `d` as its only
input. A six-hour timeout and a 3,500 MiB address space limit applied
to the decoder. All 14 files matched byte for byte. Their concatenation
in alphabetical order also matched the published SHA-256.

The first tests ran alongside other experiments. Times exclude
compilation. Peak memory is the maximum resident set reported by GNU
time, converted from KiB to MiB.

| Archive | Byte networks | Threads for byte prediction | Elapsed | Peak MiB |
| ---: | --- | ---: | ---: | ---: |
| 551,969 | 4 × 416 | 1 | 2h 31m 43s | 2,693.8 |
| 549,946 | 6 × 416 | 1 | 3h 11m 42s | 3,355.7 |
| 549,910 | 6 × 416 | 2 | 2h 47m 33s | 3,358.8 |
| 549,351 | 5 × 512 | 2 | 2h 43m 28s | 3,363.9 |
| 549,469 | 4 × 512 | 4 | 1h 52m 20s | 2,967.9 |

The final name changes preserved both the executable bytes and the
input for each 512-unit version. Serial builds with Linux Clang 20
and GCC 11 also matched their respective earlier builds before and
after renaming. A serial Clang check on the four-network encoder
matched the first 4,825 coded bytes. The full timed runs used GCC.

We extracted the two final packages again, one after the other,
on the same pair of cores. The four-network decoder used both hardware
threads on each core for the byte models. The five-network decoder used
one thread on each core. Both used two threads for image training.

| Final archive | Byte networks | Elapsed | Peak MiB |
| ---: | --- | ---: | ---: |
| 548,833 | 5 × 512 | 45m 52s | 3,364.25 |
| 548,985 | 4 × 512 | 23m 32s | 2,968.57 |

These tests ran after the large training jobs ended. Two older restores
still overlapped the four-network measurement. The earlier timing for
the same four-network decoder was 4.8 times as long under load. Targeting
Westmere controls the instruction set. Run time on the judge's Core i7
M620 remains unknown.

### Matrix update throughput

Accumulating each matrix gradient in small blocks removes the full-size
gradient buffers. Each block retains the original reverse time order
and is applied after all its contributing frames. On two Ryzen cores
with GCC targeting Westmere, an 8,192-byte `book1` prefix gave the same
3,016 coded bytes across all three implementations. Measuring from input
byte 1,024, then repeating in reverse test order, gave the following rates.

| Gradient update | Input bytes per second |
| --- | ---: |
| Full gradient buffers | 308.6 |
| 2 rows × 16 columns | 372.4 |
| 4 rows × 8 columns | 388.9 |

These are short, paired throughput tests on the development machine.
The full restore includes image matching and replay, which the prefix
test never reaches.

### Reducing the work per byte

We compared subsets of the 512-unit networks on the recorded conditional
probabilities. Removing the third network changed the neural-only estimate
by 1.3 bytes on the ten text files and 287.4 bytes on the binary inputs.
That estimate misses how the bit mixer adapts. After running the actual
mixer, removing that network added 126 bytes on the ten text files and
92 bytes on the rest of the corpus. It freed about 396 MiB.

In a separate four-network trial, increasing the history table from
33,554,432 to 45,800,000 buckets and replacing the last stride predictor
with instruction contexts cost 243 data bytes. That trial changed two
things at once, so it cannot isolate the effect of table size.

Another test reused the same four 512-unit predictors across two
versions of the surrounding codec. Changes to the transforms, mixer
and calibration reduced the stream from 541,318 to 540,759 bytes.
Before tuning source names, the complete archives took 551,704 and
551,210 bytes. The better of those streams still cost 1,084 bytes more
than the final four-network stream.

We tested the thread count on the same two cores as reported by WSL2,
using both hardware threads per core for the four-thread runs. Tests
used 6,144 bytes of `book1`, excluding the first 512 from timing. Each
run matched the coded prefix for its model. Repeating the configurations
in reverse order gave the following combined rates.

| Active networks | Threads | Update | Input bytes per second |
| ---: | ---: | --- | ---: |
| 5 | 2 | 4 × 8 | 305.3 |
| 4 | 2 | 4 × 8 | 427.3 |
| 4 | 4 | 4 × 8 | 682.0 |

A second paired test compared 4 × 8 updates with accumulating one
complete matrix row at a time. The latter raised throughput from 644.4
to 706.6 bytes per second. Both variants visit time steps in reverse
order. Processing all columns of a row made the inner loops simpler.
Unrolling the forward product by hand was counterproductive in a
separate five-network run, dropping throughput from 302.5 to 242.6.

### Compiler settings and concurrent work

For the four-network package, we added a timer and an early exit to
the extracted decoder. Each run checked 12,288 bytes against the
normalized beginning of `book1` and excluded the first 1,024 bytes
from timing. GCC 11.4 used `-O3 -ffp-contract=off -fno-math-errno`
and `-fopenmp` with the target flags below. Both passes used the same four
logical CPUs on two cores. The second pass reversed the test order.

| Target flags | Busier machine, bytes/s | Lighter load, bytes/s |
| --- | ---: | ---: |
| `-march=westmere` | 245.5 | 560.2 |
| Also `-funroll-loops` | 243.0 | |
| Also `-fprefetch-loop-arrays` | 243.3 | |
| Also `-mtune=generic` | 243.9 | 531.3 |
| Also `-fvect-cost-model=unlimited` | 239.6 | |
| `-march=native` | 225.1 | 444.1 |

The machine was also rebuilding and extracting complete archives.
Reducing the number of additional training jobs from seven to one
more than doubled the baseline rate. One earlier restore finished
near the end of the first batch. With four training jobs the baseline reached
351.7 bytes/s. These results describe this workload on the Ryzen.
They cannot predict the speed of a dedicated Core i7 M620.

### Per-file comparison

The middle column pair measures data emitted between file boundaries
for the two 512-unit builds. The final four arithmetic-coder bytes
are charged to `pic`. The comparison column transcribes the 553,433-byte
entry reported by iczelia in the encode.su discussion supplied with
the project. Different orders and shared predictor state affect the
attribution to individual files. The two books together cost 21 fewer
bytes in our five-network stream and 68 more in the four-network stream.

| File | Five networks | Four networks | encode.su |
| --- | ---: | ---: | ---: |
| `book1` | 179,776 | 179,835 | 175,510 |
| `book2` | 109,448 | 109,478 | 113,735 |
| `paper1` | 9,604 | 9,611 | 9,399 |
| `paper2` | 15,407 | 15,408 | 16,343 |
| `news` | 77,386 | 77,406 | 76,924 |
| `bib` | 16,994 | 16,997 | 17,691 |
| `trans` | 9,301 | 9,305 | 9,459 |
| `progc` | 7,658 | 7,657 | 7,701 |
| `progp` | 6,408 | 6,413 | 6,291 |
| `progl` | 9,107 | 9,105 | 8,876 |
| `obj1` | 7,166 | 7,182 | 7,492 |
| `obj2` | 37,615 | 37,687 | 36,944 |
| `geo` | 37,606 | 37,609 | 37,592 |
| `pic` | 15,981 | 15,982 | 14,794 |
| **Data** | **539,457** | **539,675** | **538,751** |

With six 512-unit networks, the two-way history table had to shrink to
20,600,000 buckets. The resulting stream was 539,661 bytes. The sixth
network and table reduction together cost 204 bytes against five and
saved only 14 bytes against four.

### Shipping a compiled executable

For the four-network stream, the Linux x86-64 executable built with GCC
11.4 took 600,280 bytes. The compressed versions all unpacked to that
same executable. The source entry stores the arithmetic-coded data
unchanged and compresses only the C++.

| Native Linux executable wrapper | Bytes |
| --- | ---: |
| 7z, level 9 | 568,548 |
| ZIP, level 9 | 571,730 |
| bzip2, level 9 | 581,702 |

## Reducing the recurrent model cost after `7729a8c`

The 559,835-byte version used independent input and forget gates. With a
coupled gate, one number chooses the fraction of the old cell to retain.
The remaining fraction goes to the new candidate. That removes one of
four blocks from the input embeddings, recurrent weights and derivatives.
The smaller matrices let us test wider models within the memory budget.

The table records actual encoder outputs before tuning the compressed
source. Each row includes the decoder and headers in the last column.
These trials used PPMd order 8 for the C++ and stored the coded data
verbatim. A completed encode alone does not establish decoder compatibility.

| Units per network | Update window | Optimization change | Data | Complete 7z |
| ---: | ---: | --- | ---: | ---: |
| 224 | 16 | Coupled gates, forget bias 1 | 548,114 | 558,187 |
| 288 | 32 | Coupled gates, forget bias 0 | 546,759 | 556,833 |
| 352 | 32 | Coupled gates, forget bias 1 | 546,021 | 556,093 |
| 288 | 32 | More weight on the latest gradient | 545,466 | 555,543 |
| 320 | 32 | Also slow down the second moment | 544,281 | 554,355 |

The last two rows use zero forget bias. For each clipped gradient `g`,
the optimizer moves the first moment halfway toward `g`, then uses the
average of that updated moment and `g` for the step. The current window
therefore supplies three quarters of the numerator. In the last row,
the squared gradient gets a weight of 0.0002 in the second moment
instead of 0.001. Each network still sees only already decoded training
targets. The archive carries no training examples or learned weights.

### Screening training schedules on `book1`

We measured 69 schedules and a 320-unit reference on the first 245,760
normalized bytes. For each bit we recorded the change in the network's
log odds. Adding 15% or 20% of that change to the recorded mixer log odds
gave two estimates of the change in coding cost. The score below averages
the two estimates. Positive numbers mean fewer bytes. The mixer weights
stay fixed in this calculation, so these figures only guide selection.

We repeated 13 schedules on all 767,389 normalized bytes. The candidate
networks grew from 416 units to 448, so both width and sample length
changed. Only seven of the ten positive short scores stayed positive.

| Matrix rates, recurrent and output | Weight on squared gradient | Other change | Short score | Full score |
| --- | --- | --- | ---: | ---: |
| 0.00125, 0.002 | max(0.0003, 0.3 / (window + 500)) | | 11.61 | 108.03 |
| 0.0015, 0.0025 | 0.001 | | 28.72 | 105.19 |
| 0.0006, 0.0012 | 0.0003 | | −5.99 | −23.14 |
| 0.00125, 0.002 | 0.0003 | Context embedding rate 0.095 | 23.70 | −1,009.08 |

Here `window` counts completed updates of 32 bytes each. The third row
had the largest gain in the isolated neural predictor, 1,180.39 bytes
on the full book. The negative mixer score illustrates why an isolated
gain need not carry through to the archive.

We also screened 120 sets of network inputs. The short test used
224 hidden units and 245,760 input bytes. Eleven configurations advanced
to 320 units and 767,389 bytes. Each column below subtracts its own
14-input control using the same estimated mixer score as above.

| Extra input | Short gain | Long gain |
| --- | ---: | ---: |
| Previous word and latest byte | 19.74 | −38.39 |
| Current word prefix and latest byte | 7.63 | 94.39 |
| Current word prefix and two earlier character classes | 2.72 | 97.57 |

The best addition on the short test hurt on the longer one. The shipping
networks retain their 14 inputs each. The values above do not establish
that adding a fifteenth would help the full ensemble.

### Does grouping text help?

With four 320-unit networks, we moved the `book1` settings along with
the file and left the last ten files in the same order. The first
column below uses `book1 book2 paper1 paper2`. The second uses
`book2 paper2 paper1 book1`. These are measured stream bytes.

| File | `book1` first | `book2` first | Change |
| --- | ---: | ---: | ---: |
| `book1` | 180,323 | 175,714 | −4,609 |
| `book2` | 110,307 | 114,550 | +4,243 |
| `paper1` | 9,718 | 9,491 | −227 |
| `paper2` | 15,552 | 16,407 | +855 |
| First four files | 315,900 | 316,162 | +262 |
| **All files** | **542,845** | **543,529** | **+684** |

Putting `book2` first shifts costs in the same direction as the per-book
gap with the encode.su entry. Its actual coding order is unknown. The
two books together saved 366 bytes, the two papers cost 628 more, and
the remaining files cost another 422. The entry keeps `book1` first.

A single 128-unit network and the context mixer coded the normalized
books in 290,583 estimated bytes with each book kept together. Alternating
4,096-byte blocks added 6,952 bytes. Even 327,680-byte blocks added
1,804. These comparisons exclude the cost of describing splits. Swapping
the two whole books instead saved 65 bytes in that test.

The articles in `news` have independent headers and bodies. In a separate
four-network test after both books and papers, placing articles with shared
vocabulary next to each other reduced `news` from 78,675.50 to 78,182.86
estimated bytes. The five subsequent text files went from 50,364.09 to
50,372.00. The 485-byte combined saving would have to cover the original
order of 241 articles and code to undo the rearrangement. An arbitrary
permutation takes about 196 bytes at a uniform probability. We kept the
original article order.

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
The first 13 files at this revision emitted 537,796 bytes before the
image. This historical comparison counts the four final arithmetic
coder bytes in the first file.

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
forum post was 1,281 bytes below the page in `b2d6845`.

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

### Reproducing the book1 widths

`fit_widths.cpp` fits a small line-break predictor to spaces and newlines
before lowercase continuations in `book1`. The fit averages the last six
of twelve passes over the book. The decoder at `7729a8c` used 26 lowercase
letter adjustments. Including spaces, capitals, digits and punctuation
saved 182 stream bytes at a cost of 44 compressed decoder bytes in an
isolated rebuild of that version. The 91 entries below cover ASCII 32
through 122. Subtract the value of `K` from each byte and divide by 14
to obtain the adjustment to a unit character width.

```sh
mkdir -p build
c++ -std=c++17 -O3 -ffp-contract=off fit_widths.cpp -o build/fit_widths
build/fit_widths < corpus/book1
# IMXKKKKKKKKIDBSKKIKKKKKKKKJJJKJNKSSOMMMOTNKKMOOSLKLOWLLSKNKKKKKKKLMJNLELNFINFUNMNLHHGNKQKLJ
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
