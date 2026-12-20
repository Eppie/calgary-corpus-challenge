# Calgary self-extractor

This C++17 baseline embeds all 14 [Calgary corpus](https://mattmahoney.net/dc/calgary.html)
files verbatim in one executable. It tests standalone extraction. It does
not compress the data or qualify for the challenge leaderboard.

## Build and check

Use a C++17 compiler, Make, `xxd`, and `shasum`. For a fresh clone, first
download the original corpus and lowercase its filenames.

```sh
curl -fLO https://mattmahoney.net/dc/calgary.zip
unzip -LL -n calgary.zip -d corpus
```

Run `make test` to build `build/calgary`, run a copy in an empty temporary
directory, compare each output with its original, and check the combined
SHA-256 against the published digest. Git ignores the corpus, ZIP, and build
artifacts.

## Extract

From the repository root, run the executable in a new directory.

```sh
mkdir output
(cd output && ../build/calgary)
```

Only the executable is needed at runtime. It takes no arguments and stops
if a destination file already exists. Files written before an error remain
in place.
