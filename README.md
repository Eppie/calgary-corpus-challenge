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
that the executable is under 2,000,000 bytes, and runs a copy in an empty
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
For each bit, the model counts zeros and ones seen after the same partial
byte, first alone, then with one and two preceding bytes. Each more
specific estimate starts with two virtual observations from the broader
estimate. The model halves both counts when either reaches 255.

The arithmetic coder narrows a 32-bit interval for each bit and emits
leading bytes shared by both endpoints. The decoder repeats the same
integer calculations to recover the bits. It checks the stream length
and an FNV-1a checksum before creating any files. The model uses about
32 MiB of memory, plus a 3 MiB output buffer during extraction.
