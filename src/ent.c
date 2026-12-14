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
#include <string.h>
#include <math.h>
#include <unistd.h>

#include "randtest.h"

#ifdef M_PI
#define PI M_PI
#else
#define PI 3.14159265358979323846
#endif

// Return the upper-tail chi-square probability for the given degrees of freedom.
extern double pochisq(double ax, uint32_t df);

/*  HELP  --  Print information on how to call  */

static void help(void) {
    printf("ent --  Test randomness of file.  Call with");
    printf("\n            ent [options] [input-file]");
    printf("\n");
    printf("\n        Options:   -b   Treat input as a stream of bits");
    printf("\n                   -c   Print occurrence counts");
    printf("\n                   -t   Terse output in CSV format");
    printf("\n                   -u   Print this message\n");
    printf("\nVersion " VERSION);
    printf("\nBy John Walker");
    printf("\n   https://www.fourmilab.ch/\n");
}

/*  Main program  */

int main(int argc, char *argv[]) {
    int oc;               // fgetc must represent every byte and EOF.
    int opt;              // getopt returns an option character or -1.
    uint64_t ccount[256]; // Occurrences per byte or bit value.
    uint64_t totalc = 0;  // Total bytes or bits counted.
    const char *samp;
    double montepi, chip, scc, ent, mean, chisq;
    FILE *fp = stdin;
    bool counts = false; // Print character counts.
    bool binary = false; // Treat input as a bitstream.
    bool terse = false;  // Print CSV.

    while ((opt = getopt(argc, argv, "bctuv?BCTUV")) != -1) {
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

        case '?':
            help();
            return optopt != 0 ? 2 : 0;

        case 'u':
        case 'U':
        case 'v':
        case 'V':
            help();
            return 0;
        }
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
    }

    samp = binary ? "bit" : "byte";
    memset(ccount, 0, sizeof ccount);

    /* Initialise for calculations */

    rt_init(binary);

    /* Scan input file and count character occurrences */

    while ((oc = fgetc(fp)) != EOF) {
        const uint8_t ocb = (uint8_t)oc;
        const uint8_t samples = binary ? 8 : 1;
        if (totalc > UINT64_MAX - samples) {
            fprintf(stderr, "Input exceeds the sample counter range.\n");
            fclose(fp);
            return 2;
        }
        totalc += samples;
        if (binary) {
            uint8_t ob = ocb;

            for (uint8_t b = 0; b < 8; b++) {
                ccount[ob & 1]++;
                ob >>= 1;
            }
        } else {
            const size_t index = ocb;
            if (index >= sizeof ccount / sizeof ccount[0]) {
                fprintf(stderr, "Input value outside byte histogram.\n");
                fclose(fp);
                return 2;
            }
            ccount[index]++;
        }
        rt_add(&ocb, 1);
    }
    fclose(fp);

    /* Complete calculation and return sequence metrics */

    rt_end(&ent, &chisq, &mean, &montepi, &scc);

    if (terse) {
        printf("0,File-%ss,Entropy,Chi-square,Mean,Monte-Carlo-Pi,Serial-"
               "Correlation\n",
               binary ? "bit" : "byte");
        printf("1,%" PRIu64 ",%f,%f,%f,%f,%f\n", totalc, ent, chisq, mean,
               montepi, scc);
    }

    /* Calculate probability of observed distribution occurring from
           the results of the Chi-Square test */

    chip = pochisq(chisq, (binary ? 1 : 255));

    /* Print bin counts if requested */

    if (counts) {
        if (terse) {
            printf("2,Value,Occurrences,Fraction\n");
        } else {
            printf("Value Occurrences Fraction\n");
        }
        for (size_t i = 0; i < (binary ? 2U : 256U); i++) {
            if (terse) {
                printf("3,%zu,%" PRIu64 ",%f\n", i, ccount[i],
                       ((double)ccount[i] / totalc));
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
            printf("\nTotal:    %10" PRIu64 "   %f\n\n", totalc, 1.0);
        }
    }

    /* Print calculated results */

    if (!terse) {
        printf("Entropy = %f bits per %s.\n", ent, samp);
        printf("\nOptimum compression would reduce the size\n");
        printf(
            "of this %" PRIu64 " %s file by %" PRId16 " percent.\n\n", totalc,
            samp,
            (int16_t)((100 * ((binary ? 1 : 8) - ent) / (binary ? 1.0 : 8.0))));
        printf("Chi square distribution for %" PRIu64
               " samples is %1.2f, and randomly\n",
               totalc, chisq);
        if (chip < 0.0001) {
            printf("would exceed this value less than 0.01 percent of the "
                   "times.\n\n");
        } else if (chip > 0.9999) {
            printf("would exceed this value more than than 99.99 percent of "
                   "the times.\n\n");
        } else {
            printf("would exceed this value %1.2f percent of the times.\n\n",
                   chip * 100);
        }
        printf("Arithmetic mean value of data %ss is %1.4f (%.1f = random).\n",
               samp, mean, binary ? 0.5 : 127.5);
        printf("Monte Carlo value for Pi is %1.9f (error %1.2f percent).\n",
               montepi, 100.0 * (fabs(PI - montepi) / PI));
        printf("Serial correlation coefficient is ");
        if (scc >= -99999) {
            printf("%1.6f (totally uncorrelated = 0.0).\n", scc);
        } else {
            printf("undefined (all values equal!).\n");
        }
    }

    return 0;
}
