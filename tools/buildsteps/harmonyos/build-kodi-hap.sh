#!/usr/bin/env bash

set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
repository_root="$(cd "${script_dir}/../../.." && pwd)"
build_root="${repository_root}/build/harmonyos"
core_build="${build_root}/kodi"
depends_root="${build_root}/depends/aarch64-linux-musl-debug"
project_template="${repository_root}/tools/harmonyos/project"
package_root="${build_root}/project-aloecodi"
artifact_root="${build_root}/artifacts"
signing_root="${build_root}/signing"
hvigor_user_home="${build_root}/hvigor-user-home"
command_line_tools="${OHOS_COMMAND_LINE_TOOLS:-${HOME}/command-line-tools}"
sdk_native="${command_line_tools}/sdk/default/openharmony/native"
readelf_tool="${sdk_native}/llvm/bin/llvm-readelf"
strip_tool="${sdk_native}/llvm/bin/llvm-strip"
ohpm="${command_line_tools}/bin/ohpm"
hvigor="${command_line_tools}/bin/hvigorw"

# debug | release  — release produces a signed App Gallery .app package
build_mode="${1:-${HARMONYOS_BUILD_MODE:-debug}}"
build_mode="$(echo "${build_mode}" | tr '[:upper:]' '[:lower:]')"
case "${build_mode}" in
  debug|release) ;;
  *)
    echo "Usage: $0 [debug|release]" >&2
    exit 1
    ;;
esac

# Signing materials live under .agents (gitignored, not committed).
agents_dir="${repository_root}/.agents"
cert_file="${agents_dir}/通用发布证书 (1).cer"
profile_file="${agents_dir}/aloecodiRelease.p7b"
store_source="${agents_dir}/通用证书.p12"
# Sensitive signing configuration lives in signing-config.env (gitignored).
# Copy signing-config.env.example to signing-config.env and fill in your values:
#   HARMONYOS_SIGNING_MATERIAL        DevEco material/ dir next to the .p12
#   HARMONYOS_STORE_PASSWORD_CIPHER   DevEco-encrypted store password
#   HARMONYOS_KEY_PASSWORD_CIPHER     DevEco-encrypted key password
#   HARMONYOS_KEY_ALIAS               key alias inside the .p12 (default: key)
signing_config="${script_dir}/signing-config.env"
if [[ -f "${signing_config}" ]]; then
  # shellcheck disable=SC1090
  source "${signing_config}"
fi
material_source="${HARMONYOS_SIGNING_MATERIAL:-}"
store_password_cipher="${HARMONYOS_STORE_PASSWORD_CIPHER:-}"
key_password_cipher="${HARMONYOS_KEY_PASSWORD_CIPHER:-}"
key_alias="${HARMONYOS_KEY_ALIAS:-key}"

if [[ "${build_mode}" == "release" ]]; then
  artifact_hap="${artifact_root}/aloecodi-harmony-release-signed.hap"
  artifact_app="${artifact_root}/aloecodi-harmony-release.app"
else
  artifact_hap="${artifact_root}/aloecodi-harmony-real-gui-debug-unsigned.hap"
  artifact_app=""
fi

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

if [[ "${build_mode}" == "release" ]]; then
  if [[ -z "${material_source}" || -z "${store_password_cipher}" || -z "${key_password_cipher}" ]]; then
    echo "Release signing requires signing-config.env with HARMONYOS_SIGNING_MATERIAL," >&2
    echo "HARMONYOS_STORE_PASSWORD_CIPHER and HARMONYOS_KEY_PASSWORD_CIPHER set." >&2
    echo "See ${script_dir}/signing-config.env.example." >&2
    exit 1
  fi
  for required in \
    "${cert_file}" \
    "${profile_file}" \
    "${store_source}" \
    "${material_source}/fd" \
    "${material_source}/ac" \
    "${material_source}/ce"; do
    if [[ ! -e "${required}" ]]; then
      echo "Missing required release signing input: ${required}" >&2
      exit 1
    fi
  done
fi

cmake --build "${core_build}" --target harmony-bundle -j"$(nproc)"

cmake -E remove_directory "${package_root}"
cmake -E make_directory "${package_root}"
cmake -E copy_directory "${project_template}" "${package_root}"

app_media="${package_root}/AppScope/resources/base/media"
entry_media="${package_root}/entry/src/main/resources/base/media"
native_lib_dir="${package_root}/entry/libs/arm64-v8a"
rawfile_dir="${package_root}/entry/src/main/resources/rawfile"
runtime_archive="${rawfile_dir}/aloecodi-runtime.tar"
runtime_stage="${package_root}/runtime"
runtime_media="${runtime_stage}/media"
runtime_skin_resources="${runtime_stage}/addons/skin.estuary/resources"
runtime_core_en="${runtime_stage}/addons/resource.language.en_gb/resources/strings.po"
runtime_core_zh="${runtime_stage}/addons/resource.language.zh_cn/resources/strings.po"
runtime_skin_en="${runtime_stage}/addons/skin.estuary/language/resource.language.en_gb/strings.po"
runtime_skin_zh="${runtime_stage}/addons/skin.estuary/language/resource.language.zh_cn/strings.po"
cmake -E make_directory "${app_media}" "${entry_media}" "${native_lib_dir}" "${rawfile_dir}"
cmake -E copy "${repository_root}/tools/harmonyos/assets/aloecodi-app-icon.png" \
  "${app_media}/app_icon.png"
