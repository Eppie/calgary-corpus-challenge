names := bib book1 book2 geo news obj1 obj2 paper1 paper2 pic progc progl progp trans
inputs := $(addprefix corpus/,$(names))
sha256 := 3a1586fb28c0d9b767e561b604092ce73336cd3eedc5df0f29c9db1a63f0f124

.PHONY: all test
all: build/calgary

build/calgary: extract.cpp codec.hpp build/corpus.inc
	$(CXX) -std=c++17 -Os -Wall -Wextra -Ibuild $< -o $@

build/encode: encode.cpp codec.hpp Makefile
	@mkdir -p build
	$(CXX) -std=c++17 -O3 -Wall -Wextra $< -o $@

build/corpus.inc: $(inputs) build/encode Makefile
	@cat $(inputs) > build/corpus.raw
	@set -e; { \
	  build/encode < build/corpus.raw; \
	  echo 'static constexpr File files[] = {'; \
	  for name in $(names); do \
	    echo "{\"$$name\", $$(wc -c < "corpus/$$name")},"; \
	  done; \
	  echo '};'; \
	} > $@.tmp
	@mv $@.tmp $@

test: build/calgary
	@wc -c $<
	@test "$$(wc -c < $<)" -lt 2000000 || { echo "Executable must be under 2 MB"; exit 1; }
	@set -e; dir=$$(mktemp -d); trap 'rm -rf "$$dir"' EXIT; \
	  cp $< "$$dir/"; \
	  (cd "$$dir" && ./calgary); \
	  for name in $(names); do cmp "corpus/$$name" "$$dir/$$name"; done; \
	  cd "$$dir"; \
	  test "$$(cat $(names) | shasum -a 256)" = "$(sha256)  -"; \
	  echo "All 14 files match."
