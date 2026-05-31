#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/build"
BIN="${BUILD_DIR}/valkey"
TMP_DIR="$(mktemp -d)"
trap 'rm -rf "${TMP_DIR}"' EXIT

if [[ ! -x "${BIN}" ]]; then
  cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" >/dev/null
  cmake --build "${BUILD_DIR}" -j >/dev/null
fi

run_case() {
  local name="$1"
  local file="$2"
  local tfile="${TMP_DIR}/${name}.time"
  /usr/bin/time -p "${BIN}" < "${file}" > /dev/null 2> "${tfile}"
  local real
  real="$(awk '/^real /{print $2}' "${tfile}")"
  local lines
  lines="$(wc -l < "${file}" | tr -d ' ')"
  printf '%-24s commands=%-8s real=%s s\n' "${name}" "$((lines-1))" "${real}"
}

# KEYS on large db
gen_keys_scan() {
  local n="$1" file="$2"
  {
    for ((i=1;i<=n;i++)); do echo "SET user:${i} v${i}"; done
    echo "KEYS user:*"
    echo "KEYS *"
    echo "EXIT"
  } > "$file"
}

# TTL heavy with active expirations
gen_ttl_expiring() {
  local n="$1" file="$2"
  {
    for ((i=1;i<=n;i++)); do
      echo "SET t${i} v${i}"
      echo "EXPIRE t${i} 600"
    done
    for ((i=1;i<=n;i++)); do echo "TTL t${i}"; done
    echo "EXIT"
  } > "$file"
}

# Set algebra heavy
gen_set_algebra() {
  local n="$1" file="$2"
  {
    for ((i=1;i<=n;i++)); do
      echo "SADD a m${i}"
      if (( i % 2 == 0 )); then echo "SADD b m${i}"; fi
      if (( i % 3 == 0 )); then echo "SADD c m${i}"; fi
    done
    for ((i=1;i<=200;i++)); do
      echo "SUNION a b c"
      echo "SINTER a b c"
      echo "SDIFF a b c"
    done
    echo "EXIT"
  } > "$file"
}

# GEO heavy (searches)
gen_geo_search() {
  local n="$1" file="$2"
  {
    # deterministic grid around Moscow
    for ((i=1;i<=n;i++)); do
      lon=$(awk -v i="$i" 'BEGIN { printf "%.6f", 37.0 + (i % 100) * 0.01 }')
      lat=$(awk -v i="$i" 'BEGIN { printf "%.6f", 55.0 + (int(i/100) % 100) * 0.01 }')
      echo "GEOADD g ${lon} ${lat} p${i}"
    done
    for ((i=1;i<=200;i++)); do
      echo "GEOSEARCH g FROMLONLAT 37.6173 55.7558 BYRADIUS 120 km ASC COUNT 200"
    done
    echo "EXIT"
  } > "$file"
}

KEYS_FILE="${TMP_DIR}/keys.in"
TTL_FILE="${TMP_DIR}/ttl.in"
SETALG_FILE="${TMP_DIR}/setalg.in"
GEO_FILE="${TMP_DIR}/geo.in"

gen_keys_scan 30000 "$KEYS_FILE"
gen_ttl_expiring 10000 "$TTL_FILE"
gen_set_algebra 15000 "$SETALG_FILE"
gen_geo_search 10000 "$GEO_FILE"

echo "Extended benchmarks (lower is better):"
run_case "keys_scan_30k" "$KEYS_FILE"
run_case "ttl_expiring_10k" "$TTL_FILE"
run_case "set_algebra_mix" "$SETALG_FILE"
run_case "geo_search_mix" "$GEO_FILE"
