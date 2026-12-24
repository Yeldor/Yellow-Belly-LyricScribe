<#
    Builds the Windows download and zips it.

        powershell -ExecutionPolicy Bypass -File package.ps1

    Produces dist\Yellow-Belly-lyricscribe-<version>-win64.zip. It needs the Vulkan SDK
    (see README). It keeps the JUCE splash screen setting as it is in CMakeLists.txt.
#>

$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot

$cmake = "cmake"
if (-not (Get-Command cmake -ErrorAction SilentlyContinue)) {
    $cmake = "$env:ProgramFiles\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
    if (-not (Test-Path $cmake)) { throw "CMake not found. Install it or use the VS 2022 bundled copy." }
}

$version = (Select-String -Path CMakeLists.txt -Pattern 'project\(LyricScribe VERSION ([0-9.]+)').Matches[0].Groups[1].Value
$name    = "Yellow Belly LyricScribe"
Write-Host "Packaging $name $version" -ForegroundColor Cyan

& $cmake -B build -G "Visual Studio 17 2022" -A x64
if ($LASTEXITCODE -ne 0) { throw "configure failed" }
& $cmake --build build --config Release --target LyricScribe_VST3
if ($LASTEXITCODE -ne 0) { throw "build failed" }

$stage = Join-Path $PSScriptRoot "dist\stage"
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
New-Item -ItemType Directory -Force "$stage\Legal" | Out-Null

# Only the bundle: the .lib and .exp next to it are build leftovers and must not ship.
Copy-Item "build\LyricScribe_artefacts\Release\VST3\$name.vst3" -Destination $stage -Recurse
foreach ($file in "LICENSE", "TERMS.md", "PRIVACY.md", "THIRD-PARTY-NOTICES.txt") {
    Copy-Item $file "$stage\Legal\$([IO.Path]::GetFileNameWithoutExtension($file)).txt"
}
(Get-Content packaging\vulkan-readme.txt -Raw) -replace '@VERSION@', $version |
    Set-Content "$stage\READ ME FIRST.txt" -Encoding utf8

$zip = Join-Path $PSScriptRoot "dist\Yellow-Belly-lyricscribe-$version-win64.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path "$stage\*" -DestinationPath $zip
Remove-Item $stage -Recurse -Force
"{0}  {1:N1} MB" -f (Split-Path $zip -Leaf), ((Get-Item $zip).Length / 1MB)
