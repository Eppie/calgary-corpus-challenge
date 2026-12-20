# Calgary self-extractor

This C++17 program packs the 14 [Calgary corpus](https://mattmahoney.net/dc/calgary.html)
files into a single executable. The encoder and decoder implement adaptive
binary arithmetic coding in this repository. Neither uses an external
compressor or compression library.

## Build and check

Use a C++17 compiler, Make, and `shasum`. For a fresh clone, download and
unpack the original dataset once. The ZIP is only the input distribution.

```sh
curl -fLO https://mattmahoney.net/dc/calgary.zip
unzip -LL -n calgary.zip -d corpus
```

With `corpus/` present, run `make test`. It builds `build/calgary`, checks
that the executable is under 1,000,000 bytes, and runs a copy in an empty
temporary directory. It compares each file with its original and verifies
the combined SHA-256 against the published digest.

## Extract

From the repository root, run the executable in a new directory.

```sh
mkdir output
(cd output && ../build/calgary)
```

Only the executable is needed at runtime. It takes no arguments and stops
if a destination file already exists. Files written before an error remain
in place. The macOS build is for local testing. The official challenge
accepts compiled entries for Linux and Windows.

## How it works

The encoder processes the files in alphabetical order as one stream.
For each bit, it predicts the probability of a zero from the bits already
known in the current byte and up to eight preceding bytes. Predictions
start with the shortest history. Each longer history combines its own
counts with the preceding prediction, giving that prediction more weight
when both bit values have been seen. Each bit retains at least a 1 in 512
chance to limit the cost of unexpected values.

The model indexes zero- and one-byte histories directly. Longer histories
share a 64 MiB hash table. Each entry holds the bit counts for one
four-bit tree, so four consecutive predictions reuse one lookup. A tag
identifies when a different history has taken over a table slot.

The arithmetic coder narrows a 32-bit interval for each bit and emits
leading bytes shared by both endpoints. The decoder repeats the same
integer calculations to recover the bits. It checks the stream length
and an FNV-1a checksum before creating any files. The decoder also
uses a 3 MiB output buffer during extraction.
