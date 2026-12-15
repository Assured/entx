/*
        ENT  --  Entropy calculation and analysis of putative
                 random sequences.

        Designed and implemented by John "Random" Walker in May 1985.

        Multiple analyses of random sequences added in December 1985.

        Bit stream analysis added in September 1997.

        Terse mode output, getopt() command line processing,
        optional stdin input, and HTML documentation added in
        October 1998.

        Documentation for the -t (terse output) option added
        in July 2006.

        Replaced table look-up for chi square to probability
        conversion with algorithmic computation in January 2008.

        For additional information and the latest version,
        see https://www.fourmilab.ch/random/

*/

#include <stdbool.h>
#include <stdint.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>
#include <math.h>
#include <unistd.h>
#include <getopt.h>

#include "byte_image.h"
#include "compression.h"
#include "randtest.h"

#ifdef M_PI
#define PI M_PI
#else
#define PI 3.14159265358979323846
#endif

/*  HELP  --  Print information on how to call  */

static void help(void) {
    puts("entx -- Analyze randomness and compressibility");
    puts("\nUsage: entx [options] [input-file]");
    puts("\nOptions:");
    printf("  %-12s  %s\n", "-b", "Treat input as a stream of bits.");
    printf("  %-12s  %s\n", "-c", "Print occurrence counts.");
    printf("  %-12s  %s\n", "-t", "Report results in CSV format.");
    printf("  %-12s  %s\n", "--markdown", "Report results in Markdown.");
    printf("  %-12s  %s\n", "--image FILE",
           "Write a grayscale PNG of up to the first 65536 input bytes.");
    printf("  %-12s  %s\n", "", "256 pixels wide, padded with black.");
    printf("  %-12s  %s\n", "--zlib",
           "Measure compressibility with zlib (DEFLATE).");
    printf("  %-12s  %s\n", "--bzip2",
           "Measure compressibility with bzip2 (BWT).");
    printf("  %-12s  %s\n", "--runs N",
           "Show the N longest distinct byte run lengths (default: 5).");
    printf("  %-12s  %s\n", "-h, --help", "Show this help (also -u).");
    puts(
        "\nCompression measurements report size ratios without writing files.");
    puts("\nBased on Fourmilab ENT by John Walker.");
    puts("entx changes by Joachim Strömbergson at Assured.");
    puts("Licenses and attribution: see LICENSE.md.");
}

// Append a numeric CSV field or the explicit marker for an unavailable result.
static void print_csv_measure(double value) {
    if (isnan(value)) {
        printf(",NA");
    } else {
        printf(",%f", value);
    }
}

enum { DEFAULT_RUN_LENGTH_LIMIT = 5 };

struct run_length {
    uint64_t length;
    uint64_t count;
    uint64_t offset;
    uint8_t byte;
};

struct byte_runs {
    struct run_length *longest;
    size_t limit;
    size_t used;
    uint64_t current_length;
    uint64_t current_offset;
    uint8_t current_byte;
};

// Count a completed run if its length belongs among the largest seen so far.
static void finish_byte_run(struct byte_runs *runs) {
    if (runs->current_length == 0) {
        return;
    }

    size_t position = 0;
    while (position < runs->limit && position < runs->used &&
           runs->longest[position].length > runs->current_length) {
        position++;
    }
    if (position == runs->limit) {
        return;
    }
    if (position < runs->used &&
        runs->longest[position].length == runs->current_length) {
        runs->longest[position].count++;
        return;
    }

    if (runs->used < runs->limit) {
        runs->used++;
    }
    for (size_t i = runs->used - 1; i > position; i--) {
        runs->longest[i] = runs->longest[i - 1];
    }
    runs->longest[position] = (struct run_length){
        .length = runs->current_length,
        .count = 1,
        .offset = runs->current_offset,
        .byte = runs->current_byte,
    };
}

// Finish the preceding run when the byte value changes.
static void update_byte_runs(struct byte_runs *runs, uint8_t byte,
                             uint64_t offset) {
    if (runs->current_byte == byte) {
        runs->current_length++;
    } else {
        finish_byte_run(runs);
        runs->current_byte = byte;
        runs->current_length = 1;
        runs->current_offset = offset;
    }
}

