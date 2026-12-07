# Builds a Release of Qt File Manager for Windows, bundles Qt with windeployqt,
# and makes:
#   dist\QtFileManager-<version>-win64.zip           portable, unzip and run
#   dist\QtFileManager-<version>-win64-setup.exe     installer (only if Inno Setup 6 is installed)
#
# Run from a normal PowerShell window in the repository folder:
#   powershell -ExecutionPolicy Bypass -File packaging\windows\build-release.ps1
#
# It finds Qt, MinGW, CMake and Ninja under C:\Qt (the Qt online installer layout).
# Override with -QtDir "C:\Qt\6.12.1\mingw_64" and/or -QtRoot "D:\Qt" if yours differ.

param(
    [string]$QtRoot = "C:\Qt",
    [string]$QtDir = "",
    [switch]$SkipInstaller
)

$ErrorActionPreference = "Stop"
$Repo = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path

# --- Locate the tool chain -------------------------------------------------
if (-not $QtDir) {
    $qtVersion = Get-ChildItem -Path $QtRoot -Directory -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -match '^6\.\d+(\.\d+)?$' } |
        Sort-Object { [version]$_.Name } | Select-Object -Last 1
    if (-not $qtVersion) { throw "No Qt 6 found in $QtRoot. Pass -QtDir C:\Qt\6.x.y\mingw_64" }
    $kit = Get-ChildItem -Path $qtVersion.FullName -Directory | Where-Object { $_.Name -like 'mingw*_64' } |
        Select-Object -First 1
    if (-not $kit) { throw "No MinGW kit in $($qtVersion.FullName). Pass -QtDir explicitly." }
    $QtDir = $kit.FullName
}
$windeployqt = Join-Path $QtDir "bin\windeployqt.exe"
if (-not (Test-Path $windeployqt)) { throw "windeployqt.exe not found in $QtDir\bin" }

$mingw = Get-ChildItem -Path (Join-Path $QtRoot "Tools") -Directory -Filter "mingw*_64" -ErrorAction SilentlyContinue |
    Sort-Object Name | Select-Object -Last 1
if (-not $mingw) { throw "MinGW not found in $QtRoot\Tools (install it with the Qt Maintenance Tool)" }

$extraPath = @("$QtDir\bin", "$($mingw.FullName)\bin")
foreach ($tool in @("CMake_64\bin", "Ninja")) {
    $p = Join-Path $QtRoot "Tools\$tool"
    if (Test-Path $p) { $extraPath += $p }
}
$env:PATH = ($extraPath -join ";") + ";" + $env:PATH

$cmakeText = Get-Content (Join-Path $Repo "CMakeLists.txt") -Raw
if ($cmakeText -notmatch 'project\(QtFileManager VERSION ([0-9.]+)') { throw "Version not found in CMakeLists.txt" }
$Version = $Matches[1]

Write-Host "==> Qt File Manager $Version"
Write-Host "    Qt:    $QtDir"
Write-Host "    MinGW: $($mingw.FullName)"

# --- Build -------------------------------------------------------------------
$build = Join-Path $Repo "build-release"
$generator = if (Get-Command ninja -ErrorAction SilentlyContinue) { "Ninja" } else { "MinGW Makefiles" }
cmake -S $Repo -B $build -G $generator -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$QtDir" `
      -DQFM_BUILD_TESTS=OFF -DQFM_BUILD_BENCHMARKS=OFF
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed" }
cmake --build $build --parallel
if ($LASTEXITCODE -ne 0) { throw "Build failed" }

# --- Bundle Qt ---------------------------------------------------------------
$dist = Join-Path $Repo "dist"
$stage = Join-Path $dist "QtFileManager"
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
New-Item -ItemType Directory -Path $stage | Out-Null
Copy-Item (Join-Path $build "qfilemanager.exe") $stage

& $windeployqt --release --compiler-runtime --no-translations --no-system-d3d-compiler --no-opengl-sw `
    (Join-Path $stage "qfilemanager.exe")
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed" }

# Only the SQLite driver is used; the others need client libraries we don't ship.
$sqlDrivers = Join-Path $stage "sqldrivers"
if (Test-Path $sqlDrivers) {
    Get-ChildItem $sqlDrivers -Filter "*.dll" | Where-Object { $_.Name -notlike "qsqlite*" } | Remove-Item -Force
}
Copy-Item (Join-Path $Repo "README.md") $stage
$manual = Join-Path $Repo "docs\user-manual.md"
if (Test-Path $manual) { Copy-Item $manual $stage }

# --- Portable zip ------------------------------------------------------------
$zip = Join-Path $dist "QtFileManager-$Version-win64.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path $stage -DestinationPath $zip
Write-Host "==> Portable zip: $zip"

# --- Installer (Inno Setup 6) ------------------------------------------------
if ($SkipInstaller) { return }
$iscc = @(
    "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
    "$env:ProgramFiles\Inno Setup 6\ISCC.exe",
    "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe"
) | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
if (-not $iscc) {
    Write-Host "==> Inno Setup 6 not found, so no installer was made."
    Write-Host "    Install it from https://jrsoftware.org/isinfo.php (or: winget install JRSoftware.InnoSetup) and run again."
    return
}
& $iscc "/DAppVersion=$Version" "/DSourceDir=$stage" "/DOutputDir=$dist" (Join-Path $PSScriptRoot "installer.iss")
if ($LASTEXITCODE -ne 0) { throw "Inno Setup failed" }
Write-Host "==> Installer: $(Join-Path $dist "QtFileManager-$Version-win64-setup.exe")"
