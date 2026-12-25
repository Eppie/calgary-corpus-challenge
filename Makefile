# The transforms refer to these file positions. Alphabetical order is only
# used when checking the published digest.
pack_order := book1 book2 paper1 paper2 news bib trans progc progp progl obj1 obj2 geo pic
inputs := $(addprefix corpus/,$(pack_order))
names := $(sort $(pack_order))
sha256 := 3a1586fb28c0d9b767e561b604092ce73336cd3eedc5df0f29c9db1a63f0f124

# Both halves must round the online model updates the same way.
common := -std=c++17 -ffp-contract=off -fno-math-errno -Wall -Wextra -Ibuild
decoder_flags := -std=c++17 -O3 -ffp-contract=off -fno-math-errno
linux_flags := -march=westmere -fopenmp
entry_flags := -march=haswell -fopenmp
SEVENZIP ?= $(if $(wildcard build/7zz),$(abspath build/7zz),$(shell command -v 7zz || command -v 7z || echo 7zz))
seven_flags := -mtm=off -mta=off -mtc=off -mhc=off -mmt=1

.PHONY: all source check-size unpack-source test-source test-bounded test-linux test-wrappers
all: build/calgary

build/encode: encode.cpp codec.hpp build/files.inc Makefile
	@mkdir -p build
	$(CXX) $(common) -O3 $(ENCODE_FLAGS) $< -o $@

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

# One standalone translation unit and a single input file form the entry.
build/source.zip: source_archive.py decoder_names.json source_decoder.cpp codec.hpp build/files.inc build/corpus.inc
	python3 source_archive.py $@.tmp
	@mv $@.tmp $@

# Use separate blocks. Only the decoder goes through PPMd. Store the
# arithmetic-coded data verbatim, with timestamps disabled for both files.
build/source.7z: build/source.zip
	@set -e; order=$$(python3 -c 'import json; print(json.load(open("decoder_names.json"))["order"])'); \
	  cd build; dir=$$(mktemp -d source.XXXXXX); trap 'rm -rf "$$dir"' EXIT; \
	  unzip -q source.zip -d "$$dir"; \
	  (cd "$$dir" && chmod 644 d.cpp d && $(SEVENZIP) a $(seven_flags) -m0=PPMd:o=$$order:mem=16m source.7z d.cpp && \
	    $(SEVENZIP) a $(seven_flags) -mx=0 source.7z d); \
	  mv "$$dir/source.7z" source.7z

check-size: build/source.7z
	@wc -c $<
	@test "$$(wc -c < $<)" -lt 550000 || { echo "Archive must be under 550,000 bytes"; exit 1; }

# A convenient copy of the exact two archive members for inspection.
unpack-source: build/source.7z
	@$(SEVENZIP) x -aoa -obuild/entry $< d.cpp d

# The external reference files are only needed after restore exits.
define compare_outputs
for name in $(names); do cmp "corpus/$$name" "$$dir/$$name"; done; \
test "$$(cd "$$dir" && cat $(names) | shasum -a 256)" = "$(sha256)  -"; \
echo "All 14 files and the combined SHA-256 match."
endef

test-bounded: DECODE_FLAGS := $(linux_flags)
test-bounded: run_limits := ulimit -v 3880000 && export OMP_STACKSIZE=2M &&
test-bounded: run_decoder := /usr/bin/time -v timeout 6h
test-bounded test-source: check-size
	@set -e; dir=$$(mktemp -d build/restore.XXXXXX); trap 'rm -rf "$$dir"' EXIT; \
	  $(SEVENZIP) x "-o$$dir" build/source.7z; \
	  (cd "$$dir" && $(CXX) $(decoder_flags) $(DECODE_FLAGS) d.cpp -o restore && \
	    $(run_limits) $(run_decoder) ./restore d); \
	  $(compare_outputs)

# Mount only the unwrapped entry to keep the originals outside the container.
LINUX_IMAGE ?= gcc:12.4
test-linux: check-size
	@set -e; dir=$$(mktemp -d "$$PWD/build/linux.XXXXXX"); trap 'rm -rf "$$dir"' EXIT; \
	  $(SEVENZIP) x "-o$$dir" build/source.7z; \
	  docker run --rm --platform linux/amd64 --network none \
	    --memory=3500m --memory-swap=3500m -v "$$dir:/entry" -w /entry \
	    --user "$$(id -u):$$(id -g)" $(LINUX_IMAGE) bash -ec ' \
	      uname -m && g++ --version | head -1; \
	      g++ $(decoder_flags) $(linux_flags) d.cpp -o restore; \
	      time OMP_STACKSIZE=2M timeout 6h ./restore d; \
	      if test -r /sys/fs/cgroup/memory.peak; then echo "Peak container bytes $$(cat /sys/fs/cgroup/memory.peak)"; fi'; \
	  $(compare_outputs)

