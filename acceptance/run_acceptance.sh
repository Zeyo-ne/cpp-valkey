#!/usr/bin/env bash

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/build"
VALKEY_BIN="${BUILD_DIR}/valkey"
TMP_DIR="$(mktemp -d)"

PASS_COUNT=0
FAIL_COUNT=0

cleanup() {
    rm -rf "${TMP_DIR}"
}
trap cleanup EXIT

log() {
    printf '[acceptance] %s\n' "$1"
}

pass() {
    PASS_COUNT=$((PASS_COUNT + 1))
    printf '[PASS] %s\n' "$1"
}

fail() {
    FAIL_COUNT=$((FAIL_COUNT + 1))
    printf '[FAIL] %s\n' "$1"
}

assert_text_eq() {
    local label="$1"
    local file="$2"
    local expected="$3"
    local expected_file="${TMP_DIR}/expected_${label}.txt"

    printf '%b' "${expected}" > "${expected_file}"
    if diff -u "${expected_file}" "${file}" >/dev/null 2>&1; then
        pass "${label}"
    else
        fail "${label}"
        printf '  --- expected\n'
        cat "${expected_file}"
        printf '  --- actual\n'
        cat "${file}"
    fi
}

assert_empty_file() {
    local label="$1"
    local file="$2"

    if [[ ! -s "${file}" ]]; then
        pass "${label}"
    else
        fail "${label}"
        printf '  --- actual non-empty content\n'
        cat "${file}"
    fi
}

assert_contains() {
    local label="$1"
    local file="$2"
    local needle="$3"

    if grep -Fq "${needle}" "${file}"; then
        pass "${label}"
    else
        fail "${label}"
        printf '  --- did not find substring\n'
        printf '  needle: %s\n' "${needle}"
        printf '  file:\n'
        cat "${file}"
    fi
}

assert_line_count() {
    local label="$1"
    local file="$2"
    local expected_count="$3"

    local count
    count="$(wc -l < "${file}" | tr -d ' ')"
    if [[ "${count}" == "${expected_count}" ]]; then
        pass "${label}"
    else
        fail "${label}"
        printf '  expected lines: %s, actual: %s\n' "${expected_count}" "${count}"
        cat "${file}"
    fi
}

assert_float_range() {
    local label="$1"
    local value="$2"
    local min="$3"
    local max="$4"

    if awk -v d="${value}" -v lo="${min}" -v hi="${max}" 'BEGIN { exit !(d > lo && d < hi) }'; then
        pass "${label}"
    else
        fail "${label}"
        printf '  expected range: (%s, %s), actual: %s\n' "${min}" "${max}" "${value}"
    fi
}

read_lines() {
    local file="$1"
    LINES=()
    while IFS= read -r line || [[ -n "${line}" ]]; do
        LINES+=("${line}")
    done < "${file}"
}

run_cli_case() {
    local case_name="$1"
    local input="$2"

    CASE_OUT="${TMP_DIR}/${case_name}.out"
    CASE_ERR="${TMP_DIR}/${case_name}.err"

    set +e
    printf '%b' "${input}" | "${VALKEY_BIN}" > "${CASE_OUT}" 2> "${CASE_ERR}"
    CASE_STATUS=$?
    set -e
}

run_cli_case_with_args() {
    local case_name="$1"
    local args="$2"
    local input="$3"

    CASE_OUT="${TMP_DIR}/${case_name}.out"
    CASE_ERR="${TMP_DIR}/${case_name}.err"

    # shellcheck disable=SC2206
    local argv=( ${args} )

    set +e
    printf '%b' "${input}" | "${VALKEY_BIN}" "${argv[@]}" > "${CASE_OUT}" 2> "${CASE_ERR}"
    CASE_STATUS=$?
    set -e
}

assert_status_zero() {
    local label="$1"
    if [[ "${CASE_STATUS}" -eq 0 ]]; then
        pass "${label}"
    else
        fail "${label}"
        printf '  exit status: %s\n' "${CASE_STATUS}"
    fi
}

log "Clean build from scratch"
rm -rf "${BUILD_DIR}"
cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}"
cmake --build "${BUILD_DIR}" -j

log "Run unit tests"
ctest --test-dir "${BUILD_DIR}" --output-on-failure

if [[ ! -x "${VALKEY_BIN}" ]]; then
    echo "Binary not found: ${VALKEY_BIN}" >&2
    exit 1