// Report each retained length and identify runs that occur only once.
static void print_byte_runs(const struct byte_runs *runs, bool terse) {
    if (terse) {
        puts("10,Run-length,Count,Byte-value,Start-offset");
        if (runs->used == 0) {
            puts("11,NA,0,NA,NA");
        }
    } else {
        puts("\nLongest byte runs");
        if (runs->used == 0) {
            puts("  Unavailable (no bytes).");
        } else {
            printf("  %14s %20s %6s %20s\n", "Length (bytes)", "Count", "Byte",
                   "Start offset");
        }
    }

    for (size_t i = 0; i < runs->used; i++) {
        const struct run_length *entry = &runs->longest[i];
        if (terse) {
            printf("11,%" PRIu64 ",%" PRIu64, entry->length, entry->count);
            if (entry->count == 1) {
                printf(",%u,%" PRIu64 "\n", (unsigned int)entry->byte,
                       entry->offset);
            } else {
                puts(",NA,NA");
            }
        } else {
            printf("  %14" PRIu64 " %20" PRIu64, entry->length, entry->count);
            if (entry->count == 1) {
                printf("   0x%02X %20" PRIu64 "\n", (unsigned int)entry->byte,
                       entry->offset);
            } else {
                printf(" %6s %20s\n", "—", "—");
            }
        }
    }
}

// Read each byte once, feeding the histogram, run counter, statistics, and selected compressors.
static bool read_input(FILE *fp, bool binary, uint64_t *totalc,
                       uint64_t ccount[256], struct byte_runs *runs,
                       struct compression *compression,
                       struct byte_image *image) {
    uint8_t input[8192];
    const uint8_t samples_per_byte = binary ? 8 : 1;
    for (;;) {
        const size_t length = fread(input, 1, sizeof input, fp);
        if (length < sizeof input && ferror(fp)) {
            perror("Unable to read input");
            return false;
        }
        if (length == 0) {
            return true;
        }
        if (length > (UINT64_MAX - *totalc) / samples_per_byte) {
            fprintf(stderr, "Input exceeds the sample counter range.\n");
            return false;
        }
        const uint64_t bytes_before = *totalc / samples_per_byte;
        *totalc += length * samples_per_byte;
        for (size_t offset = 0; offset < length; offset++) {
            const size_t index = input[offset];
            if (index >= 256) {
                fprintf(stderr, "Input value outside byte histogram.\n");
                return false;
            }
            ccount[index]++;
            update_byte_runs(runs, input[offset], bytes_before + offset);
        }
        rt_add(input, length);
        if (image != NULL) {
            byte_image_add(image, input, length);
        }
        if (compression != NULL &&
            !compression_update(compression, input, length)) {
            fprintf(stderr, "Unable to compress input.\n");
            return false;
        }
        if (length < sizeof input) {
            return true;
        }
    }
}

// Print a signed size change and the output-to-input size ratio.
static void print_compression_rates(double percent, double ratio) {
    if (isnan(percent)) {
        printf(" %15s %12s\n", "NA", "NA");
    } else {
        printf(" %+15.6f %12.6f\n", percent, ratio);
    }
}

// Print exact measured byte counts and a signed change relative to the input.
static void print_measured_compression(const char *method, uint64_t input_bytes,
                                       uint64_t output_bytes, bool terse) {
    const bool grew = output_bytes >= input_bytes;
    const uint64_t change =
        grew ? output_bytes - input_bytes : input_bytes - output_bytes;
    const char sign = grew ? '+' : '-';
    const double ratio =
        input_bytes == 0 ? NAN : (double)output_bytes / input_bytes;
    const double percent =
        input_bytes == 0
            ? NAN
            : (grew ? 100.0 : -100.0) * ((double)change / input_bytes);

    if (terse) {
        printf("5,%s,measured,%" PRIu64 ",%" PRIu64 ",%c%" PRIu64, method,
               input_bytes, output_bytes, sign, change);
        print_csv_measure(percent);
        print_csv_measure(ratio);
        putchar('\n');
    } else {
        char delta[22];
        snprintf(delta, sizeof delta, "%c%" PRIu64, sign, change);
        printf("  %-26s %20" PRIu64 " %20s", method, output_bytes, delta);
        print_compression_rates(percent, ratio);
    }
}

