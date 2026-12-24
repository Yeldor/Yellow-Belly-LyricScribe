<#
    Builds and zips the two public downloads.

        powershell -ExecutionPolicy Bypass -File package.ps1

    Produces in dist\ :
        LyricScribe-<ver>-Windows-CPU.zip   the main download - works anywhere
        LyricScribe-<ver>-Windows-CUDA.zip  optional fast build for NVIDIA users

    Both keep the JUCE splash screen (LS_JUCE_SPLASH defaults ON), which the free
    JUCE licence requires. Do not pass -DLS_JUCE_SPLASH=OFF for anything you
    distribute unless you hold a paid JUCE licence.
#>

$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot

# --- locate cmake -----------------------------------------------------------
$cmake = "cmake"
if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
    $vs = "$env:ProgramFiles\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
    if (-not (Test-Path $vs)) { throw "CMake not found. Install it or use the VS 2022 bundled copy." }
    $cmake = $vs
}

$version = (Select-String -Path CMakeLists.txt -Pattern 'project\(LyricScribe VERSION ([0-9.]+)').Matches[0].Groups[1].Value
Write-Host "Packaging LyricScribe $version" -ForegroundColor Cyan

$dist = Join-Path $PSScriptRoot "dist"
New-Item -ItemType Directory -Force $dist | Out-Null

function Build-Variant {
    param([string]$Backend, [string]$BuildDir, [string]$Label)

    Write-Host "`n=== $Label ===" -ForegroundColor Cyan
    & $cmake -B $BuildDir -G "Visual Studio 17 2022" -A x64 "-DLS_BACKEND=$Backend"
    if ($LASTEXITCODE -ne 0) { throw "configure failed for $Backend" }
    & $cmake --build $BuildDir --config Release --target LyricScribe_VST3
    if ($LASTEXITCODE -ne 0) { throw "build failed for $Backend" }

    $src = Join-Path $BuildDir "LyricScribe_artefacts\Release\VST3\Yellow Belly LyricScribe.vst3"
    if (-not (Test-Path $src)) { throw "no artefact at $src" }

    # Stage only the bundle - the .lib/.exp next to it are build leftovers and
    # must not ship.
    $stage = Join-Path $dist "stage-$Backend"
    if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
    New-Item -ItemType Directory -Force $stage | Out-Null
    Copy-Item $src -Destination $stage -Recurse

    $readme = Join-Path $stage "READ ME FIRST.txt"
    Get-Content (Join-Path $PSScriptRoot "packaging\$Backend-readme.txt") -Raw |
        ForEach-Object { $_ -replace '@VERSION@', $version } |
        Set-Content $readme -Encoding utf8

    $zip = Join-Path $dist "LyricScribe-$version-Windows-$($Backend.ToUpper()).zip"
    if (Test-Path $zip) { Remove-Item $zip -Force }
    Compress-Archive -Path "$stage\*" -DestinationPath $zip
    Remove-Item $stage -Recurse -Force

    $bin = Join-Path $src "Contents\x86_64-win\Yellow Belly LyricScribe.vst3"
    "{0}  ->  {1:N1} MB zip, plugin version {2}" -f (Split-Path $zip -Leaf),
        ((Get-Item $zip).Length/1MB), (Get-Item $bin).VersionInfo.FileVersion
}

Build-Variant -Backend "cpu"  -BuildDir "build-cpu" -Label "CPU build (main download)"
Build-Variant -Backend "cuda" -BuildDir "build"     -Label "CUDA build (optional)"

Write-Host "`nDone. Upload the files in dist\ :" -ForegroundColor Green
Get-ChildItem $dist -Filter *.zip | ForEach-Object { "  " + $_.Name }
