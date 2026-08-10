#!/usr/bin/env bash
set -euo pipefail

jobs="${JOBS:-24}"
parallel_packages="${PACKAGE_PARALLEL:-4}"
script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
default_source_root="$(cd "${script_dir}/../../.." && pwd)"
source_root="${KODI_SOURCE_ROOT:-${default_source_root}}"
log_root="${source_root}/build/harmonyos/logs/depends"
mkdir -p "${log_root}"

jobs_per_package=$((jobs / parallel_packages))
if (( jobs_per_package < 1 )); then
  jobs_per_package=1
fi

build_wave() {
  local -a packages=("$@")
  local -a pids=()
  local -a names=()
  local failed=0

  for package in "${packages[@]}"; do
    while (( ${#pids[@]} >= parallel_packages )); do
      if wait "${pids[0]}"; then
        echo "[done] ${names[0]}"
      else
        echo "[failed] ${names[0]} (see ${log_root}/${names[0]}.log)" >&2
        failed=1
      fi
      pids=("${pids[@]:1}")
      names=("${names[@]:1}")
    done

    echo "[start] ${package} (-j${jobs_per_package})"
    make -C "${source_root}/tools/depends/target/${package}" -j"${jobs_per_package}" \
      >"${log_root}/${package}.log" 2>&1 &
    pids+=("$!")
    names+=("${package}")
  done

  for index in "${!pids[@]}"; do
    if wait "${pids[$index]}"; then
      echo "[done] ${names[$index]}"
    else
      echo "[failed] ${names[$index]} (see ${log_root}/${names[$index]}.log)" >&2
      failed=1
    fi
  done
  return "${failed}"
}

build_wave expat flatbuffers fmt fstrcmp liblzo2 libuuid nlohmann_json pcre2 sqlite3 tinyxml tinyxml2 nghttp2
build_wave crossguid
build_wave curl exiv2 spdlog taglib libdvdcss
build_wave libdvdread
build_wave libdvdnav

echo "Kodi HarmonyOS target dependency set completed."
