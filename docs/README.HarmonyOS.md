# AloeCodi for HarmonyOS

The AloeCodi HarmonyOS port initially uses the FFmpeg 6.1.2 build already validated by the VLC
HarmonyOS port. Rebuilding FFmpeg is intentionally not part of the first bootstrap.

## Prepare the FFmpeg prefix

Run from PowerShell:

```powershell
& .\tools\buildsteps\harmonyos\prepare-ffmpeg-prebuilt.ps1 `
  -SourceRoot E:\path\to\vlc-ohos-prefix\usr `
  -Destination E:\path\to\kodi-ohos-prebuilt\FFmpeg\arm64-v8a
```

The command copies the FFmpeg headers and every real shared-library filename, including
versioned SONAME entries. It uses `llvm-readelf` or `readelf` to recursively resolve
non-system `DT_NEEDED` entries from the supplied VLC prefix, then writes `manifest.json`
with SHA-256 hashes and the packaged/system dependency sets. An unresolved or ambiguous
dependency fails the command. Do not point release automation at the original VLC
directory; use the staged, immutable prefix.

## Validate the CMake import

The import does not use the supplied `.pc` files because they contain absolute paths from
the original Linux/WSL build host.

```powershell
cmake -S .\cmake\tests\harmonyos_ffmpeg `
  -B .\build\harmonyos-ffmpeg-probe `
  -DKODI_SOURCE_DIR=$PWD `
  -DKODI_OHOS_PREBUILT_ROOT=E:\path\to\kodi-ohos-prebuilt
```

`KODI_OHOS_PREBUILT_ROOT` accepts either the staged architecture prefix itself or a root
containing `FFmpeg/arm64-v8a`.

The configure probe intentionally needs no host compiler. To additionally compile the
FFmpeg 6 channel-layout compatibility API with Clang, run:

```powershell
clang++ -std=c++17 -c .\cmake\tests\harmonyos_ffmpeg\ffmpeg6_api_probe.cpp `
  -I E:\path\to\kodi-ohos-prebuilt\FFmpeg\arm64-v8a\include `
  -o .\build\ffmpeg6_api_probe.obj
```

The real AloeCodi configuration uses the same option. The HarmonyOS branch imports
`libavcodec`, `libavfilter`, `libavformat`, `libavutil`, `libswscale`, and `libswresample`
as shared-library targets and verifies the libavcodec 60/libavutil 58 ABI family.

## Build the bootstrap HAP

The first installable-project milestone is an ArkUI Stage application with a native N-API
bridge. The bridge links the staged FFmpeg build, includes `ohosavcodec.h`, and reports the
loaded FFmpeg/libavcodec versions on its first page.

```powershell
& .\tools\buildsteps\harmonyos\build-bootstrap-hap.ps1 `
  -VlcPrebuiltRoot E:\path\to\vlc-ohos-prefix\usr
```

The script prepares the recursive FFmpeg dependency closure, runs `ohpm` and Hvigor, and
verifies that the resulting archive contains the native bridge, versioned FFmpeg SONAMEs,
and `libc++_shared.so`. The artifact is written below `build/harmonyos/artifacts`.

The initial bootstrap artifact is deliberately unsigned. For the full AloeCodi GUI
package, use the Linux packaging script instead:

```bash
# Debug HAP (unsigned, sideload / local install)
./tools/buildsteps/harmonyos/build-kodi-hap.sh debug

# Release APP for App Gallery upload (signed)
./tools/buildsteps/harmonyos/build-kodi-hap.sh release
```

Release signing expects AloeCodi-specific materials under `.agents/`:

- `aloecodiRelease.p7b` (App Gallery provision profile for `com.aloereed.aloecodi`)
- `通用发布证书 (1).cer` (distribution certificate)
- `通用证书.p12` (keystore; alias `key`)
- `密码.txt` (plaintext keystore password, used only as a human reference)

Hvigor does not accept the plaintext keystore password directly. It decrypts the
ciphertexts in `build-profile.json5` against a DevEco `material/` directory that
must sit next to the `.p12`. The script reads the material path and the encrypted
store/key passwords from `tools/buildsteps/harmonyos/signing-config.env`, which
is gitignored. Copy `signing-config.env.example` to `signing-config.env`, set
`HARMONYOS_SIGNING_MATERIAL` to your DevEco material directory (which must sit
next to the `.p12`, identical to the one used when producing your ciphertexts)
and fill in your `HARMONYOS_STORE_PASSWORD_CIPHER` / `HARMONYOS_KEY_PASSWORD_CIPHER`.
Never commit `signing-config.env`; it contains your signing secrets.

Artifacts are written under `build/harmonyos/artifacts/`:

- `aloecodi-harmony-real-gui-debug-unsigned.hap`
- `aloecodi-harmony-release-signed.hap`
- `aloecodi-harmony-release.app` ← upload this to App Gallery
