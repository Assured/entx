#ifndef ENTX_RANDTEST_H
#define ENTX_RANDTEST_H

/*  Random test function prototypes  */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Reset the accumulated statistics and select the input mode.
void rt_init(bool binmode);
// Accumulate statistics for the given input bytes.
void rt_add(const uint8_t *buf, size_t bufl);
// Finalize the statistics, returning NaN for unavailable measures.
void rt_end(double *r_ent, double *r_chisq, double *r_mean,
            double *r_montepicalc, double *r_scc);

// Return the upper-tail chi-square probability for the given degrees of freedom.
double pochisq(double ax, uint32_t df);

#endif
