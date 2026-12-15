
#   Unix make file for random test program

VERSION = 0.1.0

CC = gcc
CFLAGS = -O3 -std=c99 -Wall -Wextra -Wpedantic
CPPFLAGS += -D_XOPEN_SOURCE=700

BUILD_DIR = build
PROGRAM = $(BUILD_DIR)/entx
LIBRARY = $(BUILD_DIR)/libentx.a
NUMERIC_TEST = $(BUILD_DIR)/check-numeric
LIBRARY_OBJECT_NAMES = randtest.o chisq.o
OBJECT_NAMES = ent.o compression.o byte_image.o $(LIBRARY_OBJECT_NAMES)
OBJECTS = $(addprefix $(BUILD_DIR)/,$(OBJECT_NAMES))
SOURCES = $(addprefix src/,$(OBJECT_NAMES:.o=.c))

CLANG_FORMAT ?= clang-format
CLANG_TIDY ?= clang-tidy
CPPCHECK ?= cppcheck
SHA256 = $(shell if command -v sha256sum >/dev/null 2>&1; then echo sha256sum; else echo 'shasum -a 256'; fi)
PYTHON ?= python3
TESTDATA_DIR ?= $(BUILD_DIR)/testdata
TESTDATA_REPORT_DIR ?= $(BUILD_DIR)/testdata-report

.PHONY: entx
entx: $(PROGRAM)

.PHONY: library
library: $(LIBRARY)

$(LIBRARY): $(addprefix $(BUILD_DIR)/,$(LIBRARY_OBJECT_NAMES))
	$(AR) rcs $@ $^

$(PROGRAM): $(addprefix $(BUILD_DIR)/,ent.o compression.o byte_image.o) $(LIBRARY)
	cd $(BUILD_DIR) && $(CC) $(CFLAGS) ent.o compression.o byte_image.o libentx.a -o entx -lm -lz -lbz2

$(BUILD_DIR)/%.o: src/%.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $<

$(BUILD_DIR):
	mkdir -p $@

$(BUILD_DIR)/ent.o $(addprefix $(BUILD_DIR)/,$(LIBRARY_OBJECT_NAMES)): src/randtest.h
$(BUILD_DIR)/ent.o $(BUILD_DIR)/compression.o: src/compression.h

$(BUILD_DIR)/ent.o $(BUILD_DIR)/byte_image.o: src/byte_image.h

DISTFILES = Makefile LICENSE.md README.md entx.sha256 src/ent.c src/ent.html src/entest.mas \
		src/randtest.c src/randtest.h src/compression.c src/compression.h \
		src/byte_image.c src/byte_image.h \
		tools/check-cli.sh tools/check-numeric.c tools/generate-testdata.py \
		tools/check-testdata.py docs/reference-testdata.md docs/repeated-block.png \
		src/chisq.c src/figures

DISTNAME = entx-$(VERSION)

dist:
	rm -rf $(DISTNAME)
	mkdir -p $(DISTNAME)/src $(DISTNAME)/tools $(DISTNAME)/docs
	cp -pr $(filter-out src/% tools/% docs/%,$(DISTFILES)) $(DISTNAME)
	cp -pr $(filter src/%,$(DISTFILES)) $(DISTNAME)/src
	cp -pr $(filter tools/%,$(DISTFILES)) $(DISTNAME)/tools
	cp -pr $(filter docs/%,$(DISTFILES)) $(DISTNAME)/docs
	tar cfvz $(DISTNAME).tar.gz $(DISTNAME)
	rm -rf $(DISTNAME)

zip:
	rm -f $(DISTNAME).zip
	zip -pr $(DISTNAME).zip $(DISTFILES)

TESTFILE = src/figures/entitle.png

.PHONY: dist zip check check-numeric check-cli generate-testdata check-testdata generate-checksum verify-checksum lint lint-clang-tidy lint-cppcheck format clean help

help:
	@printf '%s\n' \
		'make                 Build build/entx (default)' \
		'make entx            Build build/entx and its static library' \
		'make library         Build build/libentx.a' \
		'make check           Run numeric and CLI tests' \
		'make check-numeric   Test the library statistics' \
		'make check-cli       Test the command-line output' \
		'make generate-testdata Generate the reference corpus if needed' \
		'make check-testdata  Run entx on the corpus and save a Markdown report' \
		'make generate-checksum Write the SHA-256 of build/entx to entx.sha256' \
		'make verify-checksum   Compare build/entx with entx.sha256' \
		'make format          Format C sources and headers' \
		'make lint            Run clang-tidy and cppcheck' \
		'make lint-clang-tidy Run Clang static analysis and bug-prone checks' \
		'make lint-cppcheck   Run cppcheck on the C sources' \
		'make dist            Create the source tar.gz archive' \
		'make zip             Create the source zip archive' \
		'make clean           Remove build files, reference data, and reports' \
		'make help            List available targets'

generate-checksum: $(PROGRAM)
	@checksum=$$(cd "$(BUILD_DIR)" && $(SHA256) "$(notdir $(PROGRAM))") && \
		printf '%s\n' "$$checksum" > entx.sha256

verify-checksum: $(PROGRAM)
	@cd "$(BUILD_DIR)" && $(SHA256) -c "$(CURDIR)/entx.sha256"

$(NUMERIC_TEST): tools/check-numeric.c src/randtest.h $(LIBRARY)
	$(CC) $(CFLAGS) $(CPPFLAGS) -Isrc $< $(LIBRARY) -o $@ -lm

check: check-numeric check-cli
	@echo 'All tests passed.'

check-numeric: $(NUMERIC_TEST)
	./$(NUMERIC_TEST)

check-cli: $(PROGRAM)
	@sh tools/check-cli.sh ./$(PROGRAM) $(TESTFILE) src/entest.mas

generate-testdata:
	@if test -f "$(TESTDATA_DIR)/manifest.json"; then \
		printf '%s\n' "Using existing reference data in $(TESTDATA_DIR)"; \
	else \
		$(PYTHON) tools/generate-testdata.py "$(TESTDATA_DIR)"; \
	fi

check-testdata: $(PROGRAM) generate-testdata
	$(PYTHON) tools/check-testdata.py "$(PROGRAM)" "$(TESTDATA_DIR)" "$(TESTDATA_REPORT_DIR)"

format:
	$(CLANG_FORMAT) -i $(SOURCES) $(wildcard src/*.h) tools/check-numeric.c

lint:
	$(MAKE) -k lint-clang-tidy lint-cppcheck

lint-clang-tidy:
	$(CLANG_TIDY) --quiet --checks='-*,clang-analyzer-*,bugprone-assignment-in-if-condition,bugprone-macro-parentheses,bugprone-sizeof-expression' --warnings-as-errors='*' \
		$(SOURCES) -- $(CFLAGS) $(CPPFLAGS)

lint-cppcheck:
	$(CPPCHECK) --std=c99 --enable=warning,performance,portability --error-exitcode=1 \
		$(CPPFLAGS) $(SOURCES)

clean:
	rm -f $(OBJECTS) $(LIBRARY) $(PROGRAM) $(NUMERIC_TEST) $(BUILD_DIR)/entest.bak \
		$(OBJECT_NAMES) ent $(addprefix src/,$(OBJECT_NAMES)) src/ent \
		$(DISTNAME) $(DISTNAME).tar.gz $(DISTNAME).zip random.zip $(BUILD_DIR)/ent
	rm -rf "$(BUILD_DIR)/testdata" "$(BUILD_DIR)/testdata-report"
	@rmdir "$(BUILD_DIR)" 2>/dev/null || true

