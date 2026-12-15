# Reference test cases

Run `make check-testdata` to generate the corpus if needed and run entx
on every file. Each case lists its primary expected result. The same
input may also affect other measures.

Sizes are for the default corpus. `--size` changes the scalable cases
only. The generated `manifest.json` records the actual size and SHA-256
of every file. All offsets are zero-based.

The reference stream concatenates SHA-256 digests of the ASCII string
`entx-reference-v1` followed by an unsigned 64-bit big-endian counter
starting at zero.

## Entropy

These cases have exact reference outcomes. Floating-point comparisons
account for the precision entx prints.

| File | Input bytes | Construction | What to expect |
| --- | ---: | --- | --- |
| `entropy_01_constant.bin` | 1,048,576 | Repeat 00. | Byte entropy is 0 bits per byte. |
| `entropy_02_two_values.bin` | 1,048,576 | Repeat 00 FF. | Byte entropy is 1 bit per byte; all bit positions are balanced. |
| `entropy_03_uniform_histogram.bin` | 1,048,576 | Repeat 00 through FF. | Byte entropy is 8 bits per byte; histogram size ratio is 1; period is 256 bytes. |

## Chi-square

These cases have exact reference outcomes. Floating-point comparisons
account for the precision entx prints.

| File | Input bytes | Construction | What to expect |
| --- | ---: | --- | --- |
| `chi_square_01_exact_uniform.bin` | 8,192 | Each byte occurs 32 times, in ascending order. | Chi-square statistic is 0. |
| `chi_square_02_near_expected.bin` | 8,192 | Ascending bytes: 00–3F occur 40 times each, 40–7F 24 times, and 80–FF 32 times. | Chi-square statistic is 256 with 255 degrees of freedom. |
| `chi_square_03_biased.bin` | 8,192 | Ascending bytes: 00–7F occur 40 times each and 80–FF 24 times. | Chi-square statistic is 512 with 255 degrees of freedom. |

## Arithmetic mean

These cases have exact reference outcomes. Floating-point comparisons
account for the precision entx prints.

| File | Input bytes | Construction | What to expect |
| --- | ---: | --- | --- |
| `mean_01_balanced.bin` | 1,048,576 | Repeat 7F 80. | Byte mean is 127.5. |
| `mean_02_high.bin` | 1,048,576 | Repeat 80 FF. | Byte mean is 191.5. |

## Serial correlation

These cases have exact reference outcomes. Floating-point comparisons
account for the precision entx prints.

| File | Input bytes | Construction | What to expect |
| --- | ---: | --- | --- |
| `serial_correlation_01_negative.bin` | 1,048,576 | Same bytes as `entropy_02_two_values.bin`. Repeat 00 FF. | Circular lag-one byte correlation is -1. |
| `serial_correlation_02_zero.bin` | 1,048,576 | Repeat 00 00 FF FF. | Circular lag-one byte correlation is 0. |
| `serial_correlation_03_positive.bin` | 1,048,576 | First half 00, second half FF. | Circular lag-one byte correlation is 1 - 4/1048576. |

## Bit balance

These cases have exact reference outcomes. Floating-point comparisons
account for the precision entx prints.

| File | Input bytes | Construction | What to expect |
| --- | ---: | --- | --- |
| `bit_balance_01_fixed_high_bit.bin` | 1,048,576 | Clear bit 7 of the reference stream. | Bit 7 has zero ones; bits 0–6 match the reference stream. |
| `bit_balance_02_balanced.bin` | 1,048,576 | Same bytes as `entropy_02_two_values.bin`. Repeat 00 FF. | Every bit position has exactly 50% ones and z-score 0. |

## Byte runs

These cases have exact reference outcomes. Floating-point comparisons
account for the precision entx prints.

| File | Input bytes | Construction | What to expect |
| --- | ---: | --- | --- |
| `runs_01_lengths_and_counts.bin` | 268 | FF × 100, then 00, 55, 00 and AA, each repeated 42 times. | Length 100 occurs once (FF at offset 0). Length 42 occurs four times. |
| `runs_02_cross_buffer.bin` | 8,290 | Repeat 41 42 4095 times, then FF × 100. | The longest run is 100 FF bytes at offset 8190 and crosses offset 8192. |
| `runs_03_report_limit.bin` | 91 | Alternate 41 and 42 in runs of lengths 1 through 13. | The default reports lengths 13 through 9, each once; --runs 10 reports 13 through 4. |

