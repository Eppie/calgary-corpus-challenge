names := bib book1 book2 geo news obj1 obj2 paper1 paper2 pic progc progl progp trans
inputs := $(addprefix corpus/,$(names))
sha256 := 3a1586fb28c0d9b767e561b604092ce73336cd3eedc5df0f29c9db1a63f0f124

.PHONY: all test
all: build/calgary

build/calgary: extract.cpp build/corpus.inc
	$(CXX) -std=c++17 -Os -Wall -Wextra -Ibuild $< -o $@

build/corpus.inc: $(inputs) Makefile
	@mkdir -p build
	@set -e; { \
	  for name in $(names); do \
	    echo "static const unsigned char $$name[] = {"; \
	    xxd -i < "corpus/$$name"; \
	    echo '};'; \
	  done; \
	  echo 'static const File files[] = {'; \
	  for name in $(names); do \
	    echo "{\"$$name\", $$name, sizeof($$name)},"; \
	  done; \
	  echo '};'; \
	} > $@.tmp
	@mv $@.tmp $@

test: build/calgary
	@set -e; dir=$$(mktemp -d); trap 'rm -rf "$$dir"' EXIT; \
	  cp $< "$$dir/"; \
	  (cd "$$dir" && ./calgary); \
	  for name in $(names); do cmp "corpus/$$name" "$$dir/$$name"; done; \
	  cd "$$dir"; \
	  test "$$(cat $(names) | shasum -a 256)" = "$(sha256)  -"; \
	  echo "All 14 files match."
	@wc -c build/calgary
