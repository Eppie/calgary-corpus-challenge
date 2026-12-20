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
that the executable is under 700,000 bytes, and runs a copy in an empty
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

The encoder groups similar files using `pack_order` in the Makefile. It
retains the model across boundaries. A full reset for every file grew the
stream to 639,186 bytes. The published digest still uses alphabetical order.

On macOS ARM64 the executable measured 645,624 bytes, including a 620,302-byte
coded stream. The data shares the Mach-O constant data segment with the file
table to reduce page padding.

For each bit, 24 contexts describe recent bytes, repeated words, character
classes and other patterns. A separate match search predicts how an earlier
sequence continues. For `geo`, `obj1` and `obj2`, the model looks at bytes
spaced two and four positions apart. For `pic`, it uses nearby pixels from
the current row and three preceding rows, each 216 bytes wide.

Six logistic regressions predict the next bit. A second layer combines
their scores according to the available history, match length and bit
position. Both layers learn after each bit. The encoder and decoder use
the same updates and 32-bit arithmetic coding interval. The Makefile
disables floating-point contraction so both builds round updates alike.

The main context table uses 128 MiB. The match index, history, model
weights and output buffer bring the decoder's working storage to about
154 MiB. Before writing any files, the decoder checks the consumed stream
length and an FNV-1a checksum. The published SHA-256 is only used by
`make test`.
