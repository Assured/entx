// Verify the numeric results of the public statistics API.

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "randtest.h"

struct measure {
    const char *name;
    double tolerance;
};

static const struct measure measures[] = {
    {"entropy", 1e-10},        {"chi-square", 1e-9},          {"mean", 1e-12},
    {"Monte Carlo pi", 1e-12}, {"serial correlation", 1e-12},
};

struct test_case {
    const char *name;
    bool bit_mode;
    const uint8_t *input;
    size_t length;
    double expected[sizeof measures / sizeof measures[0]];
};

// Evaluate every measure and report any differences from the reference values.
static bool check_case(const struct test_case *test) {
    double actual[sizeof measures / sizeof measures[0]];
    bool passed = true;
    size_t unavailable = 0;

    rt_init(test->bit_mode);
    if (test->length != 0) {
        rt_add(test->input, test->length);
    }
    rt_end(&actual[0], &actual[1], &actual[2], &actual[3], &actual[4]);

    for (size_t i = 0; i < sizeof measures / sizeof measures[0]; i++) {
        const double expected = test->expected[i];
        const bool matches = isnan(expected) ? isnan(actual[i])
                                             : fabs(actual[i] - expected) <=
                                                   measures[i].tolerance;
        if (isnan(expected)) {
            unavailable++;
        }
        if (!matches) {
            fprintf(stderr, "FAIL %s / %s: expected %.17g, got %.17g\n",
                    test->name, measures[i].name, expected, actual[i]);
            passed = false;
        }
    }
    if (passed) {
        printf("PASS %s (%s mode, %zu numeric, %zu expected unavailable)\n",
               test->name, test->bit_mode ? "bit" : "byte",
               sizeof measures / sizeof measures[0] - unavailable, unavailable);
    }
    return passed;
}

// Run deterministic reference cases through the public library API.
int main(void) {
    static const uint8_t sequence[] = {0, 1, 2, 3, 4, 5};
    static const uint8_t constant[] = {255, 255, 255, 255, 255, 255};
    static const uint8_t bits[] = {0x80};
    static const struct test_case cases[] = {
        {"empty input", false, NULL, 0, {NAN, NAN, NAN, NAN, NAN}},
        {"1 byte", false, sequence, 1, {0, 255, 0, NAN, NAN}},
        {"5 bytes", false, sequence, 5, {2.321928094887362, 251, 2, NAN, 0}},
        {"6 bytes",
         false,
         sequence,
         sizeof sequence,
         {2.584962500721156, 250, 2.5, 4, 1.0 / 7.0}},
        {"constant bytes",
         false,
         constant,
         sizeof constant,
         {0, 1530, 255, 0, NAN}},
        {"1 byte in bit mode",
         true,
         bits,
         sizeof bits,
         {0.543564443199596, 4.5, 0.125, NAN, -1.0 / 7.0}},
    };
    const size_t case_count = sizeof cases / sizeof cases[0];
    size_t passed = 0;

    puts("Numeric library tests (libentx.a)");
    puts("Feed fixed byte sequences through the public API and compare the "
         "results");
    puts("with known values within tolerance. Check that unavailable results "
         "are NaN.");
    printf("Measures:");
    for (size_t i = 0; i < sizeof measures / sizeof measures[0]; i++) {
        printf("%s %s", i == 0 ? "" : ",", measures[i].name);
    }
    puts(".");

    for (size_t i = 0; i < case_count; i++) {
        if (check_case(&cases[i])) {
            passed++;
        }
    }

    printf("Numeric tests: %zu/%zu cases passed.\n", passed, case_count);
    return passed == case_count ? EXIT_SUCCESS : EXIT_FAILURE;
}
