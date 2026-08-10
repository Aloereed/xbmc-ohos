[CmdletBinding()]
param(
  [string]$DevEcoRoot = 'C:\Program Files\Huawei\DevEco Studio',
  [Parameter(Mandatory = $true)]
  [string]$VlcPrebuiltRoot,
  [ValidateSet('debug', 'release')]
  [string]$BuildMode = 'debug'
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$repositoryRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..\..')).Path
$templateRoot = Join-Path $repositoryRoot 'tools\harmonyos\project'
$buildRoot = Join-Path $repositoryRoot 'build\harmonyos'
$packageRoot = Join-Path $buildRoot 'project-aloecodi-bootstrap'
$prebuiltRoot = Join-Path $buildRoot 'prebuilt\FFmpeg\arm64-v8a'
$artifactRoot = Join-Path $buildRoot 'artifacts'
$hvigor = Join-Path $DevEcoRoot 'tools\hvigor\bin\hvigorw.bat'
$ohpm = Join-Path $DevEcoRoot 'tools\ohpm\bin\ohpm.bat'
$nodeHome = Join-Path $DevEcoRoot 'tools\node'
$javaHome = Join-Path $DevEcoRoot 'jbr'
$nativeSdk = Join-Path $DevEcoRoot 'sdk\default\openharmony\native'

foreach ($requiredPath in @($templateRoot, $hvigor, $ohpm, $nodeHome, $javaHome, $nativeSdk)) {
  if (-not (Test-Path -LiteralPath $requiredPath)) {
    throw "Required HarmonyOS build input is missing: $requiredPath"
  }
}

New-Item -ItemType Directory -Force -Path $packageRoot, $artifactRoot | Out-Null
Copy-Item -Path (Join-Path $templateRoot '*') -Destination $packageRoot -Recurse -Force

& (Join-Path $PSScriptRoot 'prepare-ffmpeg-prebuilt.ps1') `
  -SourceRoot $VlcPrebuiltRoot -Destination $prebuiltRoot
if ($LASTEXITCODE -ne 0) {
  throw "Preparing the FFmpeg OHOS dependency closure failed with exit code $LASTEXITCODE."
}

$appMedia = Join-Path $packageRoot 'AppScope\resources\base\media'
$entryMedia = Join-Path $packageRoot 'entry\src\main\resources\base\media'
New-Item -ItemType Directory -Force -Path $appMedia, $entryMedia | Out-Null
$icon = Join-Path $repositoryRoot 'tools\harmonyos\assets\aloecodi-app-icon.png'
$brandLogo = Join-Path $repositoryRoot 'tools\harmonyos\assets\aloecodi-brand-logo.png'
Copy-Item -LiteralPath $icon -Destination (Join-Path $appMedia 'app_icon.png') -Force
Copy-Item -LiteralPath $icon -Destination (Join-Path $entryMedia 'app_icon.png') -Force
Copy-Item -LiteralPath $brandLogo -Destination (Join-Path $entryMedia 'startIcon.png') -Force

$hapLibraryDirectory = Join-Path $packageRoot 'entry\libs\arm64-v8a'
New-Item -ItemType Directory -Force -Path $hapLibraryDirectory | Out-Null
Get-ChildItem (Join-Path $prebuiltRoot 'lib') -File |
  Copy-Item -Destination $hapLibraryDirectory -Force

$env:NODE_HOME = $nodeHome
$env:JAVA_HOME = $javaHome
$env:DEVECO_SDK_HOME = Join-Path $DevEcoRoot 'sdk'
$env:OHOS_SDK_HOME = Join-Path $DevEcoRoot 'sdk\default\openharmony'
$env:KODI_OHOS_PREBUILT_ROOT = $prebuiltRoot
$env:PATH = "$nodeHome;$javaHome\bin;$nativeSdk\build-tools\cmake\bin;$env:PATH"

Push-Location $packageRoot
try {
  & $ohpm install --all
  if ($LASTEXITCODE -ne 0) {
    throw "ohpm install failed with exit code $LASTEXITCODE."
  }

  & $hvigor --mode module -p module=entry@default -p product=default `
    -p buildMode=$BuildMode assembleHap --no-daemon
  if ($LASTEXITCODE -ne 0) {
    throw "Hvigor assembleHap failed with exit code $LASTEXITCODE."
  }
}
finally {
  Pop-Location
}

$hap = Get-ChildItem (Join-Path $packageRoot 'entry\build') -Recurse -File -Filter '*.hap' |
  Sort-Object LastWriteTimeUtc -Descending |
  Select-Object -First 1
if (-not $hap) {
  throw 'Hvigor completed without producing a HAP.'
}

$artifactName = "aloecodi-harmony-bootstrap-$BuildMode-unsigned.hap"
$artifact = Join-Path $artifactRoot $artifactName
Copy-Item -LiteralPath $hap.FullName -Destination $artifact -Force

Add-Type -AssemblyName System.IO.Compression.FileSystem
$archive = [System.IO.Compression.ZipFile]::OpenRead($artifact)
try {
  $entries = @($archive.Entries.FullName)
  $requiredEntries = @(
    'module.json',
    'libs/arm64-v8a/libaloecodi_harmony_bootstrap.so',
    'libs/arm64-v8a/libavcodec.so.60',
    'libs/arm64-v8a/libavutil.so.58',
    'libs/arm64-v8a/libc++_shared.so'
  )
  foreach ($requiredEntry in $requiredEntries) {
    if ($requiredEntry -notin $entries) {
      throw "HAP verification failed; missing entry: $requiredEntry"
    }
  }
}
finally {
  $archive.Dispose()
}

$artifactHash = (Get-FileHash -LiteralPath $artifact -Algorithm SHA256).Hash.ToLowerInvariant()
$artifactInfo = Get-Item -LiteralPath $artifact
Write-Host "HAP: $($artifactInfo.FullName)"
Write-Host "Size: $($artifactInfo.Length) bytes"
Write-Host "SHA256: $artifactHash"
