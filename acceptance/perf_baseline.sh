#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/build"
BIN="${BUILD_DIR}/valkey"
TMP_DIR="$(mktemp -d)"

cleanup() { rm -rf "${TMP_DIR}"; }
trap cleanup EXIT

if [[ ! -x "${BIN}" ]]; then
  cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" >/dev/null
  cmake --build "${BUILD_DIR}" -j >/dev/null
fi

gen_set_get() {
  local n="$1"
  local file="$2"
  {
    i=1
    while [[ "$i" -le "$n" ]]; do
      echo "SET k${i} value${i}"
      i=$((i+1))
    done
    i=1
    while [[ "$i" -le "$n" ]]; do
      echo "GET k${i}"
      i=$((i+1))
    done
    echo "EXIT"
  } > "${file}"
}

gen_list_ops() {
  local n="$1"
  local file="$2"
  {
    i=1
    while [[ "$i" -le "$n" ]]; do
      echo "RPUSH l v${i}"
      i=$((i+1))
    done
    i=1
    while [[ "$i" -le "$n" ]]; do
      echo "LPOP l"
      i=$((i+1))
    done
    echo "EXIT"
  } > "${file}"
}

gen_set_ops() {
  local n="$1"
  local file="$2"
  {
    i=1
    while [[ "$i" -le "$n" ]]; do
      echo "SADD s m${i}"
      i=$((i+1))
    done
    i=1
    while [[ "$i" -le "$n" ]]; do
      echo "SISMEMBER s m${i}"
      i=$((i+1))
    done
    echo "EXIT"
  } > "${file}"
}

run_case() {
  local name="$1"
  local file="$2"
  local time_file="${TMP_DIR}/${name}.time"

  /usr/bin/time -p "${BIN}" < "${file}" > /dev/null 2> "${time_file}"
  local real
  real="$(awk '/^real /{print $2}' "${time_file}")"
  local lines
  lines="$(wc -l < "${file}" | tr -d ' ')"
  printf '%-20s  commands=%-8s  real=%s s\n' "${name}" "$((lines-1))" "${real}"
}

SET_GET_FILE="${TMP_DIR}/set_get.in"
LIST_FILE="${TMP_DIR}/list.in"
SET_FILE="${TMP_DIR}/set.in"

gen_set_get 30000 "${SET_GET_FILE}"
gen_list_ops 25000 "${LIST_FILE}"
gen_set_ops 30000 "${SET_FILE}"

echo "Baseline benchmarks (lower is better):"
run_case "set_get_30k" "${SET_GET_FILE}"
run_case "list_push_pop_25k" "${LIST_FILE}"
run_case "set_add_check_30k" "${SET_FILE}"
