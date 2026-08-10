[CmdletBinding()]
param(
  [Parameter(Mandatory = $true)]
  [string]$SourceRoot,

  [Parameter(Mandatory = $true)]
  [string]$Destination,

  [ValidateSet('arm64-v8a')]
  [string]$Architecture = 'arm64-v8a',

  [switch]$SkipDependencyClosure
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$sourceBase = (Resolve-Path -LiteralPath $SourceRoot).Path
$candidatePaths = @(
  $sourceBase,
  (Join-Path $sourceBase "FFmpeg\$Architecture")
)
$ffmpegSource = $candidatePaths |
  Where-Object {
    Test-Path -LiteralPath (Join-Path $_ 'include\libavcodec\ohosavcodec.h') -PathType Leaf
  } |
  Select-Object -First 1

if (-not $ffmpegSource) {
  throw "No FFmpeg OHOS prefix found below '$sourceBase'."
}

$destinationBase = [System.IO.Path]::GetFullPath($Destination)
$includeDestination = Join-Path $destinationBase 'include'
$libraryDestination = Join-Path $destinationBase 'lib'
New-Item -ItemType Directory -Force -Path $includeDestination, $libraryDestination | Out-Null

Copy-Item -Path (Join-Path $ffmpegSource 'include\*') -Destination $includeDestination -Recurse -Force

$libraryPatterns = @(
  'libavcodec.so*',
  'libavfilter.so*',
  'libavformat.so*',
  'libavutil.so*',
  'libswresample.so*',
  'libswscale.so*'
)
foreach ($pattern in $libraryPatterns) {
  $matches = @(Get-ChildItem -Path (Join-Path $ffmpegSource "lib\$pattern") -File -ErrorAction SilentlyContinue)
  if (-not $matches) {
    throw "Required FFmpeg library pattern is missing: $pattern"
  }
  $matches | Copy-Item -Destination $libraryDestination -Force
}

$systemLibraries = [System.Collections.Generic.HashSet[string]]::new(
  [System.StringComparer]::Ordinal
)
@(
  'libc.so',
  'libdl.so',
  'libm.so',
  'libpthread.so',
  'librt.so',
  'libhilog_ndk.z.so',
  'libnative_media_codecbase.so',
  'libnative_media_core.so',
  'libnative_media_vdec.so',
  'libnative_media_venc.so',
  'libnative_window.so'
) | ForEach-Object { $null = $systemLibraries.Add($_) }

$packagedDependencies = [System.Collections.Generic.HashSet[string]]::new(
  [System.StringComparer]::Ordinal
)
$observedSystemLibraries = [System.Collections.Generic.HashSet[string]]::new(
  [System.StringComparer]::Ordinal
)

if (-not $SkipDependencyClosure) {
  $readElf = Get-Command llvm-readelf, readelf -ErrorAction SilentlyContinue | Select-Object -First 1
  if (-not $readElf) {
    throw 'llvm-readelf or readelf is required to close the FFmpeg DT_NEEDED dependency graph.'
  }

  $queue = [System.Collections.Generic.Queue[string]]::new()
  Get-ChildItem -LiteralPath $libraryDestination -File |
    Where-Object Name -Like '*.so*' |
    ForEach-Object { $queue.Enqueue($_.FullName) }
  $inspected = [System.Collections.Generic.HashSet[string]]::new(
    [System.StringComparer]::OrdinalIgnoreCase
  )

  while ($queue.Count -gt 0) {
    $library = $queue.Dequeue()
    if (-not $inspected.Add($library)) {
      continue
    }

    $dynamicSection = & $readElf.Source -d $library 2>&1
    if ($LASTEXITCODE -ne 0) {
      throw "Failed to inspect ELF dependencies: $library"
    }

    foreach ($line in $dynamicSection) {
      if ($line -notmatch 'Shared library: \[(?<name>[^\]]+)\]') {
        continue
      }

      $needed = $Matches.name
      if ($systemLibraries.Contains($needed)) {
        $null = $observedSystemLibraries.Add($needed)
        continue
      }

      $neededDestination = Join-Path $libraryDestination $needed
      if (-not (Test-Path -LiteralPath $neededDestination -PathType Leaf)) {
        $candidates = @(Get-ChildItem -LiteralPath $sourceBase -Recurse -File -Filter $needed)
        if (-not $candidates) {
          throw "Unresolved non-system DT_NEEDED entry '$needed' required by '$library'."
        }

        $hashes = @($candidates | ForEach-Object {
          (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash
        } | Sort-Object -Unique)
        if ($hashes.Count -ne 1) {
          $candidateList = ($candidates.FullName -join "`n  ")
          throw "Ambiguous dependency '$needed' has different binaries:`n  $candidateList"
        }

        Copy-Item -LiteralPath $candidates[0].FullName -Destination $neededDestination -Force
      }

      $null = $packagedDependencies.Add($needed)
      $queue.Enqueue($neededDestination)
    }
  }
}

$files = Get-ChildItem -LiteralPath $destinationBase -Recurse -File | Where-Object Name -ne 'manifest.json'
$manifestFiles = @(foreach ($file in $files) {
  [ordered]@{
    path = [System.IO.Path]::GetRelativePath($destinationBase, $file.FullName).Replace('\', '/')
    size = $file.Length
    sha256 = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
  }
})

$manifest = [ordered]@{
  schema = 1
  component = 'ffmpeg-ohos'
  architecture = $Architecture
  ffmpegVersion = 'n6.1.2-47-ge5e8a49c9d'
  libavcodecVersion = '60.31.102'
  source = $ffmpegSource
  generatedAtUtc = [DateTime]::UtcNow.ToString('o')
  packagedDependencies = @($packagedDependencies | Sort-Object)
  systemDependencies = @($observedSystemLibraries | Sort-Object)
  files = @($manifestFiles)
}

$manifest | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $destinationBase 'manifest.json') -Encoding utf8NoBOM
Write-Host "Prepared FFmpeg OHOS prefix: $destinationBase"
Write-Host "Files: $($manifestFiles.Count)"
