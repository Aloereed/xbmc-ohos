#!/usr/bin/env bash

set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
repository_root="$(cd "${script_dir}/../../.." && pwd)"
source_prefix="${1:-${SMBCLIENT_OHOS_PREFIX:-}}"
destination="${2:-${repository_root}/build/harmonyos/depends/aarch64-linux-musl-debug}"

if [[ -z "${source_prefix}" ]]; then
  echo "Usage: $0 <libsmbclient-client-prefix> [kodi-depends-prefix]" >&2
  echo "The source prefix must contain include/libsmbclient.h and lib/libsmbclient.so." >&2
  exit 2
fi

for required in \
  "${source_prefix}/include/libsmbclient.h" \
  "${source_prefix}/lib/libsmbclient.so"; do
  if [[ ! -f "${required}" ]]; then
    echo "Missing libsmbclient client-bundle input: ${required}" >&2
    exit 1
  fi
done

cmake -E make_directory "${destination}/include" "${destination}/lib"
cmake -E copy_directory "${source_prefix}/include" "${destination}/include"
cmake -E copy_directory "${source_prefix}/lib" "${destination}/lib"

library_count="$(find "${source_prefix}/lib" -maxdepth 1 -type f -name '*.so*' | wc -l)"
echo "Imported HarmonyOS libsmbclient client bundle: ${library_count} libraries"
echo "Destination: ${destination}"
