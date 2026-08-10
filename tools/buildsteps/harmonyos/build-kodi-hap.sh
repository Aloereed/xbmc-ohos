#!/usr/bin/env bash

set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
repository_root="$(cd "${script_dir}/../../.." && pwd)"
build_root="${repository_root}/build/harmonyos"
kodi_build="${build_root}/kodi"
depends_root="${build_root}/depends/aarch64-linux-musl-debug"
project_template="${repository_root}/tools/harmonyos/project"
package_root="${build_root}/project-kodi"
artifact_root="${build_root}/artifacts"
artifact="${artifact_root}/kodi-harmony-real-gui-debug-unsigned.hap"
hvigor_user_home="${build_root}/hvigor-user-home"
command_line_tools="${OHOS_COMMAND_LINE_TOOLS:-${HOME}/command-line-tools}"
sdk_native="${command_line_tools}/sdk/default/openharmony/native"
readelf_tool="${sdk_native}/llvm/bin/llvm-readelf"
strip_tool="${sdk_native}/llvm/bin/llvm-strip"
ohpm="${command_line_tools}/bin/ohpm"
hvigor="${command_line_tools}/bin/hvigorw"

for required in \
  "${project_template}" \
  "${depends_root}/lib" \
  "${readelf_tool}" \
  "${strip_tool}" \
  "${ohpm}" \
  "${hvigor}"; do
  if [[ ! -e "${required}" ]]; then
    echo "Missing required HarmonyOS build input: ${required}" >&2
    exit 1
  fi
done

cmake --build "${kodi_build}" --target harmony-bundle -j"$(nproc)"

cmake -E remove_directory "${package_root}"
cmake -E make_directory "${package_root}"
cmake -E copy_directory "${project_template}" "${package_root}"

app_media="${package_root}/AppScope/resources/base/media"
entry_media="${package_root}/entry/src/main/resources/base/media"
native_lib_dir="${package_root}/entry/libs/arm64-v8a"
rawfile_dir="${package_root}/entry/src/main/resources/rawfile"
runtime_archive="${rawfile_dir}/kodi-runtime.tar"
cmake -E make_directory "${app_media}" "${entry_media}" "${native_lib_dir}" "${rawfile_dir}"
cmake -E copy "${repository_root}/media/icon256x256.png" "${app_media}/app_icon.png"
cmake -E copy "${repository_root}/media/icon256x256.png" "${entry_media}/app_icon.png"
cmake -E copy "${repository_root}/media/icon256x256.png" "${entry_media}/startIcon.png"
tar --format=ustar --dereference -cf "${runtime_archive}" \
  -C "${kodi_build}/harmony-bundle/data" .

runtime_entries="$(tar -tf "${runtime_archive}")"
for required_runtime_entry in \
  ./system/settings/settings.xml \
  ./addons/skin.estuary/addon.xml \
  ./addons/skin.estuary/media/Textures.xbt; do
  if ! grep -Fxq "${required_runtime_entry}" <<<"${runtime_entries}"; then
    echo "Runtime archive verification failed; missing entry: ${required_runtime_entry}" >&2
    exit 1
  fi
done

cmake -E copy "${kodi_build}/harmony-bundle/lib/libkodi.so" "${native_lib_dir}/libkodi.so"
"${strip_tool}" --strip-unneeded "${native_lib_dir}/libkodi.so"

declare -A visited=()
queue=("${native_lib_dir}/libkodi.so")
while ((${#queue[@]})); do
  current="${queue[0]}"
  queue=("${queue[@]:1}")
  while IFS= read -r needed; do
    [[ -n "${needed}" ]] || continue
    [[ -z "${visited[${needed}]+x}" ]] || continue
    visited["${needed}"]=1

    dependency="${depends_root}/lib/${needed}"
    if [[ -f "${dependency}" ]]; then
      cmake -E copy "${dependency}" "${native_lib_dir}/${needed}"
      queue+=("${native_lib_dir}/${needed}")
      continue
    fi

    if [[ -f "${sdk_native}/sysroot/usr/lib/aarch64-linux-ohos/${needed}" ||
          -f "${sdk_native}/sysroot/usr/lib/${needed}" ]]; then
      continue
    fi

    echo "Unresolved native dependency: ${needed} (required by ${current})" >&2
    exit 1
  done < <("${readelf_tool}" -d "${current}" | sed -n 's/.*Shared library: \[\([^]]*\)\].*/\1/p')
done

mkdir -p "${artifact_root}"
export HVIGOR_USER_HOME="${hvigor_user_home}"
(
  cd "${package_root}"
  "${ohpm}" install --all
  "${hvigor}" --mode module -p module=entry@default -p product=default \
    -p buildMode=debug assembleHap --no-daemon
)

built_hap="$(find "${package_root}/entry/build" -type f -name '*.hap' -printf '%T@ %p\n' |
  sort -nr | head -n1 | cut -d' ' -f2-)"
if [[ -z "${built_hap}" ]]; then
  echo "Hvigor completed without producing a HAP" >&2
  exit 1
fi
cmake -E copy "${built_hap}" "${artifact}"

entries="$(unzip -Z1 "${artifact}")"
for required_entry in \
  module.json \
  libs/arm64-v8a/libkodi.so \
  resources/rawfile/kodi-runtime.tar; do
  if ! grep -Fxq "${required_entry}" <<<"${entries}"; then
    echo "HAP verification failed; missing entry: ${required_entry}" >&2
    exit 1
  fi
done

while IFS= read -r library; do
  entry="libs/arm64-v8a/$(basename "${library}")"
  if ! grep -Fxq "${entry}" <<<"${entries}"; then
    echo "HAP verification failed; missing staged library: ${entry}" >&2
    exit 1
  fi
done < <(find "${native_lib_dir}" -maxdepth 1 -type f -name '*.so*' | sort)

echo "HAP: ${artifact}"
echo "Size: $(stat -c '%s' "${artifact}") bytes"
echo "SHA256: $(sha256sum "${artifact}" | cut -d' ' -f1)"