# The entry: the compact decoder under its own ZPAQ model, then the data
# stored. packing/decoder.cpp.in is the hand-shortened form of codec.hpp and
# source_decoder.cpp, so a change to either needs the same change there.
# Writing a custom model needs libzpaq; the stock zpaq program extracts it.
zpaq_dir := build/zpaq715
zpaq_hash := e85ec2529eb0ba22ceaeabd461e55357ef099b80f61c14f377b429ea3d49d418
$(zpaq_dir)/libzpaq.cpp:
	@set -e; mkdir -p $(zpaq_dir); cd $(zpaq_dir); \
	  curl -fsSL https://mattmahoney.net/dc/zpaq715.zip -o source.zip; \
	  echo "$(zpaq_hash)  source.zip" | shasum -a 256 -c -; \
	  unzip -oq source.zip libzpaq.cpp libzpaq.h; rm source.zip

build/zpack: packing/zpack.cpp $(zpaq_dir)/libzpaq.cpp
	$(CXX) -std=c++17 -O2 -Dunix -DNOJIT -I$(zpaq_dir) $^ -o $@

build/calgary.zpaq: build/source.zip build/zpack packing/decoder.cpp.in packing/decoder.cfg
	@set -e; dir=$$(mktemp -d build/zpaq.XXXXXX); trap 'rm -rf "$$dir"' EXIT; \
	  unzip -p build/source.zip d > "$$dir/d"; \
	  sed "s/PAYLOAD_SIZE/$$(wc -c < "$$dir/d" | tr -d ' ')/" packing/decoder.cpp.in > "$$dir/d.cpp"; \
	  build/zpack "$$dir/d.cpp" packing/decoder.cfg "$$dir/d" > "$$dir/calgary.zpaq"; \
	  mv "$$dir/calgary.zpaq" $@
	@wc -c $@

# Restore from the entry exactly as a recipient would, on x86-64 Linux.
.PHONY: test-zpaq
test-zpaq: build/calgary.zpaq
	@set -e; dir=$$(mktemp -d build/restore.XXXXXX); trap 'rm -rf "$$dir"' EXIT; \
	  zpaq x build/calgary.zpaq -to "$$dir/" -t1; \
	  (cd "$$dir" && g++ $(decoder_flags) $(entry_flags) d.cpp -o restore && \
	    /usr/bin/time -v timeout 6h ./restore d); \
	  $(compare_outputs)

# Optional packaging comparisons. ZPAQ appends versions by default, so
# create each archive from scratch in a new directory.
build/source.zpaq: build/source.zip
	@set -e; cd build; dir=$$(mktemp -d source.XXXXXX); trap 'rm -rf "$$dir"' EXIT; \
	  unzip -q source.zip -d "$$dir"; \
	  (cd "$$dir" && zpaq a source.zpaq d.cpp d -m5 -t1 -noattributes); \
	  mv "$$dir/source.zpaq" source.zpaq

source: build/source.zip build/source.zpaq build/source.7z
	@wc -c $^

test-wrappers: source
	@set -e; dir=$$(mktemp -d build/wrappers.XXXXXX); trap 'rm -rf "$$dir"' EXIT; \
	  $(SEVENZIP) x "-o$$dir" build/source.7z; \
	  mkdir "$$dir/other"; zpaq x build/source.zpaq -to "$$dir/other/" -t1; \
	  for name in d.cpp d; do \
	    unzip -p build/source.zip "$$name" | cmp - "$$dir/$$name"; \
	    cmp "$$dir/other/$$name" "$$dir/$$name"; \
	  done

# Native self-extractor, independent of the source entry.
.PHONY: test archives
ifeq ($(shell uname -s),Darwin)
strip_flags := -Wl,-x,-dead_strip,-no_function_starts
else
strip_flags := -s
endif

build/calgary: extract.cpp codec.hpp build/files.inc build/corpus.inc Makefile
	$(CXX) $(common) -O3 -fno-exceptions -fno-rtti $(strip_flags) $< -o $@

build/entry.zpaq: build/calgary
	@set -e; cd build; dir=$$(mktemp -d package.XXXXXX); trap 'rm -rf "$$dir"' EXIT; \
	  zpaq a "$$dir/entry.zpaq" calgary -m5 -t1; \
	  mv "$$dir/entry.zpaq" entry.zpaq

build/entry.zip: build/calgary
	@cd build && zip -9Xq entry.zip calgary

build/entry.7z: build/calgary
	@set -e; cd build; dir=$$(mktemp -d package.XXXXXX); trap 'rm -rf "$$dir"' EXIT; \
	  $(SEVENZIP) a $(seven_flags) -mx=9 "$$dir/entry.7z" calgary; \
	  mv "$$dir/entry.7z" entry.7z

build/entry.bz2: build/calgary
	@bzip2 -9c $< > $@

archives: build/entry.zpaq build/entry.zip build/entry.7z build/entry.bz2
	@wc -c build/calgary $^

test: build/entry.zpaq
	@wc -c build/calgary $<
	@test "$$(wc -c < $<)" -lt 600000 || { echo "Archive must be under 600,000 bytes"; exit 1; }
	@set -e; dir=$$(mktemp -d build/native.XXXXXX); trap 'rm -rf "$$dir"' EXIT; \
	  zpaq x $< -to "$$dir/" -t1; \
	  cmp build/calgary "$$dir/calgary"; \
	  (cd "$$dir" && ./calgary); \
	  $(compare_outputs)