// Report the histogram estimate and the two complete stream measurements.
static void print_compression(uint64_t input_bytes, double entropy, bool binary,
                              const struct compression *state, bool terse) {
    const char *method = binary ? "bit histogram" : "byte histogram";
    const double fraction = entropy / (binary ? 1.0 : 8.0);
    const double estimated_bytes = (double)input_bytes * fraction;
    const double change_percent = (fraction - 1.0) * 100.0;
    const double change_bytes = (double)input_bytes * (fraction - 1.0);

    if (terse) {
        puts("4,Method,Kind,Input-bytes,Output-bytes,Change-bytes,Change-"
             "percent,Compression-ratio");
        printf("5,%s,estimated,%" PRIu64, method, input_bytes);
        if (isnan(estimated_bytes)) {
            printf(",NA,NA");
        } else {
            printf(",%.2f,%+.2f", estimated_bytes, change_bytes);
        }
        print_csv_measure(change_percent);
        print_csv_measure(fraction);
        putchar('\n');
    } else {
        printf("\nCompressibility (%" PRIu64 " input bytes)\n", input_bytes);
        printf("  %-26s %20s %20s %15s %12s\n", "Method", "Output (bytes)",
               "Change (bytes)", "Change (%)", "Ratio");
        const char *label =
            binary ? "Bit histogram estimate" : "Byte histogram estimate";
        if (isnan(entropy)) {
            printf("  %-26s %20s %20s %15s %12s\n", label, "NA", "NA", "NA",
                   "NA");
        } else {
            printf("  %-26s %20.2f %+20.2f %+15.4g %12.4f\n", label,
                   estimated_bytes, change_bytes, change_percent, fraction);
        }
    }

    if (state != NULL) {
        if (state->zlib_enabled) {
            print_measured_compression("zlib (DEFLATE)", input_bytes,
                                       state->zlib_bytes, terse);
        }
        if (state->bzip2_enabled) {
            print_measured_compression("bzip2 (BWT)", input_bytes,
                                       state->bzip2_bytes, terse);
        }
    }
}

enum { BIT_POSITIONS = 8 };

// Count ones at each bit position from the raw-byte histogram.
static void count_bits(const uint64_t byte_counts[256],
                       uint64_t ones[BIT_POSITIONS]) {
    for (size_t value = 0; value < 256; value++) {
        for (size_t bit = 0; bit < BIT_POSITIONS; bit++) {
            if ((value & (1U << bit)) != 0) {
                ones[bit] += byte_counts[value];
            }
        }
    }
}

// Report bit frequencies and standardized deviations from a fair bit source.
static void print_bit_balance(const uint64_t ones[BIT_POSITIONS],
                              uint64_t bytes_read, bool terse) {
    if (terse) {
        puts("6,Bit,Input-bytes,Ones,Ones-percent,Z-score");
    } else {
        printf("\nBit balance by position (%" PRIu64
               " input bytes, bit 0 = LSB)\n",
               bytes_read);
        printf("  %3s %20s %10s %10s\n", "Bit", "Ones", "Ones (%)", "Z-score");
    }

    const double scale = sqrt((double)bytes_read);
    for (size_t bit = 0; bit < BIT_POSITIONS; bit++) {
        const uint64_t zeros = bytes_read - ones[bit];
        const double difference = ones[bit] >= zeros
                                      ? (double)(ones[bit] - zeros)
                                      : -(double)(zeros - ones[bit]);
        const double percent =
            bytes_read == 0 ? NAN : 100.0 * ((double)ones[bit] / bytes_read);
        const double z_score = bytes_read == 0 ? NAN : difference / scale;

        if (terse) {
            printf("7,%zu,%" PRIu64 ",%" PRIu64, bit, bytes_read, ones[bit]);
            print_csv_measure(percent);
            print_csv_measure(z_score);
            putchar('\n');
        } else if (bytes_read == 0) {
            printf("  %3zu %20" PRIu64 " %10s %10s\n", bit, ones[bit], "NA",
                   "NA");
        } else {
            printf("  %3zu %20" PRIu64 " %10.2f %+10.2f\n", bit, ones[bit],
                   percent, z_score);
        }
    }
}

// Identify the tool, input source, and number of actual input bytes.
static void print_report_header(const char *source, uint64_t bytes_read,
                                bool terse) {
    if (terse) {
        puts("8,Program,Input,Input-bytes");
        printf("9,entx,\"");
        for (const char *character = source; *character != '\0'; character++) {
            if (*character == '"') {
                putchar('"');
            }
            putchar((unsigned char)*character);
        }
        printf("\",%" PRIu64 "\n", bytes_read);
    } else {
        const char *separator = strrchr(source, '/');
        const char *name = separator == NULL ? source : separator + 1;
        printf("entx report for %s (%" PRIu64 " %s)\n\n", name, bytes_read,
               bytes_read == 1 ? "byte" : "bytes");
    }
}

