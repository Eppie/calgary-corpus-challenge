# The encoder and decoder share this order. Only the reference digest uses sorted names.
pack_order := book1 book2 paper1 paper2 news bib trans progc progp progl obj1 obj2 geo pic
inputs := $(addprefix corpus/,$(pack_order))
names := $(sort $(pack_order))
sha256 := 3a1586fb28c0d9b767e561b604092ce73336cd3eedc5df0f29c9db1a63f0f124

# Both halves must round the floating-point mixer updates the same way.
common := -std=c++17 -ffp-contract=off -Wall -Wextra -Ibuild

.PHONY: all test archives
all: build/calgary

build/calgary: extract.cpp codec.hpp build/files.inc build/corpus.inc
	$(CXX) $(common) -Oz -fno-exceptions -fno-rtti -Wl,-x,-dead_strip,-no_function_starts $< -o $@

build/encode: encode.cpp codec.hpp build/files.inc Makefile
	@mkdir -p build
	$(CXX) $(common) -O3 $< -o $@

build/files.inc: $(inputs) Makefile
	@mkdir -p build
	@set -e; { \
	  echo 'static constexpr File files[] = {'; \
	  for name in $(pack_order); do \
	    echo "{\"$$name\", $$(wc -c < "corpus/$$name")},"; \
	  done; \
	  echo '};'; \
	} > $@.tmp
	@mv $@.tmp $@

build/corpus.inc: $(inputs) build/encode
	@cat $(inputs) > build/corpus.raw
	@build/encode < build/corpus.raw > $@.tmp
	@mv $@.tmp $@

# ZPAQ normally appends a new version. Always start with an empty directory.
build/entry.zpaq: build/calgary
	@set -e; cd build; dir=$$(mktemp -d package.XXXXXX); \
	  zpaq a "$$dir/entry.zpaq" calgary -m5 -t1; \
	  mv "$$dir/entry.zpaq" entry.zpaq; rmdir "$$dir"

build/entry.zip: build/calgary
	@cd build && zip -9Xq entry.zip calgary

build/entry.7z: build/calgary
	@cd build && bsdtar --format=7zip --options compression=lzma2 -cf entry.7z calgary

build/entry.bz2: build/calgary
	@bzip2 -9c $< > $@

archives: build/entry.zpaq build/entry.zip build/entry.7z build/entry.bz2
	@wc -c build/calgary $^

test: build/entry.zpaq
	@wc -c build/calgary $<
	@test "$$(wc -c < $<)" -lt 600000 || { echo "Archive must be under 600,000 bytes"; exit 1; }
	@set -e; dir=$$(mktemp -d); trap 'rm -rf "$$dir"' EXIT; \
	  zpaq x $< -to "$$dir/" -t1; \
	  cmp build/calgary "$$dir/calgary"; \
	  (cd "$$dir" && ./calgary); \
	  for name in $(names); do cmp "corpus/$$name" "$$dir/$$name"; done; \
	  cd "$$dir"; \
	  test "$$(cat $(names) | shasum -a 256)" = "$(sha256)  -"; \
	  echo "All 14 files and the combined SHA-256 match."

# A second packaging option carries the C++ decoder and a separate stream.
.PHONY: source test-source
source: build/source.zip build/source.zpaq build/source.7z
	@wc -c $^

build/source.zip: source_archive.py source_decoder.cpp codec.hpp build/files.inc build/corpus.inc
	python3 source_archive.py $@.tmp
	@mv $@.tmp $@

build/source.zpaq: build/source.zip
	@set -e; cd build; dir=$$(mktemp -d source.XXXXXX); \
	  unzip -q source.zip -d "$$dir"; \
	  (cd "$$dir" && zpaq a source.zpaq d.cpp d -m5 -t1 -noattributes); \
	  mv "$$dir/source.zpaq" source.zpaq; rm "$$dir/d.cpp" "$$dir/d"; rmdir "$$dir"

# Write two independent 7z blocks. PPMd models the source well, while the
# arithmetic-coded stream is smaller when stored without a second model.
SEVENZIP ?= $(if $(wildcard build/7zz),$(abspath build/7zz),7zz)
seven_flags := -mtm=off -mta=off -mtc=off -mhc=off
build/source.7z: build/source.zip
	@set -e; cd build; dir=$$(mktemp -d source.XXXXXX); \
	  unzip -q source.zip -d "$$dir"; \
	  (cd "$$dir" && $(SEVENZIP) a $(seven_flags) -m0=PPMd:o=8:mem=16m source.7z d.cpp && \
	    $(SEVENZIP) a $(seven_flags) -mx=0 source.7z d); \
	  mv "$$dir/source.7z" source.7z; rm "$$dir/d.cpp" "$$dir/d"; rmdir "$$dir"

test-source: build/source.zpaq build/source.zip build/source.7z
	@test "$$(wc -c < build/source.7z)" -lt 565000 || { echo "Archive must be under 565,000 bytes"; exit 1; }
	@set -e; dir=$$(mktemp -d); trap 'rm -rf "$$dir"' EXIT; \
	  zpaq x $< -to "$$dir/" -t1; \
	  for name in d.cpp d; do \
	    unzip -p build/source.zip "$$name" | cmp - "$$dir/$$name"; \
	    bsdtar -xOf build/source.7z "$$name" | cmp - "$$dir/$$name"; \
	  done; \
	  (cd "$$dir" && $(CXX) -std=c++17 -ffp-contract=off -O3 d.cpp -o restore && ./restore d); \
	  for name in $(names); do cmp "corpus/$$name" "$$dir/$$name"; done; \
	  cd "$$dir"; \
	  test "$$(cat $(names) | shasum -a 256)" = "$(sha256)  -"; \
	  echo "Source decoder produced all 14 files and the expected SHA-256."
