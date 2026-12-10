#!/usr/bin/env bash
# Layered static guards for plan7 (G1, G2, G3a, G3b, G3c).
# Currently runs in WARN mode against tests/ci/guard_baseline.txt:
#   - Exits 0 when all rule hit counts are <= baseline (or no regression).
#   - Exits 1 if any rule exceeds its baseline count (blocks new violations).
# Deterministic: running twice on the same HEAD produces identical output.

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

BASELINE_FILE="tests/ci/guard_baseline.txt"
ALLOWLIST_FILE="tests/ci/guard_allowlist.txt"
PRINT_BASELINE=false

if [[ "${1:-}" == "--print-baseline" ]]; then
    PRINT_BASELINE=true
fi

# Enforce flags (flipped to true after respective milestones:
#   G1 after T5+T6+T6b, G3a/G3b/G3c after T20+T21, G2 after T30).
ENFORCE_G1=false
ENFORCE_G2=false
ENFORCE_G3A=false
ENFORCE_G3B=false
ENFORCE_G3C=false

run_g1() {
    { grep -rnE "(^|[^:a-zA-Z_])modbus::" ui --include="*.h" --include="*.cpp" || true; } \
        | { grep -vE "^[^:]+:[0-9]+:[[:space:]]*namespace[[:space:]]+modbus::" || true; } \
        | LC_ALL=C sort
}

run_g2() {
    { grep -rnE '\b(settingsGroup_|group|grp|keyPrefix)\s*\+\s*(QStringLiteral\()?"/(displayMode|timestampFormat|rxEncoding|filterPreset|autoScroll|showTx|showRx|showSys|format|autoSend|intervalMs|lineEnding|encoding|sendHistory(V2)?|ip|port|portName|remoteIp|remotePort|baudRate|dataBits|parity|stopBits|flowControl|ui/connectionSettingsCollapsed)' ui --include="*.h" --include="*.cpp" || true; } \
        | LC_ALL=C sort
}

run_g3a() {
    { grep -rnE "toHex\(' '\)\)?\.toUpper\(\)|toHex\(\)\)?\.toUpper\(\)" core ui --include="*.cpp" --include="*.h" || true; } \
        | { grep -vE "HexFormat\.(h|cpp)" || true; } \
        | LC_ALL=C sort
}

run_g3b() {
    { grep -rnE "QString::number\([^,]+,[[:space:]]*16\)\.(toUpper\(\)\.)?rightJustified\(|QString::number\([^,]+,[[:space:]]*16\)\.rightJustified\([^;]*\)\.toUpper\(\)|\.arg\([^,]+,[[:space:]]*[^,]+,[[:space:]]*16[[:space:]]*,[[:space:]]*(QLatin1Char|QChar)\('0'\)\)" core ui --include="*.cpp" --include="*.h" || true; } \
        | { grep -vE "HexFormat\.(h|cpp)" || true; } \
        | LC_ALL=C sort
}

run_g3c() {
    { grep -rnE "byte_codec::formatHex\b|\bformatHex\(" ui core tests --include="*.cpp" --include="*.h" || true; } \
        | { grep -vE "formatHex(AsciiPreview|ParseError|Bytes|Value|Copy)" || true; } \
        | LC_ALL=C sort
}

count_lines() {
    local content="$1"
    if [[ -z "$content" ]]; then
        echo 0
    else
        printf '%s\n' "$content" | wc -l | tr -d ' '
    fi
}

get_baseline_count() {
    local rule="$1"
    if [[ ! -f "$BASELINE_FILE" ]]; then
        echo 0
        return
    fi
    local val
    val="$(sed -n "s/^# BASELINE .*\b${rule}=\([0-9][0-9]*\).*/\1/p" "$BASELINE_FILE" | head -n 1)"
    echo "${val:-0}"
}

g1_hits="$(run_g1)"
g2_hits="$(run_g2)"
g3a_hits="$(run_g3a)"
g3b_hits="$(run_g3b)"
g3c_hits="$(run_g3c)"

g1_count="$(count_lines "$g1_hits")"
g2_count="$(count_lines "$g2_hits")"
g3a_count="$(count_lines "$g3a_hits")"
g3b_count="$(count_lines "$g3b_hits")"
g3c_count="$(count_lines "$g3c_hits")"

if [[ "$PRINT_BASELINE" == true ]]; then
    echo "# BASELINE G1=${g1_count} G2=${g2_count} G3a=${g3a_count} G3b=${g3b_count} G3c=${g3c_count}"
    for pair in "G1:${g1_count}" "G2:${g2_count}" "G3a:${g3a_count}" "G3b:${g3b_count}" "G3c:${g3c_count}"; do
        rule="${pair%%:*}"
        cnt="${pair##*:}"
        echo "=== ${rule} (${cnt}) ==="
        case "$rule" in
            G1) [[ -n "$g1_hits" ]] && printf '%s\n' "$g1_hits" ;;
            G2) [[ -n "$g2_hits" ]] && printf '%s\n' "$g2_hits" ;;
            G3a) [[ -n "$g3a_hits" ]] && printf '%s\n' "$g3a_hits" ;;
            G3b) [[ -n "$g3b_hits" ]] && printf '%s\n' "$g3b_hits" ;;
            G3c) [[ -n "$g3c_hits" ]] && printf '%s\n' "$g3c_hits" ;;
        esac
    done
    exit 0
fi

status=0

check_rule() {
    local rule="$1"
    local enforce="$2"
    local count="$3"
    local hits="$4"
    local baseline
    baseline="$(get_baseline_count "$rule")"

    if [[ "$enforce" == true ]]; then
        if [[ "$count" -gt 0 ]]; then
            echo "[FAIL] ${rule} (enforce): ${count} violation(s) found (must be 0)"
            printf '%s\n' "$hits" | sed 's/^/  /'
            status=1
        else
            echo "[OK]   ${rule} (enforce): 0 violations"
        fi
    else
        if [[ -f "$BASELINE_FILE" && "$count" -gt "$baseline" ]]; then
            echo "[FAIL] ${rule} (warn): ${count} > baseline ${baseline} (regression detected)"
            printf '%s\n' "$hits" | sed 's/^/  /'
            status=1
        elif [[ "$count" -gt 0 ]]; then
            echo "[WARN] ${rule} (warn): ${count} hit(s) (baseline: ${baseline})"
            printf '%s\n' "$hits" | sed 's/^/  /'
        else
            echo "[OK]   ${rule} (warn): 0 hits (baseline: ${baseline})"
        fi
    fi
}

echo "CI Guard Check (allowlist: ${ALLOWLIST_FILE}, baseline: ${BASELINE_FILE})"
check_rule "G1"  "$ENFORCE_G1"  "$g1_count"  "$g1_hits"
check_rule "G2"  "$ENFORCE_G2"  "$g2_count"  "$g2_hits"
check_rule "G3a" "$ENFORCE_G3A" "$g3a_count" "$g3a_hits"
check_rule "G3b" "$ENFORCE_G3B" "$g3b_count" "$g3b_hits"
check_rule "G3c" "$ENFORCE_G3C" "$g3c_count" "$g3c_hits"

exit "$status"