// Start a fenced text section with a single-line input name.
static void print_markdown_header(const char *source, uint64_t bytes_read) {
    const char *separator = strrchr(source, '/');
    const char *name = separator == NULL ? source : separator + 1;
    puts("# entx report\n");
    puts("```text");
    printf("Input: ");
    for (const char *character = name; *character != '\0'; character++) {
        const uint8_t byte = (uint8_t)*character;
        putchar(byte < 32 || byte == 127 ? '?' : byte);
    }
    printf("\nSize: %" PRIu64 " %s\n```\n",
           bytes_read, bytes_read == 1 ? "byte" : "bytes");
}

// Link the PNG using its supplied path, with Markdown URL delimiters escaped.
static void print_markdown_image(const char *path, uint64_t bytes_read) {
    const uint64_t capacity = BYTE_IMAGE_WIDTH * BYTE_IMAGE_ROWS;
    const uint64_t pixels = bytes_read < capacity ? bytes_read : capacity;
    puts("\n## Byte image\n");
    printf("![Grayscale byte image](");
    for (const char *character = path; *character != '\0'; character++) {
        const uint8_t byte = (uint8_t)*character;
        if ((byte >= 'a' && byte <= 'z') || (byte >= 'A' && byte <= 'Z') ||
            (byte >= '0' && byte <= '9') ||
            strchr("-._~/", byte) != NULL) {
            putchar(byte);
        } else {
            printf("%%%02X", (unsigned int)byte);
        }
    }
    printf(")\n\nFirst %" PRIu64 " of %" PRIu64
           " input bytes, %d pixels per row. Unused pixels are black.\n",
           pixels, bytes_read, BYTE_IMAGE_WIDTH);
}

// Parse the positive number of lengths and reject sizes that cannot be allocated.
static bool parse_run_limit(const char *argument, size_t *limit) {
    if (*argument == '\0' || argument[strspn(argument, "0123456789")] != '\0') {
        return false;
    }

    errno = 0;
    const uintmax_t value = strtoumax(argument, NULL, 10);
    if (errno == ERANGE || value == 0 ||
        value > SIZE_MAX / sizeof(struct run_length)) {
        return false;
    }

    *limit = (size_t)value;
    return true;
}

/*  Main program  */

