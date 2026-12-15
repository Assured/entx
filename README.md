# entx — ENT Extended

`entx` analyzes randomness and compressibility in files or byte streams.
It is based on John Walker's [Fourmilab ENT](https://www.fourmilab.ch/random/).
Joachim Strömbergson at Assured made the changes for this fork.
Original entx code contributions are available under
[BSD 2-Clause](LICENSE.md#bsd-2-clause-license). Fourmilab ENT is under
CC BY-SA 4.0. See [LICENSE.md](LICENSE.md) for attribution and the
terms for distributing the adapted work.

## Build

Run `make` to build `build/entx`. The command-line program needs zlib and
libbzip2 development headers and libraries. On Ubuntu, install
`zlib1g-dev` and `libbz2-dev`. On macOS, they are provided by the system
SDK.

Run `./build/entx --help` or `./build/entx -h` for options. Pass a file
path or omit it to read from stdin. The report starts with the program
name, input filename (without its path) or `stdin`, and the number of
input bytes, even in bit mode. CSV begins with type 8 and type 9
records and includes the absolute path and filename, or `stdin`.

## Verify the binary checksum

Run `make verify-checksum` to compare `build/entx` with the recorded
SHA-256 in `entx.sha256`. Run `make -B generate-checksum` to rebuild
and deliberately update the recorded checksum. Binary checksums can
differ across platforms, toolchains, and build flags.

## Build the C library

Run `make library` to build `build/libentx.a`. Include `randtest.h`
from `src/` and link the archive followed by the math library. For example,
compile a caller with `cc -std=c99 -Isrc example.c build/libentx.a -lm`.

Call `rt_init`, feed bytes with `rt_add`, and retrieve the statistics
with `rt_end`. The current API keeps one analysis in progress at a time.
The `entx` command links the same archive and provides file and stdin
handling.

## Run the regression tests

Run both suites with `make check`, or run either one on its own.

- `make check-numeric` builds and runs `build/check-numeric` from
  [tools/check-numeric.c](tools/check-numeric.c). The test program links
  directly against `libentx.a`, feeds fixed byte sequences through the C
  API, and compares entropy, chi-square, mean, Monte Carlo π, and serial
  correlation with known values using a tolerance for each measure. It
  checks that unavailable values are returned as `NaN` and reports how
  many cases passed.
- `make check-cli` runs [tools/check-cli.sh](tools/check-cli.sh) against
  `build/entx`. It checks text and CSV layout, decimal precision,
  unavailable values, and diagnostics for short input from a file or stdin.

## Generate reference data

Use Python 3 and Make to generate a deterministic corpus for entx,
PractRand, and Dieharder, then run entx against the full corpus:

```sh
make generate-testdata
make check-testdata
```

By default, the corpus is stored in `build/testdata/`. The second
command builds entx and generates the corpus if needed. It verifies
each input against the manifest and writes
`build/testdata-report/report.md` with expected and observed results
and links to each case's CSV and stderr in `build/testdata-report/results/`.
It reports exact checks as
PASS or FAIL and records compression measurements without a pass
threshold. Any failed check makes the target return an error.

`TESTDATA_DIR` and `TESTDATA_REPORT_DIR` override the default directories.
`make clean` removes the generated corpus and reports in the default
build directories. Output in custom locations is managed separately.

The corpus includes general cases such as `zeros.bin`, `byte-ramp.bin`,
`fixed-high-bit.bin`, `repeated-block.bin`, and `reference.bin`. It also
includes files named for the measure they target, covering entropy,
chi-square, mean, serial correlation, bit balance, byte runs, zlib,
bzip2, Monte Carlo π, and short-input handling.

See [Reference test cases](docs/reference-testdata.md) for the construction
and expected result of every file.

Read `manifest.json` in the output directory for each file’s size,
SHA-256, construction, and primary expected result. The manifest
distinguishes exact reference values from expected tendencies and
identifies files that intentionally share the same bytes. Each file
can be passed unchanged to the entire test suite.

Scalable cases use 1 MiB by default. To generate a different size,
invoke `python3 tools/generate-testdata.py --size 8192 PATH` and point
`TESTDATA_DIR` at that directory. The size must be a multiple of
4,096 bytes. Fixed boundary and reference-value cases keep their
documented sizes. The generator preserves existing files. Use a fresh
directory to generate another corpus.

## Description

**entx** performs a variety of tests on the stream of bytes in its input
file (or standard input if no input file is specified) and produces
output as follows on the standard output stream:

    Entropy = 7.980627 bits per character.

    Chi square distribution for 51768 samples is 1542.26, and randomly
    would exceed this value less than 0.01 percent of the times.

    Arithmetic mean value of data bytes is 125.93 (127.5 = random).
    Monte Carlo value for Pi is 3.169834647 (error 0.90 percent).
    Serial correlation coefficient is 0.004249 (totally uncorrelated = 0.0).

Fewer than six input bytes is an insufficient-input error for the Monte
Carlo estimate. The program prints an `Input too short` error message to
stderr with the number of bytes read. It still reports any available
statistics and exits successfully if the input was read successfully.
Empty input produces no statistics.

Serial correlation needs at least two samples with nonzero variance.
The chi-square statistic is computed for any nonempty input, while
the probability is reported only when the expected count is at least
five per bin. CSV uses `NA` for unavailable values.

The values calculated are as follows:

#### Entropy
Entropy measures the distribution of byte values, or bit values with
`-b`, in bits per sample. The report uses that distribution to estimate
a compressed size as **sample count × entropy ÷ 8** bytes. This
estimate uses symbol frequencies and ignores their order and the
compression format's overhead.

#### Compressibility

By default, `entx FILE` reports the histogram estimate next to entropy.
Use `--zlib` to measure a complete zlib stream (DEFLATE, default level)
or `--bzip2` to measure a bzip2 stream (BWT, 900 kB blocks). Use both
flags to compare both methods:

```sh
entx --zlib --bzip2 FILE
```

Either option can make the analysis take substantially longer,
especially for large inputs. Each selected compressor receives the
original bytes, including in bit mode. Only its output length is retained.

The text report shows a table with input size, estimated or measured output size, and
signed changes in bytes and percent relative to the input. Positive
changes mean that the output grew. The compression ratio is output
bytes divided by input bytes. A ratio below 1 means the output shrank.
Estimated byte counts are shown to two decimal places. The ratio and
percentage use the unrounded estimate.
For an empty input the measured streams still have a size, while
percent change and compression ratio are unavailable.

CSV writes a type 4 header and a type 5 histogram estimate after the
main statistics record. Each selected compressor adds a type 5 record.

```text
4,Method,Kind,Input-bytes,Output-bytes,Change-bytes,Change-percent,Compression-ratio
5,byte histogram,estimated,5,1.45,-3.55,-70.975899,0.290241
5,zlib (DEFLATE),measured,5,13,+8,160.000000,2.600000
5,bzip2 (BWT),measured,5,40,+35,700.000000,8.000000
```

#### Bit balance by position

The report shows the number and percentage of ones at each bit position
in the original bytes. Bit 0 is the least significant bit. The z-score
is `(ones - zeros) / sqrt(input bytes)` and measures the deviation from
50% in standard deviations under an independent, fair-bit model. For
empty input the percentage and z-score are `NA`.

The same per-position report is available in both byte and bit mode.
CSV uses a type 6 header and eight type 7 records after the
compressibility records.

#### Byte run lengths

A byte run is a contiguous sequence of identical input bytes. The
report lists up to five distinct run lengths in descending order by
default. Use `--runs N` to set a different limit, for example
`entx --runs 10 FILE`. Each row shows how often that length occurred. A length that occurs once also
has a byte value and a zero-based starting offset. The measure uses
raw bytes in both byte and bit mode. CSV writes a type 10 header and
type 11 result records. For empty input, CSV reports a count of zero
and `NA` for the other fields.

#### Chi-square Test
The chi-square test is the most commonly used test for the randomness
of data, and is extremely sensitive to errors in pseudorandom sequence
generators. The chi-square distribution is calculated for the stream of
bytes in the file and expressed as an absolute number and a percentage
which indicates how frequently a truly random sequence would exceed the
value calculated. We interpret the percentage as the degree to which
the sequence tested is suspected of being non-random. If the percentage
is greater than 99% or less than 1%, the sequence is almost certainly
not random. If the percentage is between 99% and 95% or between 1% and
5%, the sequence is suspect. Percentages between 90% and 95% and 5% and
10% indicate the sequence is “almost suspect”. Note that our JPEG file,
while very dense in information, is far from random as revealed by the
chi-square test.

Applying this test to the output of various pseudorandom sequence
generators is interesting. The low-order 8 bits returned by the
standard Unix `rand()` function, for example, yields:

    Chi square distribution for 500000 samples is 0.01, and randomly
    would exceed this value more than 99.99 percent of the times.

While an improved generator \[Park & Miller\] reports:

    Chi square distribution for 500000 samples is 212.53, and randomly
    would exceed this value 97.53 percent of the times.

Thus, the standard Unix generator (or at least the low-order bytes it
returns) is unacceptably non-random, while the improved generator is
much better but still sufficiently non-random to cause concern for
demanding applications. Contrast both of these software generators with
the chi-square result of a genuine random sequence created by timing
radioactive decay events.

    Chi square distribution for 500000 samples is 249.51, and randomly
    would exceed this value 40.98 percent of the times.

See \[Knuth, pp. 35–40\] for more information on the chi-square test.

#### Arithmetic Mean
This is simply the result of summing the all the bytes (bits if the 
`-b` option is specified) in the file and dividing by the file length. 
If the data are close to random, this should be about 127.5 (0.5 for 
`-b` option output). If the mean departs from this value, the values 
are consistently high or low.

#### Monte Carlo Value for Pi
Each successive sequence of six bytes is used as 24 bit X and Y 
co-ordinates within a square.  If the distance of the 
randomly-generated point is less than the radius of a circle inscribed 
within the square, the six-byte sequence is considered a “hit”.  The 
percentage of hits can be used to calculate the value of π.  For very 
large streams (this approximation converges very slowly), the value 
will approach the correct value of π if the sequence is close to 
random.  A 500000 byte file created by radioactive decay yielded:

    Monte Carlo value for Pi is 3.143580574 (error 0.06 percent).

#### Serial Correlation Coefficient
This quantity measures the extent to which each byte in the file 
depends upon the previous byte. For random sequences, this value (which 
can be positive or negative) will, of course, be close to zero.  A 
non-random byte stream such as a C program will yield a serial 
correlation coefficient on the order of 0.5.  Wildly predictable data 
such as uncompressed bitmaps will exhibit serial correlation 
coefficients approaching 1.  See [Knuth, pp. 64–65] for more details.

## License

This software is licensed under the Creative Commons
Attribution-ShareAlike license.  Please see [LICENSE.md](LICENSE.md) in
this repository for details.

## References

[Hamming]
Hamming, Richard W.  *Coding and Information Theory*. Englewood Cliffs 
NJ: Prentice-Hall, 1980.  ISBN 978-0-13-139139-0.

[Knuth]
Knuth, Donald E.  *The Art of Computer Programming, Volume 2 / 
Seminumerical Algorithms*.  Reading MA: Addison-Wesley, 1969. ISBN 
978-0-201-89684-8.

[Lempel & Ziv]
Ziv J. and A. Lempel.  “A Universal Algorithm for Sequential Data 
Compression”. IEEE Transactions on Information Theory 23, 3, pp. 
337–343.

[Park & Miller]
Park, Stephen K. and Keith W. Miller.  “Random Number Generators: Good 
Ones Are Hard to Find”. Communications of the ACM, October 1988, p. 
1192.

*[Introduction to Probability and
Statistics](https://www.fourmilab.ch/rpkp/experiments/statistics.html)*
at Fourmilab