fi

log "Run acceptance scenarios"

run_cli_case "smoke_eof" $'SET eof 1\n'
assert_status_zero "smoke eof status"
assert_text_eq "smoke eof stdout" "${CASE_OUT}" $'OK\n'
assert_empty_file "smoke eof stderr" "${CASE_ERR}"

run_cli_case "quit_behavior" $'SET q 1\nQUIT\nGET q\n'
assert_status_zero "quit status"
assert_text_eq "quit stops execution" "${CASE_OUT}" $'OK\n'
assert_empty_file "quit stderr" "${CASE_ERR}"

run_cli_case "string_basic" $'SET Name Alex\nGET Name\nSTRLEN Name\nAPPEND Name ey\nGET Name\nEXIT\n'
assert_status_zero "string basic status"
assert_text_eq "string basic stdout" "${CASE_OUT}" $'OK\nAlex\n4\n6\nAlexey\n'
assert_empty_file "string basic stderr" "${CASE_ERR}"

run_cli_case "command_and_key_case" $'set Key up\nGET key\nGET Key\nEXIT\n'
assert_status_zero "case sensitivity status"
assert_text_eq "commands insensitive keys sensitive" "${CASE_OUT}" $'OK\n(nil)\nup\n'
assert_empty_file "case sensitivity stderr" "${CASE_ERR}"

run_cli_case "unknown_and_continue" $'SET a 1\nUNKNOWN x\nGET a\nEXIT\n'
assert_status_zero "unknown continue status"
assert_text_eq "unknown continue stdout" "${CASE_OUT}" $'OK\n1\n'
assert_contains "unknown command to stderr" "${CASE_ERR}" "(error) unknown command 'UNKNOWN'"
assert_line_count "unknown command single error line" "${CASE_ERR}" "1"

run_cli_case "wrong_args_and_continue" $'SET onlykey\nSET b 2\nGET b\nEXIT\n'
assert_status_zero "wrong args continue status"
assert_text_eq "wrong args continue stdout" "${CASE_OUT}" $'OK\n2\n'
assert_contains "wrong args stderr" "${CASE_ERR}" "(error) wrong number of arguments for 'set' command"
assert_line_count "wrong args single error line" "${CASE_ERR}" "1"

run_cli_case "list_ops" $'RPUSH nums 1 2 3\nLPUSH nums 0\nLRANGE nums 0 -1\nLPOP nums 2\nRPOP nums\nLLEN nums\nEXIT\n'
assert_status_zero "list ops status"
assert_text_eq "list ops stdout" "${CASE_OUT}" $'3\n4\n0 1 2 3\n0 1\n3\n1\n'
assert_empty_file "list ops stderr" "${CASE_ERR}"

run_cli_case "set_ops" $'SADD s1 a b c\nSADD s2 b c d\nSUNION s1 s2\nSINTER s1 s2\nSDIFF s1 s2\nSMOVE s1 s2 a\nSISMEMBER s2 a\nSCARD s1\nEXIT\n'
assert_status_zero "set ops status"
assert_text_eq "set ops stdout" "${CASE_OUT}" $'3\n3\na b c d\nb c\na\n1\n1\n2\n'
assert_empty_file "set ops stderr" "${CASE_ERR}"

run_cli_case "ttl_and_expire" $'SET temp x\nEXPIRE temp 0\nGET temp\nTTL temp\nSET permanent y\nTTL permanent\nEXIT\n'
assert_status_zero "ttl status"
assert_text_eq "ttl stdout" "${CASE_OUT}" $'OK\n1\n(nil)\n-2\nOK\n-1\n'
assert_empty_file "ttl stderr" "${CASE_ERR}"

run_cli_case "general_ops" $'SET s v\nRPUSH l a\nSADD st m\nTYPE s\nTYPE l\nTYPE st\nTYPE missing\nEXISTS s l st missing\nDEL s l\nDBSIZE\nFLUSHDB\nDBSIZE\nEXIT\n'
assert_status_zero "general ops status"
assert_text_eq "general ops stdout" "${CASE_OUT}" $'OK\n1\n1\nstring\nlist\nset\nnone\n3\n2\n1\nOK\n0\n'
assert_empty_file "general ops stderr" "${CASE_ERR}"

