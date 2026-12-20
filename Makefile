# The encoder and decoder share this order. Only the reference digest uses sorted names.
pack_order := book1 book2 paper1 paper2 news bib trans progc progp progl obj1 obj2 geo pic
inputs := $(addprefix corpus/,$(pack_order))
names := $(sort $(pack_order))
sha256 := 3a1586fb28c0d9b767e561b604092ce73336cd3eedc5df0f29c9db1a63f0f124

# Both halves must round the floating-point mixer updates the same way.
common := -std=c++17 -ffp-contract=off -Wall -Wextra -Ibuild

.PHONY: all test
all: build/calgary

build/calgary: extract.cpp codec.hpp build/files.inc build/corpus.inc
	$(CXX) $(common) -Os $< -o $@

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

test: build/calgary
	@wc -c $<
	@test "$$(wc -c < $<)" -lt 700000 || { echo "Executable must be under 700,000 bytes"; exit 1; }
	@set -e; dir=$$(mktemp -d); trap 'rm -rf "$$dir"' EXIT; \
	  cp $< "$$dir/"; \
	  (cd "$$dir" && ./calgary); \
	  for name in $(names); do cmp "corpus/$$name" "$$dir/$$name"; done; \
	  cd "$$dir"; \
	  test "$$(cat $(names) | shasum -a 256)" = "$(sha256)  -"; \
	  echo "All 14 files match."