cmake -E copy "${repository_root}/tools/harmonyos/assets/aloecodi-app-icon.png" \
  "${entry_media}/app_icon.png"
cmake -E copy "${repository_root}/tools/harmonyos/assets/aloecodi-brand-logo.png" \
  "${entry_media}/startIcon.png"
cmake -E copy_directory "${core_build}/harmony-bundle/data" "${runtime_stage}"

# Replace visible upstream branding only in the HarmonyOS runtime staging tree.
# The shared source media stays untouched for every other platform.
cmake -E remove "${runtime_media}/splash.jpg"
cmake -E copy "${repository_root}/tools/harmonyos/assets/aloecodi-splash.png" \
  "${runtime_media}/splash.png"
cmake -E copy "${repository_root}/tools/harmonyos/assets/aloecodi-splash.png" \
  "${runtime_media}/applaunch_screen.png"
cmake -E copy "${repository_root}/tools/harmonyos/assets/aloecodi-splash.png" \
  "${runtime_media}/banner.png"
cmake -E copy "${repository_root}/tools/harmonyos/assets/aloecodi-vendor-logo.png" \
  "${runtime_media}/vendor_logo.png"
cmake -E copy "${repository_root}/tools/harmonyos/assets/aloecodi-runtime-vendor-icon.png" \
  "${runtime_media}/vendor_icon.png"
cmake -E copy "${repository_root}/tools/harmonyos/assets/aloecodi-runtime-icon256.png" \
  "${runtime_media}/icon256x256.png"
cmake -E copy "${repository_root}/tools/harmonyos/assets/aloecodi-runtime-icon256.png" \
  "${runtime_skin_resources}/icon.png"
python3 "${repository_root}/tools/buildsteps/harmonyos/rebrand-po.py" --english \
  "${runtime_core_en}" "${runtime_skin_en}"
python3 "${repository_root}/tools/buildsteps/harmonyos/rebrand-po.py" \
  "${runtime_core_zh}" "${runtime_skin_zh}"
tar --format=ustar --dereference -cf "${runtime_archive}" \
  -C "${runtime_stage}" .

runtime_entries="$(tar -tf "${runtime_archive}")"
for required_runtime_entry in \
  ./system/settings/settings.xml \
  ./addons/skin.estuary/addon.xml \
  ./addons/skin.estuary/media/Textures.xbt \
  ./addons/skin.estuary/resources/icon.png \
  ./media/splash.png \
  ./media/vendor_logo.png \
  ./media/vendor_icon.png \
  ./media/icon256x256.png; do
  if ! grep -Fxq "${required_runtime_entry}" <<<"${runtime_entries}"; then
    echo "Runtime archive verification failed; missing entry: ${required_runtime_entry}" >&2
    exit 1
  fi
done

cmake -E copy "${core_build}/harmony-bundle/lib/libaloecodi.so" \
  "${native_lib_dir}/libaloecodi.so"
"${strip_tool}" --strip-unneeded "${native_lib_dir}/libaloecodi.so"

declare -A visited=()
queue=("${native_lib_dir}/libaloecodi.so")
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

if [[ "${build_mode}" == "release" ]]; then
  # Stage signing material next to the keystore so hvigor can decrypt passwords.
  cmake -E remove_directory "${signing_root}"
  cmake -E make_directory "${signing_root}"
  cmake -E copy "${cert_file}" "${signing_root}/release.cer"
  cmake -E copy "${profile_file}" "${signing_root}/aloecodiRelease.p7b"
  cmake -E copy "${store_source}" "${signing_root}/tongyong.p12"
  cmake -E copy_directory "${material_source}" "${signing_root}/material"

  # Mirror mpc-qt release packaging: wire signingConfigs into build-profile.json5
  # and run assembleApp so Hvigor emits a signed .app for App Gallery upload.
  python3 - "${package_root}/build-profile.json5" \
    "${signing_root}/release.cer" \
    "${signing_root}/aloecodiRelease.p7b" \
    "${signing_root}/tongyong.p12" \
    "${key_alias}" \
    "${key_password_cipher}" \
    "${store_password_cipher}" <<'PY'
import json
import pathlib
import re
import sys