run_cli_case "keys_glob" $'SET hello 1\nSET heeeello 2\nSET hllo 3\nKEYS hel?o\nKEYS h*llo\nKEYS *\nEXIT\n'
assert_status_zero "keys glob status"
assert_text_eq "keys glob stdout" "${CASE_OUT}" $'OK\nOK\nOK\nhello\nheeeello hello hllo\nheeeello hello hllo\n'
assert_empty_file "keys glob stderr" "${CASE_ERR}"

run_cli_case "geo_ops" $'GEOADD cities 37.6173 55.7558 moscow 30.3141 59.9386 spb\nGEOPOS cities moscow none\nGEODIST cities moscow spb km\nGEOSEARCH cities FROMLONLAT 37.6173 55.7558 BYRADIUS 700 km ASC\nGEOSEARCHSTORE near cities FROMLONLAT 37.6173 55.7558 BYRADIUS 700 km\nTYPE near\nEXIT\n'
assert_status_zero "geo ops status"
assert_empty_file "geo ops stderr" "${CASE_ERR}"

read_lines "${CASE_OUT}"
GEO_LINES=("${LINES[@]}")
if [[ "${#GEO_LINES[@]}" -eq 6 ]]; then
    pass "geo line count"
else
    fail "geo line count"
    printf '  expected lines: 6, actual: %s\n' "${#GEO_LINES[@]}"
fi

if [[ "${#GEO_LINES[@]}" -ge 6 ]]; then
    [[ "${GEO_LINES[0]}" == "2" ]] && pass "geoadd count" || fail "geoadd count"
    [[ "${GEO_LINES[1]}" == "37.6173,55.7558 (nil)" ]] && pass "geopos format" || fail "geopos format"
    assert_float_range "geodist range" "${GEO_LINES[2]}" "600" "650"
    [[ "${GEO_LINES[3]}" == "moscow spb" ]] && pass "geosearch order" || fail "geosearch order"
    [[ "${GEO_LINES[4]}" == "2" ]] && pass "geosearchstore count" || fail "geosearchstore count"
    [[ "${GEO_LINES[5]}" == "zset" ]] && pass "geosearchstore type" || fail "geosearchstore type"
fi

run_cli_case "memory_usage" $'SET alpha 1\nMEMORY USAGE alpha\nMEMORY USAGE missing\nEXIT\n'
assert_status_zero "memory usage status"
assert_empty_file "memory usage stderr" "${CASE_ERR}"

read_lines "${CASE_OUT}"
MEM_LINES=("${LINES[@]}")
if [[ "${#MEM_LINES[@]}" -eq 3 ]]; then
    pass "memory usage line count"
else
    fail "memory usage line count"
fi
if [[ "${#MEM_LINES[@]}" -ge 3 ]]; then
    [[ "${MEM_LINES[0]}" == "OK" ]] && pass "memory usage set ok" || fail "memory usage set ok"
    if awk -v d="${MEM_LINES[1]}" 'BEGIN { exit !(d > 0) }'; then
        pass "memory usage positive"
    else
        fail "memory usage positive"
    fi
    [[ "${MEM_LINES[2]}" == "(nil)" ]] && pass "memory usage missing nil" || fail "memory usage missing nil"
fi

run_cli_case "config_and_oom" $'CONFIG GET maxmemory\nCONFIG SET maxmemory 1\nSET k value\nCONFIG GET maxmemory\nEXIT\n'
assert_status_zero "config oom status"
assert_text_eq "config oom stdout" "${CASE_OUT}" $'0\nOK\n1\n'
assert_contains "oom error text" "${CASE_ERR}" "(error) OOM command not allowed when used memory > 'maxmemory'"
assert_line_count "oom single error line" "${CASE_ERR}" "1"

run_cli_case_with_args "cli_maxmemory_flag" "--maxmemory 64kb" $'CONFIG GET maxmemory\nEXIT\n'
assert_status_zero "cli maxmemory flag status"
assert_text_eq "cli maxmemory flag value" "${CASE_OUT}" $'65536\n'
assert_empty_file "cli maxmemory flag stderr" "${CASE_ERR}"

TOTAL=$((PASS_COUNT + FAIL_COUNT))
printf '\n[acceptance] Completed: %s checks, %s passed, %s failed\n' "${TOTAL}" "${PASS_COUNT}" "${FAIL_COUNT}"

if [[ "${FAIL_COUNT}" -ne 0 ]]; then
    exit 1
fi

printf '[acceptance] RESULT: PASS\n'
