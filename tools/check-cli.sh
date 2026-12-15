#!/bin/sh
set -eu

program=$1
fixture=$2
reference=$3
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
scratch=$(cd "$scratch" && pwd -P)

# Keep labels, columns, and decimal precision while ignoring floating-point values.
normalize_report() {
    awk '
        {
            line = $0
            result = ""
            sub(/^9,entx,".*\/src\/figures\/entitle[.]png",/, "9,entx,\"src/figures/entitle.png\",", line)
            if (line ~ /^5,(zlib|bzip2)/ || line ~ /^  (zlib|bzip2)/) {
                gsub(/[-+]?[0-9]+/, "N", line)
                print line
                next
            }
            if (line ~ /^  (Byte|Bit) histogram estimate/) {
                gsub(/[-+]?[0-9]+([.][0-9]+)?([eE][-+]?[0-9]+)?/, "N", line)
                gsub(/ +/, " ", line)
                print line
                next
            }
            while (match(line, /[-+]?[0-9]+[.][0-9]+/)) {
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
fixture_path=$(cd "$(dirname "$fixture")" && pwd -P)/$(basename "$fixture")
grep -Fq "9,entx,\"$fixture_path\"," "$scratch/fixture.out"
normalize_report "$reference" > "$scratch/reference-format"
normalize_report "$scratch/fixture.out" > "$scratch/actual-format"
diff "$scratch/reference-format" "$scratch/actual-format"
printf '%s\n' 'PASS CLI: standard fixture report formats'

check_csv_row() {
    csv_file=$1
    sample_count=$2
    expected_fields=$3
    awk -F, -v count="$sample_count" -v fields="$expected_fields" '
        $1 == "1" {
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
    grep -Fxq '8,Program,Input,Input-bytes' "$scratch/file.csv"
    grep -Fxq "9,entx,\"$scratch/input\",$length" "$scratch/file.csv"
    grep -Fxq "9,entx,\"stdin\",$length" "$scratch/stdin.csv"
    tail -n +3 "$scratch/file.csv" > "$scratch/file-data.csv"
    tail -n +3 "$scratch/stdin.csv" > "$scratch/stdin-data.csv"
    diff "$scratch/file-data.csv" "$scratch/stdin-data.csv"
    diff "$scratch/file.err" "$scratch/stdin.err"
    unit=bytes
    if [ "$length" -eq 1 ]; then
        unit=byte
    fi
    if [ "$length" -lt 6 ]; then
        grep -Fxq "Input too short: read $length $unit. The Monte Carlo estimate requires at least 6 bytes." "$scratch/file.err"
    else
        test ! -s "$scratch/file.err"
    fi
    check_csv_row "$scratch/file.csv" "$length" "$fields"

    "$program" -c "$scratch/input" > "$scratch/report" 2> "$scratch/report.err"
    diff "$scratch/file.err" "$scratch/report.err"
    grep -Fxq "entx report for input ($length $unit)" "$scratch/report"
    for line in "$@"; do
        grep -Fxq "$line" "$scratch/report"
    done
    printf 'PASS short input: %s bytes\n' "$length"
}

check_input 0 '' '-----' \
    'Entropy: unavailable (no samples).' \
    'Chi square: unavailable (no samples).' \
    'Arithmetic mean: unavailable (no samples).' \
    'Monte Carlo value for Pi: unavailable (requires at least 6 bytes).' \
    'Serial correlation coefficient is unavailable (requires at least 2 samples).'
grep -Eq '^  Byte histogram estimate +NA +NA +NA +NA$' "$scratch/report"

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

# Only the histogram estimate is present unless compression is requested.
if grep -q '^5,.*measured,' "$scratch/empty-histogram.csv"; then
    echo 'Unexpected measured compression without --zlib or --bzip2.' >&2
    exit 1
fi

# Empty input still produces complete compressed streams, with no percentage.
"$program" --zlib --bzip2 -t /dev/null > "$scratch/empty-histogram.csv" 2> "$scratch/empty-histogram.err"
grep -Fxq '5,byte histogram,estimated,0,NA,NA,NA,NA' "$scratch/empty-histogram.csv"
grep -Eq '^5,zlib [(]DEFLATE[)],measured,0,[1-9][0-9]*,[+][1-9][0-9]*,NA,NA$' "$scratch/empty-histogram.csv"
grep -Eq '^5,bzip2 [(]BWT[)],measured,0,[1-9][0-9]*,[+][1-9][0-9]*,NA,NA$' "$scratch/empty-histogram.csv"

# Exercise more than one input chunk and confirm that bit mode affects only the estimate.
awk 'BEGIN { for (i = 0; i < 8192; i++) printf "AB" }' > "$scratch/periodic"
"$program" --zlib --bzip2 -t "$scratch/periodic" > "$scratch/compression.csv"
"$program" --zlib --bzip2 -bt < "$scratch/periodic" > "$scratch/compression-bits.csv"
grep -Fxq '4,Method,Kind,Input-bytes,Output-bytes,Change-bytes,Change-percent,Compression-ratio' "$scratch/compression.csv"
grep -Fxq '5,byte histogram,estimated,16384,2048.00,-14336.00,-87.500000,0.125000' "$scratch/compression.csv"
awk -F, '
    $1 == 5 && $3 == "measured" {
        if (NF != 8 || $4 != 16384 || $5 <= 0 || $5 >= $4 ||
            $6 != $5 - $4 || $7 >= 0 || $8 <= 0 || $8 >= 1) exit 1
        difference = $8 - $5 / $4
        if (difference < -0.000001 || difference > 0.000001) exit 1
        count++
    }
    END { if (count != 2) exit 1 }
' "$scratch/compression.csv"
grep '^5,.*measured,' "$scratch/compression.csv" > "$scratch/measured"
grep '^5,.*measured,' "$scratch/compression-bits.csv" > "$scratch/measured-bits"
diff "$scratch/measured" "$scratch/measured-bits"
for method in zlib bzip2; do
    "$program" "--$method" -t "$scratch/periodic" > "$scratch/individual.csv"
    grep '^5,.*measured,' "$scratch/individual.csv" > "$scratch/individual-measured"
    grep "^5,$method " "$scratch/measured" > "$scratch/expected-measured"
    diff "$scratch/expected-measured" "$scratch/individual-measured"
done
"$program" --zlib --bzip2 "$scratch/periodic" > "$scratch/compression.txt"
grep -Eq '^  Method +Output [(]bytes[)] +Change [(]bytes[)] +Change [(]%[)] +Ratio$' "$scratch/compression.txt"
grep -Eq '^  Byte histogram estimate +2048[.]00 +-14336[.]00 +-87[.]5 +0[.]1250$' "$scratch/compression.txt"
grep -Eq '^  zlib [(]DEFLATE[)] +[0-9]+ +-[0-9]+ +-[0-9]+[.][0-9]{6} +[0-9]+[.][0-9]{6}$' "$scratch/compression.txt"
grep -Eq '^  bzip2 [(]BWT[)] +[0-9]+ +-[0-9]+ +-[0-9]+[.][0-9]{6} +[0-9]+[.][0-9]{6}$' "$scratch/compression.txt"
printf '%s\n' 'PASS CLI: histogram estimate and optional zlib/bzip2 metrics'

# A fixed high bit and a balanced low bit exercise both ends of bit numbering.
printf '\200\201\200\201' > "$scratch/bit-balance"
"$program" -t "$scratch/bit-balance" > "$scratch/balance-byte" 2> "$scratch/balance.err"
"$program" -bt < "$scratch/bit-balance" > "$scratch/balance-bit" 2> "$scratch/balance-bit.err"
grep '^[67],' "$scratch/balance-byte" > "$scratch/balance-actual"
grep '^[67],' "$scratch/balance-bit" > "$scratch/balance-bit-actual"
diff "$scratch/balance-actual" "$scratch/balance-bit-actual"
cat > "$scratch/balance-expected" <<'BALANCE'
6,Bit,Input-bytes,Ones,Ones-percent,Z-score
7,0,4,2,50.000000,0.000000
7,1,4,0,0.000000,-2.000000
7,2,4,0,0.000000,-2.000000
7,3,4,0,0.000000,-2.000000
7,4,4,0,0.000000,-2.000000
7,5,4,0,0.000000,-2.000000
7,6,4,0,0.000000,-2.000000
7,7,4,4,100.000000,2.000000
BALANCE
diff "$scratch/balance-expected" "$scratch/balance-actual"
test "$(grep -Ec '^7,[0-7],0,0,NA,NA$' "$scratch/empty-histogram.csv")" -eq 8
printf '%s\n' 'PASS CLI: bit balance by position in byte and bit mode'

# Verify both help flags and the CSV quoting of a filename.
"$program" -h > "$scratch/help-short" 2> "$scratch/help.err"
test ! -s "$scratch/help.err"
"$program" --help > "$scratch/help-long" 2> "$scratch/help.err"
test ! -s "$scratch/help.err"
diff "$scratch/help-short" "$scratch/help-long"
grep -Fxq 'Usage: entx [options] [input-file]' "$scratch/help-long"
printf 'abcdef' > "$scratch/input,\"quoted"
"$program" -t "$scratch/input,\"quoted" > "$scratch/quoted.csv"
grep -Fxq "9,entx,\"$scratch/input,\"\"quoted\",6" "$scratch/quoted.csv"
printf '%s\n' 'PASS CLI: report header, quoted filenames, and help flags'

# A run that crosses the input buffer boundary also ends at EOF.
awk 'BEGIN {
    for (i = 0; i < 4095; i++) printf "AB"
    for (i = 0; i < 20; i++) printf "Z"
}' > "$scratch/byte-runs"
"$program" -t "$scratch/byte-runs" > "$scratch/runs.csv"
"$program" -bt < "$scratch/byte-runs" > "$scratch/runs-bits.csv"
grep -Fxq '10,Run-length,Count,Byte-value,Start-offset' "$scratch/runs.csv"
grep -Fxq '11,20,1,90,8190' "$scratch/runs.csv"
grep -Fxq '11,20,1,90,8190' "$scratch/runs-bits.csv"

printf 'ABBCCZ' | "$program" > "$scratch/runs-tie.txt"
grep -Eq '^ +2 +2 +— +—$' "$scratch/runs-tie.txt"
grep -Fxq '11,NA,0,NA,NA' "$scratch/empty-histogram.csv"
# More than five distinct lengths exercise eviction and repeated retained lengths.
awk 'BEGIN {
    for (run = 1; run <= 13; run++)
        for (i = 0; i < run; i++) printf "%s", run % 2 ? "A" : "B"
    printf "ZZZZZZZZZYYYZZZZZZZZZZZZZ"
}' > "$scratch/longest-runs"
"$program" -t "$scratch/longest-runs" > "$scratch/longest-runs.csv"
awk -F, '$1 == 11 {print $2}' "$scratch/longest-runs.csv" > "$scratch/run-lengths"
awk 'BEGIN { for (i = 13; i >= 9; i--) print i }' > "$scratch/expected-lengths"
diff "$scratch/expected-lengths" "$scratch/run-lengths"
grep -Fxq '11,13,2,NA,NA' "$scratch/longest-runs.csv"
grep -Fxq '11,12,1,66,66' "$scratch/longest-runs.csv"
grep -Fxq '11,9,2,NA,NA' "$scratch/longest-runs.csv"
printf '%s\n' 'PASS CLI: five longest byte run lengths, counts, buffer boundaries, and empty input'

"$program" -t --runs 1 "$scratch/longest-runs" > "$scratch/one-run.csv"
grep -Fxq '11,13,2,NA,NA' "$scratch/one-run.csv"
test "$(grep -c '^11,' "$scratch/one-run.csv")" -eq 1
"$program" -t --runs 10 "$scratch/longest-runs" > "$scratch/ten-runs.csv"
awk -F, '$1 == 11 {print $2}' "$scratch/ten-runs.csv" > "$scratch/run-lengths"
awk 'BEGIN { for (i = 13; i >= 4; i--) print i }' > "$scratch/expected-lengths"
diff "$scratch/expected-lengths" "$scratch/run-lengths"
for invalid in 0 -1 1x 999999999999999999999999999999; do
    if "$program" --runs "$invalid" /dev/null > "$scratch/invalid.out" 2> "$scratch/invalid.err"; then
        printf 'FAIL CLI: accepted invalid run limit %s\n' "$invalid" >&2
        exit 1
    fi
    grep -Fxq -e '--runs requires a positive integer in range.' "$scratch/invalid.err"
done
printf '%s\n' 'PASS CLI: --runs overrides the default and rejects invalid limits'

# Markdown can combine the existing measurements with a relative PNG link.
program_path=$(cd "$(dirname "$program")" && pwd -P)/$(basename "$program")
(
    cd "$scratch"
    printf 'abcdef' > image-input.bin
    "$program_path" --markdown --image 'byte image.png' --zlib --bzip2 \
        image-input.bin > report.md
    grep -Fxq '# entx report' report.md
    grep -Fxq 'Input: image-input.bin' report.md
    grep -Fxq 'Size: 6 bytes' report.md
    grep -Fxq '## Compressibility' report.md
    grep -q 'zlib (DEFLATE)' report.md
    grep -q 'bzip2 (BWT)' report.md
    grep -Fxq '![Grayscale byte image](byte%20image.png)' report.md
    test "$(od -An -v -tu1 -N 8 'byte image.png' | xargs)" = '137 80 78 71 13 10 26 10'
    test "$(od -An -v -tu1 -j 16 -N 10 'byte image.png' | xargs)" = '0 0 1 0 0 0 0 1 8 0'

    "$program_path" --image stdin.png < image-input.bin > stdin.txt
    grep -Fxq 'entx report for stdin (6 bytes)' stdin.txt
    cmp 'byte image.png' stdin.png
    if "$program_path" --image stdin.png /dev/null > overwrite.txt 2> overwrite.err; then
        printf '%s\n' 'FAIL CLI: overwrote an existing PNG' >&2
        exit 1
    fi
    cmp 'byte image.png' stdin.png

    "$program_path" --markdown image-input.bin > markdown-only.md
    if grep -Fq '## Byte image' markdown-only.md; then
        printf '%s\n' 'FAIL CLI: linked a PNG without --image' >&2
        exit 1
    fi
    if "$program_path" -t --markdown image-input.bin > mixed.out 2> mixed.err; then
        printf '%s\n' 'FAIL CLI: accepted simultaneous CSV and Markdown output' >&2
        exit 1
    fi
)
printf '%s\n' 'PASS CLI: Markdown sections, PNG output, and independent format options'