## Compressibility

Compression outcomes are **tendencies**. Exact output sizes can vary
with compressor versions. For the 64 KiB repeated-block case, expect
bzip2 to shrink the input substantially more than zlib. The repetition
distance is outside the DEFLATE window but within a bzip2 block.

| File | Input bytes | Construction | What to expect |
| --- | ---: | --- | --- |
| `bwt_01_repeated_64k_block.bin` | 524,288 | Repeat the first 65536 reference bytes eight times. | Compare bzip2 and zlib; the repeated block is beyond the DEFLATE match window. |
| `compression_01_reference.bin` | 1,048,576 | Raw SHA-256 counter stream. | Little or no size reduction; output may grow due to overhead. |
| `zlib_01_repeated_4k_block.bin` | 1,048,576 | Repeat the first 4096 reference bytes. | zlib should shrink this substantially despite high byte-histogram entropy. |

## Monte Carlo π

These cases have exact reference outcomes. Floating-point comparisons
account for the precision entx prints.

| File | Input bytes | Construction | What to expect |
| --- | ---: | --- | --- |
| `monte_carlo_pi_01_inside.bin` | 6 | Six 00 bytes. | One point inside the circle; estimate 4. |
| `monte_carlo_pi_02_outside.bin` | 6 | Six FF bytes. | One point outside the circle; estimate 0. |
| `monte_carlo_pi_03_mixed.bin` | 12 | Six 00 bytes, then six FF bytes. | One point inside and one outside; estimate 2. |

## Empty and short input

These cases have exact reference outcomes. Floating-point comparisons
account for the precision entx prints.

| File | Input bytes | Construction | What to expect |
| --- | ---: | --- | --- |
| `input_01_empty.bin` | 0 | Hex bytes: (empty) | No samples; Input too short diagnostic. |
| `input_02_short_1.bin` | 1 | Hex bytes: 00 | One byte; no Monte Carlo estimate. |
| `input_03_short_5.bin` | 5 | Hex bytes: 00 01 02 03 04 | Five bytes; no Monte Carlo estimate. |
| `input_04_exact_6.bin` | 6 | Hex bytes: 00 01 02 03 04 05 | Six bytes; Monte Carlo estimate available. |

## General test cases

Use these cases to compare how the full test suite responds to common
patterns and boundary conditions. The table shows which measure-specific
fixture contains the same bytes.

| File | Input bytes | Same bytes as | What to expect |
| --- | ---: | --- | --- |
| `alternating.bin` | 1,048,576 | `entropy_02_two_values.bin` | Byte entropy is 1 bit per byte; all bit positions are balanced. |
| `byte-ramp.bin` | 1,048,576 | `entropy_03_uniform_histogram.bin` | Byte entropy is 8 bits per byte; histogram size ratio is 1; period is 256 bytes. |
| `empty.bin` | 0 | `input_01_empty.bin` | No samples; Input too short diagnostic. |
| `fixed-high-bit.bin` | 1,048,576 | `bit_balance_01_fixed_high_bit.bin` | Bit 7 has zero ones; bits 0–6 match the reference stream. |
| `reference.bin` | 1,048,576 | `compression_01_reference.bin` | Little or no size reduction; output may grow due to overhead. |
| `repeated-block.bin` | 1,048,576 | `zlib_01_repeated_4k_block.bin` | zlib should shrink this substantially despite high byte-histogram entropy. |
| `run-counts.bin` | 268 | `runs_01_lengths_and_counts.bin` | Length 100 occurs once (FF at offset 0). Length 42 occurs four times. |
| `run-crossing.bin` | 8,290 | `runs_02_cross_buffer.bin` | The longest run is 100 FF bytes at offset 8190 and crosses offset 8192. |
| `short-1.bin` | 1 | `input_02_short_1.bin` | One byte; no Monte Carlo estimate. |
| `short-5.bin` | 5 | `input_03_short_5.bin` | Five bytes; no Monte Carlo estimate. |
| `short-6.bin` | 6 | `input_04_exact_6.bin` | Six bytes; Monte Carlo estimate available. |
| `zeros.bin` | 1,048,576 | `entropy_01_constant.bin` | Byte entropy is 0 bits per byte. |
