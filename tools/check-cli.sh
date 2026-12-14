#!/bin/sh
set -eu

program=$1
fixture=$2
reference=$3
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT

# Keep labels, columns, and decimal precision while ignoring floating-point values.
normalize_report() {
    awk '
        {
            line = $0
            result = ""
            while (match(line, /-?[0-9]+[.][0-9]+/)) {
                number = substr(line, RSTART, RLENGTH)
                fraction = substr(number, index(number, ".") + 1)
                gsub(/[0-9]/, "0", fraction)
                result = result substr(line, 1, RSTART - 1) "N." fraction
                line = substr(line, RSTART + RLENGTH)
            }
            print result line
        }
    ' "$1"
}

for flags in '' -c -b -bc -t -ct -bt -bct; do
    if [ -n "$flags" ]; then
        "$program" "$flags" "$fixture"
    else
        "$program" "$fixture"
    fi
done > "$scratch/fixture.out" 2> "$scratch/fixture.err"
test ! -s "$scratch/fixture.err"
normalize_report "$reference" > "$scratch/reference-format"
normalize_report "$scratch/fixture.out" > "$scratch/actual-format"
diff "$scratch/reference-format" "$scratch/actual-format"
printf '%s\n' 'PASS CLI: standard fixture report formats'

check_csv_row() {
    csv_file=$1
    sample_count=$2
    expected_fields=$3
    awk -F, -v count="$sample_count" -v fields="$expected_fields" '
        NR == 2 {
            found = 1
            if (NF != 7 || $1 != "1" || $2 != count) exit 1
            for (i = 3; i <= 7; i++) {
                if (substr(fields, i - 2, 1) == "-") {
                    if ($i != "NA") exit 1
                } else if ($i !~ /^-?[0-9]+[.][0-9][0-9][0-9][0-9][0-9][0-9]$/) {
                    exit 1
                }
            }
        }
        END { if (!found) exit 1 }
    ' "$csv_file"
}

check_input() {
    length=$1
    input=$2
    fields=$3
    shift 3

    printf '%b' "$input" > "$scratch/input"
    "$program" -t "$scratch/input" > "$scratch/file.csv" 2> "$scratch/file.err"
    "$program" -t < "$scratch/input" > "$scratch/stdin.csv" 2> "$scratch/stdin.err"
    diff "$scratch/file.csv" "$scratch/stdin.csv"
    diff "$scratch/file.err" "$scratch/stdin.err"
    if [ "$length" -lt 6 ]; then
        unit=bytes
        if [ "$length" -eq 1 ]; then
            unit=byte
        fi
        grep -Fxq "Input too short: read $length $unit. The Monte Carlo estimate requires at least 6 bytes." "$scratch/file.err"
    else
        test ! -s "$scratch/file.err"
    fi
    check_csv_row "$scratch/file.csv" "$length" "$fields"

    "$program" -c "$scratch/input" > "$scratch/report" 2> "$scratch/report.err"
    diff "$scratch/file.err" "$scratch/report.err"
    for line in "$@"; do
        grep -Fxq "$line" "$scratch/report"
    done
    printf 'PASS short input: %s bytes\n' "$length"
}

check_input 0 '' '-----' \
    'Entropy: unavailable (no samples).' \
    'Optimum compression: unavailable (no samples).' \
    'Chi square: unavailable (no samples).' \
    'Arithmetic mean: unavailable (no samples).' \
    'Monte Carlo value for Pi: unavailable (requires at least 6 bytes).' \
    'Serial correlation coefficient is unavailable (requires at least 2 samples).'

check_input 1 '\000' 'NNN--' \
    'Chi square probability: unavailable (expected count below 5 per bin).' \
    'Monte Carlo value for Pi: unavailable (requires at least 6 bytes).' \
    'Serial correlation coefficient is unavailable (requires at least 2 samples).'

check_input 5 '\000\001\002\003\004' \
    'NNN-N' \
    'Monte Carlo value for Pi: unavailable (requires at least 6 bytes).'

check_input 6 '\000\001\002\003\004\005' \
    'NNNNN' \
    'Chi square probability: unavailable (expected count below 5 per bin).'
grep -Eq '^Monte Carlo value for Pi is [0-9]+[.][0-9]{9} [(]error [0-9]+[.][0-9]{2} percent[)][.]$' "$scratch/report"

"$program" -ct /dev/null > "$scratch/empty-histogram.csv" 2> "$scratch/empty-histogram.err"
grep -Fxq '3,0,0,NA' "$scratch/empty-histogram.csv"
grep -Fxq '3,255,0,NA' "$scratch/empty-histogram.csv"

printf '\200' > "$scratch/input"
"$program" -bt "$scratch/input" > "$scratch/bits.csv" 2> "$scratch/bits.err"
grep -Fxq "Input too short: read 1 byte. The Monte Carlo estimate requires at least 6 bytes." "$scratch/bits.err"
check_csv_row "$scratch/bits.csv" 8 NNN-N
