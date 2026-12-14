
#   Unix make file for random test program

VERSION = 1.4

CC = gcc
CFLAGS = -O3 -std=c99 -Wall -Wextra -Wpedantic
CPPFLAGS += -D_XOPEN_SOURCE=700 -DVERSION=\"$(VERSION)\"

BUILD_DIR = build
PROGRAM = $(BUILD_DIR)/ent
LIBRARY = $(BUILD_DIR)/libentx.a
NUMERIC_TEST = $(BUILD_DIR)/check-numeric
LIBRARY_OBJECT_NAMES = randtest.o chisq.o
OBJECT_NAMES = ent.o compression.o $(LIBRARY_OBJECT_NAMES)
OBJECTS = $(addprefix $(BUILD_DIR)/,$(OBJECT_NAMES))
SOURCES = $(addprefix src/,$(OBJECT_NAMES:.o=.c))

CLANG_FORMAT ?= clang-format
CLANG_TIDY ?= clang-tidy
CPPCHECK ?= cppcheck

.PHONY: ent
ent: $(PROGRAM)

.PHONY: library
library: $(LIBRARY)

$(LIBRARY): $(addprefix $(BUILD_DIR)/,$(LIBRARY_OBJECT_NAMES))
	$(AR) rcs $@ $^

$(PROGRAM): $(BUILD_DIR)/ent.o $(BUILD_DIR)/compression.o $(LIBRARY)
	cd $(BUILD_DIR) && $(CC) $(CFLAGS) ent.o compression.o libentx.a -o ent -lm -lz -lbz2

$(BUILD_DIR)/%.o: src/%.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $<

$(BUILD_DIR):
	mkdir -p $@

$(BUILD_DIR)/ent.o $(addprefix $(BUILD_DIR)/,$(LIBRARY_OBJECT_NAMES)): src/randtest.h
$(BUILD_DIR)/ent.o $(BUILD_DIR)/compression.o: src/compression.h

DISTFILES = Makefile ent.sha256 src/ent.c src/ent.html src/entest.mas \
		src/randtest.c src/randtest.h src/compression.c src/compression.h \
		tools/check-cli.sh tools/check-numeric.c \
		src/chisq.c src/figures

DISTNAME = ent-$(VERSION)

dist:
	rm -rf $(DISTNAME)
	mkdir -p $(DISTNAME)/src $(DISTNAME)/tools
	cp -pr $(filter-out src/% tools/%,$(DISTFILES)) $(DISTNAME)
	cp -pr $(filter src/%,$(DISTFILES)) $(DISTNAME)/src
	cp -pr $(filter tools/%,$(DISTFILES)) $(DISTNAME)/tools
	tar cfvz $(DISTNAME).tar.gz $(DISTNAME)
	rm -rf $(DISTNAME)

zip:
	rm -f random.zip
	zip -pr random.zip $(DISTFILES)

TESTFILE = src/figures/entitle.png

.PHONY: dist zip check check-numeric check-cli verify-checksum lint lint-clang-tidy lint-cppcheck format clean help

help:
	@printf '%s\n' \
		'make                 Build build/ent (default)' \
		'make ent             Build build/ent and its static library' \
		'make library         Build build/libentx.a' \
		'make check           Run numeric and CLI tests' \
		'make check-numeric   Test the library statistics' \
		'make check-cli       Test the command-line output' \
		'make verify-checksum Compare build/ent with the baseline SHA-256' \
		'make format          Format C sources and headers' \
		'make lint            Run clang-tidy and cppcheck' \
		'make lint-clang-tidy Run Clang static analysis and bug-prone checks' \
		'make lint-cppcheck   Run cppcheck on the C sources' \
		'make dist            Create the source tar.gz archive' \
		'make zip             Create the random.zip source archive' \
		'make clean           Remove generated files and the empty build directory' \
		'make help            List available targets'

verify-checksum: $(PROGRAM)
	@cd $(BUILD_DIR) && if command -v sha256sum >/dev/null 2>&1; then \
		sha256sum -c ../ent.sha256; \
	else \
		shasum -a 256 -c ../ent.sha256; \
	fi

$(NUMERIC_TEST): tools/check-numeric.c src/randtest.h $(LIBRARY)
	$(CC) $(CFLAGS) $(CPPFLAGS) -Isrc $< $(LIBRARY) -o $@ -lm

check: check-numeric check-cli
	@echo 'All tests passed.'

check-numeric: $(NUMERIC_TEST)
	./$(NUMERIC_TEST)

check-cli: $(PROGRAM)
	@sh tools/check-cli.sh ./$(PROGRAM) $(TESTFILE) src/entest.mas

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
		$(BUILD_DIR)/iso8859.o iso8859.o src/iso8859.o \
		$(DISTNAME) $(DISTNAME).tar.gz random.zip
	@rmdir "$(BUILD_DIR)" 2>/dev/null || true