int main(int argc, char *argv[]) {
    int opt;              // getopt returns an option character or -1.
    uint64_t ccount[256]; // Occurrences per raw byte value.
    uint64_t totalc = 0;  // Total bytes or bits counted.
    const char *samp;
    double montepi, scc, ent, mean, chisq;
    FILE *fp = stdin;
    const char *source = "stdin";
    bool counts = false; // Print character counts.
    bool binary = false; // Treat input as a bitstream.
    bool terse = false;  // Print CSV.
    bool markdown = false;
    const char *image_path = NULL;
    bool enable_zlib = false;
    bool enable_bzip2 = false;
    size_t run_limit = DEFAULT_RUN_LENGTH_LIMIT;
    enum { OPT_ZLIB = 256, OPT_BZIP2, OPT_RUNS, OPT_MARKDOWN, OPT_IMAGE };
    static const struct option options[] = {
        {"help", no_argument, NULL, 'h'},
        {"zlib", no_argument, NULL, OPT_ZLIB},
        {"bzip2", no_argument, NULL, OPT_BZIP2},
        {"runs", required_argument, NULL, OPT_RUNS},
        {"markdown", no_argument, NULL, OPT_MARKDOWN},
        {"image", required_argument, NULL, OPT_IMAGE},
        {0, 0, NULL, 0},
    };

    while ((opt = getopt_long(argc, argv, "bchtuv?BCTUV", options, NULL)) !=
           -1) {
        switch (opt) {
        case 'b':
        case 'B':
            binary = true;
            break;

        case 'c':
        case 'C':
            counts = true;
            break;

        case 't':
        case 'T':
            terse = true;
            break;

        case OPT_ZLIB:
            enable_zlib = true;
            break;

        case OPT_BZIP2:
            enable_bzip2 = true;
            break;

        case OPT_MARKDOWN:
            markdown = true;
            break;

        case OPT_IMAGE:
            image_path = optarg;
            break;

        case OPT_RUNS:
            if (!parse_run_limit(optarg, &run_limit)) {
                fprintf(stderr,
                        "--runs requires a positive integer in range.\n");
                return 2;
            }
            break;

        case '?':
            help();
            return optind > 0 && strcmp(argv[optind - 1], "-?") == 0 ? 0 : 2;

        case 'h':
        case 'u':
        case 'U':
        case 'v':
        case 'V':
            help();
            return 0;
        }
    }
    if (markdown && terse) {
        fprintf(stderr, "--markdown and -t cannot be used together.\n");
        return 2;
    }
    if (optind < argc) {
        if (optind != (argc - 1)) {
            printf("Duplicate file name.\n");
            help();
            return 2;
        }
        fp = fopen(argv[optind], "rb");
        if (fp == NULL) {
            printf("Cannot open file %s\n", argv[optind]);
            return 2;
        }
        source = argv[optind];
    }

    samp = binary ? "bit" : "byte";
    memset(ccount, 0, sizeof ccount);
    rt_init(binary);

    struct byte_runs runs = {
        .longest = calloc(run_limit, sizeof *runs.longest),
        .limit = run_limit,
    };
    if (runs.longest == NULL) {
        perror("Unable to allocate byte run table");
        fclose(fp);
        return 2;
    }

    struct compression compression = {0};
    const bool compress = enable_zlib || enable_bzip2;
    if (compress &&
        !compression_init(&compression, enable_zlib, enable_bzip2)) {
        fprintf(stderr, "Unable to initialize compression.\n");
        free(runs.longest);
        fclose(fp);
        return 2;
    }
    struct byte_image *image = NULL;
    if (image_path != NULL) {
        image = calloc(1, sizeof *image);
        if (image == NULL) {
            perror("Unable to allocate byte image");
            if (compress) {
                compression_destroy(&compression);
            }
            free(runs.longest);
            fclose(fp);
            return 2;
        }
    }
    const bool read_ok = read_input(fp, binary, &totalc, ccount, &runs,
                                    compress ? &compression : NULL, image);
    fclose(fp);
    if (compress) {
        const bool finished = read_ok && compression_finish(&compression);
        compression_destroy(&compression);
        if (read_ok && !finished) {
            fprintf(stderr, "Unable to finish compression.\n");
            free(image);
            free(runs.longest);
            return 2;
        }
    }
    bool image_ok = true;
    if (read_ok && image != NULL) {
        image_ok = byte_image_write(image, image_path);
        if (!image_ok) {
            perror(image_path);
        }
    }
    free(image);
    if (!read_ok || !image_ok) {
        free(runs.longest);
        return 2;
    }

    finish_byte_run(&runs);

    /* Complete calculation and return sequence metrics */

    rt_end(&ent, &chisq, &mean, &montepi, &scc);

    const uint64_t bytes_read = binary ? totalc / 8 : totalc;
    uint64_t ones[BIT_POSITIONS] = {0};
    count_bits(ccount, ones);
    if (binary) {
        uint64_t bit_ones = 0;
        for (size_t bit = 0; bit < BIT_POSITIONS; bit++) {
            bit_ones += ones[bit];
        }
        ccount[0] = totalc - bit_ones;
        ccount[1] = bit_ones;
    }

    if (isnan(montepi)) {
        fprintf(stderr,
                "Input too short: read %" PRIu64 " %s. "
                "The Monte Carlo estimate requires at least 6 bytes.\n",
                bytes_read, bytes_read == 1 ? "byte" : "bytes");
    }

    char *absolute_path = NULL;
    if (terse && optind < argc) {
        absolute_path = realpath(source, NULL);
        if (absolute_path == NULL) {
            perror("Unable to resolve input path");
            free(runs.longest);
            return 2;
        }
    }
    if (markdown) {
        print_markdown_header(source, bytes_read);
    } else {
        print_report_header(absolute_path == NULL ? source : absolute_path,
                            bytes_read, terse);
    }
    free(absolute_path);

    if (terse) {
        printf("0,File-%ss,Entropy,Chi-square,Mean,Monte-Carlo-Pi,Serial-"
               "Correlation\n",
               binary ? "bit" : "byte");
        printf("1,%" PRIu64, totalc);
        print_csv_measure(ent);
        print_csv_measure(chisq);
        print_csv_measure(mean);
        print_csv_measure(montepi);
        print_csv_measure(scc);
        putchar('\n');
        print_compression(bytes_read, ent, binary,
                          compress ? &compression : NULL, terse);
        print_bit_balance(ones, bytes_read, terse);
        print_byte_runs(&runs, terse);
    }

    /* Print bin counts if requested */

    if (counts) {
        if (markdown) {
            puts("\n## Occurrence counts\n\n```text");
        }
        if (terse) {
            printf("2,Value,Occurrences,Fraction\n");
        } else {
            printf("Value Occurrences Fraction\n");
        }
        for (size_t i = 0; i < (binary ? 2U : 256U); i++) {
            if (terse) {
                printf("3,%zu,%" PRIu64, i, ccount[i]);
                print_csv_measure(totalc == 0 ? NAN
                                              : (double)ccount[i] / totalc);
                putchar('\n');
            } else if (ccount[i] > 0) {
                if (binary) {
                    printf("%4zu", i);
                } else {
                    printf("0x%02zX", i);
                }
                printf("   %10" PRIu64 "   %f\n", ccount[i],
                       (double)ccount[i] / totalc);
            }
        }
        if (!terse) {
            if (totalc == 0) {
                printf("\nTotal:    %10" PRIu64 "   NA\n\n", totalc);
            } else {
                printf("\nTotal:    %10" PRIu64 "   %f\n\n", totalc, 1.0);
            }
        }
    }

    if (markdown && counts) {
        puts("```");
    }

    /* Print calculated results */

    if (!terse) {
        if (markdown) {
            puts("\n## Statistics\n\n```text");
        }
        if (totalc == 0) {
            puts("Entropy: unavailable (no samples).");
        } else {
            printf("Entropy = %f bits per %s.\n", ent, samp);
        }
        if (!markdown) {
            print_compression(bytes_read, ent, binary,
                              compress ? &compression : NULL, terse);
            print_bit_balance(ones, bytes_read, terse);
            print_byte_runs(&runs, terse);
            putchar('\n');
        }

        if (totalc == 0) {
            puts("Chi square: unavailable (no samples).");
            puts("Arithmetic mean: unavailable (no samples).");
        } else {
            const uint32_t bins = binary ? 2 : 256;
            if (totalc < 5 * bins) {
                printf("Chi square distribution for %" PRIu64
                       " samples is %1.2f.\n",
                       totalc, chisq);
                puts("Chi square probability: unavailable "
                     "(expected count below 5 per bin).\n");
            } else {
                const double chip = pochisq(chisq, bins - 1);
                printf("Chi square distribution for %" PRIu64
                       " samples is %1.2f, and randomly\n",
                       totalc, chisq);
                if (chip < 0.0001) {
                    printf(
                        "would exceed this value less than 0.01 percent of the "
                        "times.\n\n");
                } else if (chip > 0.9999) {
                    printf("would exceed this value more than than 99.99 "
                           "percent of "
                           "the times.\n\n");
                } else {
                    printf("would exceed this value %1.2f percent of the "
                           "times.\n\n",
                           chip * 100);
                }
            }

            printf(
                "Arithmetic mean value of data %ss is %1.4f (%.1f = random).\n",
                samp, mean, binary ? 0.5 : 127.5);
        }

        if (isnan(montepi)) {
            puts("Monte Carlo value for Pi: unavailable (requires at least 6 "
                 "bytes).");
        } else {
            printf("Monte Carlo value for Pi is %1.9f (error %1.2f percent).\n",
                   montepi, 100.0 * (fabs(PI - montepi) / PI));
        }

        printf("Serial correlation coefficient is ");
        if (totalc < 2) {
            puts("unavailable (requires at least 2 samples).");
        } else if (isnan(scc)) {
            puts("undefined (all values equal!).");
        } else {
            printf("%1.6f (totally uncorrelated = 0.0).\n", scc);
        }
    }

    if (markdown) {
        puts("```\n\n## Compressibility\n\n```text");
        print_compression(bytes_read, ent, binary,
                          compress ? &compression : NULL, false);
        puts("```\n\n## Bit balance and byte runs\n\n```text");
        print_bit_balance(ones, bytes_read, false);
        print_byte_runs(&runs, false);
        puts("```");
    }
    free(runs.longest);
    if (markdown) {
        if (image_path != NULL) {
            print_markdown_image(image_path, bytes_read);
        }
        if (fflush(stdout) != 0 || ferror(stdout)) {
            perror("Unable to write Markdown report");
            return 2;
        }
    }
    return 0;
}
