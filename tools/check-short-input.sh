#!/bin/sh
set -eu

program=$1
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT

check_input() {
    length=$1
    input=$2
    expected=$3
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
    sed -n '2p' "$scratch/file.csv" > "$scratch/actual"
    printf '%s\n' "$expected" > "$scratch/expected"
    diff "$scratch/expected" "$scratch/actual"

    "$program" -c "$scratch/input" > "$scratch/report" 2> "$scratch/report.err"
    diff "$scratch/file.err" "$scratch/report.err"
    for line in "$@"; do
        grep -Fxq "$line" "$scratch/report"
    done
    printf 'PASS short input: %s bytes\n' "$length"
}

check_input 0 '' '1,0,NA,NA,NA,NA,NA' \
    'Entropy: unavailable (no samples).' \
    'Optimum compression: unavailable (no samples).' \
    'Chi square: unavailable (no samples).' \
    'Arithmetic mean: unavailable (no samples).' \
    'Monte Carlo value for Pi: unavailable (requires at least 6 bytes).' \
    'Serial correlation coefficient is unavailable (requires at least 2 samples).'

check_input 1 '\000' '1,1,0.000000,255.000000,0.000000,NA,NA' \
    'Chi square probability: unavailable (expected count below 5 per bin).' \
    'Monte Carlo value for Pi: unavailable (requires at least 6 bytes).' \
    'Serial correlation coefficient is unavailable (requires at least 2 samples).'

check_input 5 '\000\001\002\003\004' \
    '1,5,2.321928,251.000000,2.000000,NA,0.000000' \
    'Monte Carlo value for Pi: unavailable (requires at least 6 bytes).'

check_input 6 '\000\001\002\003\004\005' \
    '1,6,2.584963,250.000000,2.500000,4.000000,0.142857' \
    'Monte Carlo value for Pi is 4.000000000 (error 27.32 percent).'

"$program" -ct /dev/null > "$scratch/empty-histogram.csv" 2> "$scratch/empty-histogram.err"
grep -Fxq '3,0,0,NA' "$scratch/empty-histogram.csv"
grep -Fxq '3,255,0,NA' "$scratch/empty-histogram.csv"

printf '\200' > "$scratch/input"
"$program" -bt "$scratch/input" > "$scratch/bits.csv" 2> "$scratch/bits.err"
grep -Fxq "Input too short: read 1 byte. The Monte Carlo estimate requires at least 6 bytes." "$scratch/bits.err"
grep -Fxq '1,8,0.543564,4.500000,0.125000,NA,-0.142857' "$scratch/bits.csv"
