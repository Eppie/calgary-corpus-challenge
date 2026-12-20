# Calgary self-extractor

This C++17 program embeds all 14 [Calgary corpus](https://mattmahoney.net/dc/calgary.html)
files as one bzip2 stream. It decompresses and checks the stream in memory
before writing the files. The macOS build uses the system bzip2 library.
It is a local benchmark. The official challenge accepts compiled programs
for Linux and Windows.

## Build and check

Use a C++17 compiler, Make, `bzip2`, the bzip2 development headers and library,
`xxd`, and `shasum`. For a fresh clone, first
download the original corpus and lowercase its filenames.

```sh
curl -fLO https://mattmahoney.net/dc/calgary.zip
unzip -LL -n calgary.zip -d corpus
```

Run `make test` to build `build/calgary`, verify that it is under 2,000,000
bytes, run a copy in an empty temporary
directory, compare each output with its original, and check the combined
SHA-256 against the published digest. Git ignores the corpus, ZIP, and build
artifacts.

Run `make build/entry.zip` to wrap the executable in an optional ZIP.
Unzip it before running the executable.

## Extract

From the repository root, run the executable in a new directory.

```sh
mkdir output
(cd output && ../build/calgary)
```

Only the executable is needed at runtime. It takes no arguments and stops
if a destination file already exists. Files written before an error remain
in place.
