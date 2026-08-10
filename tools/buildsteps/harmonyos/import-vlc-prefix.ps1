param(
  [Parameter(Mandatory = $true)]
  [string]$VlcUsrRoot,

  [Parameter(Mandatory = $true)]
  [string]$Destination,

  [Parameter(Mandatory = $true)]
  [string]$WslDestination,

  [string]$Abi = "arm64-v8a"
)

$ErrorActionPreference = "Stop"
$sourceRoot = (Resolve-Path -LiteralPath $VlcUsrRoot).Path
$destinationRoot = [System.IO.Path]::GetFullPath($Destination)
New-Item -ItemType Directory -Force -Path $destinationRoot | Out-Null

$components = Get-ChildItem -LiteralPath $sourceRoot -Directory | ForEach-Object {
  $abiRoot = Join-Path $_.FullName $Abi
  if (Test-Path -LiteralPath $abiRoot) {
    [pscustomobject]@{ Name = $_.Name; Root = $abiRoot }
  }
}

foreach ($component in $components) {
  foreach ($directory in @("include", "lib", "share")) {
    $source = Join-Path $component.Root $directory
    if (Test-Path -LiteralPath $source) {
      Copy-Item -LiteralPath $source -Destination $destinationRoot -Recurse -Force
    }
  }
}

$pkgConfigRoot = Join-Path $destinationRoot "lib\pkgconfig"
if (Test-Path -LiteralPath $pkgConfigRoot) {
  Get-ChildItem -LiteralPath $pkgConfigRoot -Filter "*.pc" -File | ForEach-Object {
    $content = Get-Content -LiteralPath $_.FullName -Raw
    $content = [regex]::Replace($content, '(?m)^prefix=.*$', "prefix=$WslDestination")
    $content = [regex]::Replace($content, '(?m)^libdir=.*$', 'libdir=${prefix}/lib')
    $content = [regex]::Replace($content, '(?m)^includedir=.*$', 'includedir=${prefix}/include')
    Set-Content -LiteralPath $_.FullName -Value $content -NoNewline
  }
}

$manifest = [ordered]@{
  source = $sourceRoot
  abi = $Abi
  destination = $destinationRoot
  components = @($components.Name)
  importedAtUtc = [DateTime]::UtcNow.ToString("o")
}
$manifest | ConvertTo-Json -Depth 3 | Set-Content -LiteralPath (Join-Path $destinationRoot "vlc-prefix-manifest.json")
Write-Host "Imported $($components.Count) VLC HarmonyOS dependency prefixes into $destinationRoot"