profile_path = pathlib.Path(sys.argv[1])
certpath, profile, store_file, key_alias, key_password, store_password = sys.argv[2:8]
text = profile_path.read_text(encoding="utf-8")
# Strip JSON5 trailing commas so the stdlib parser can load the template.
text = re.sub(r",(\s*[}\]])", r"\1", text)
data = json.loads(text)
data["app"]["signingConfigs"] = [
    {
        "name": "default",
        "type": "HarmonyOS",
        "material": {
            "certpath": certpath,
            "keyAlias": key_alias,
            "keyPassword": key_password,
            "profile": profile,
            "signAlg": "SHA256withECDSA",
            "storeFile": store_file,
            "storePassword": store_password,
        },
    }
]
for product in data["app"].get("products", []):
    if product.get("name") == "default":
        product["signingConfig"] = "default"
profile_path.write_text(json.dumps(data, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
print(f"Configured release signing in {profile_path}")
PY
fi

mkdir -p "${artifact_root}"
export HVIGOR_USER_HOME="${hvigor_user_home}"
(
  cd "${package_root}"
  "${ohpm}" install --all
  if [[ "${build_mode}" == "release" ]]; then
    # Project-level assembleApp produces the App Gallery upload package (.app)
    # and signed HAP, matching mpc-qt's release packaging path.
    "${hvigor}" --mode project -p product=default \
      -p buildMode=release assembleApp --no-daemon
  else
    "${hvigor}" --mode module -p module=entry@default -p product=default \
      -p buildMode=debug assembleHap --no-daemon
  fi
)

if [[ "${build_mode}" == "release" ]]; then
  built_hap="$(find "${package_root}" -type f \( -name '*-signed.hap' -o -name 'entry-default-signed.hap' \) -printf '%T@ %p\n' |
    sort -nr | head -n1 | cut -d' ' -f2-)"
  built_app="$(find "${package_root}" -type f \( -name '*-signed.app' -o -name '*.app' \) ! -name '*-unsigned.app' -printf '%T@ %p\n' |
    sort -nr | head -n1 | cut -d' ' -f2-)"
  if [[ -z "${built_hap}" ]]; then
    echo "Hvigor completed without producing a signed HAP" >&2
    exit 1
  fi
  if [[ -z "${built_app}" ]]; then
    echo "Hvigor completed without producing a signed APP" >&2
    exit 1
  fi
  cmake -E copy "${built_hap}" "${artifact_hap}"
  cmake -E copy "${built_app}" "${artifact_app}"
else
  built_hap="$(find "${package_root}/entry/build" -type f -name '*.hap' -printf '%T@ %p\n' |
    sort -nr | head -n1 | cut -d' ' -f2-)"
  if [[ -z "${built_hap}" ]]; then
    echo "Hvigor completed without producing a HAP" >&2
    exit 1
  fi
  cmake -E copy "${built_hap}" "${artifact_hap}"
fi

entries="$(unzip -Z1 "${artifact_hap}")"
for required_entry in \
  module.json \
  libs/arm64-v8a/libaloecodi.so \
  resources/rawfile/aloecodi-runtime.tar; do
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

if [[ "${build_mode}" == "release" ]]; then
  # HarmonyOS stores the signature outside the plain zip entry list; use the
  # official verifier instead of grepping for META-INF / profile.p7b names.
  sign_tool="${command_line_tools}/sdk/default/openharmony/toolchains/lib/hap-sign-tool.jar"
  verify_dir="${build_root}/verify-release"
  cmake -E remove_directory "${verify_dir}"
  cmake -E make_directory "${verify_dir}"
  if [[ ! -f "${sign_tool}" ]]; then
    echo "Missing hap-sign-tool.jar: ${sign_tool}" >&2
    exit 1
  fi
  if ! java -jar "${sign_tool}" verify-app \
      -inFile "${artifact_hap}" \
      -outCertChain "${verify_dir}/hap-cert.cer" \
      -outProfile "${verify_dir}/hap-profile.p7b"; then
    echo "Signed HAP failed hap-sign-tool verify-app" >&2
    exit 1
  fi
  app_entries="$(unzip -Z1 "${artifact_app}" 2>/dev/null || true)"
  if [[ -z "${app_entries}" ]]; then
    echo "APP verification failed; not a readable archive: ${artifact_app}" >&2
    exit 1
  fi
  if ! grep -Eiq 'pack\.info|\.hap$' <<<"${app_entries}"; then
    echo "APP verification failed; missing pack.info or nested HAP" >&2
    exit 1
  fi
  if ! java -jar "${sign_tool}" verify-app \
      -inFile "${artifact_app}" \
      -outCertChain "${verify_dir}/app-cert.cer" \
      -outProfile "${verify_dir}/app-profile.p7b"; then
    echo "Signed APP failed hap-sign-tool verify-app" >&2
    exit 1
  fi
fi

echo "Mode: ${build_mode}"
echo "HAP: ${artifact_hap}"
echo "HAP size: $(stat -c '%s' "${artifact_hap}") bytes"
echo "HAP SHA256: $(sha256sum "${artifact_hap}" | cut -d' ' -f1)"
if [[ -n "${artifact_app}" ]]; then
  echo "APP: ${artifact_app}"
  echo "APP size: $(stat -c '%s' "${artifact_app}") bytes"
  echo "APP SHA256: $(sha256sum "${artifact_app}" | cut -d' ' -f1)"
fi
