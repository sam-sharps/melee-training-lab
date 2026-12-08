[CmdletBinding()]
param(
    [string]$BuildDir = (Join-Path $PSScriptRoot 'build'),
    [string]$ToolchainBin = 'C:\msys64\ucrt64\bin',
    [string]$Python = 'python',
    [string]$DependencyCache,
    [int]$Jobs = 8
)
$ErrorActionPreference = 'Stop'
if (!(Test-Path "$ToolchainBin\gcc.exe")) { throw "Missing MSYS2 UCRT64 GCC in $ToolchainBin" }
$ucrt = Split-Path $ToolchainBin
$msys = Split-Path $ucrt
$env:PATH = "$ToolchainBin;$msys\usr\bin;$env:PATH"
$pythonPath = (Get-Command $Python -ErrorAction Stop).Source
$options = @(
    '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release',
    "-DCMAKE_TOOLCHAIN_FILE=$PSScriptRoot/cmake/windows-ucrt64.cmake",
    "-DPython3_EXECUTABLE=$pythonPath", '-DAURORA_SDL3_PROVIDER=vendor',
    '-DAURORA_SDL3_LINKAGE=shared', '-DAURORA_DAWN_PROVIDER=package',
    '-DAURORA_NOD_PROVIDER=package', "-DLibUSB_LIBRARY=$ucrt/lib/libusb-1.0.a",
    "-DLibUSB_INCLUDE_PATH=$ucrt/include/libusb-1.0", '-DAURORA_ENABLE_TESTS=OFF'
)
if ($DependencyCache) {
    foreach ($dir in Get-ChildItem -LiteralPath $DependencyCache -Directory -Filter '*-src') {
        $name = ($dir.Name -replace '-src$', '').ToUpperInvariant()
        $options += "-DFETCHCONTENT_SOURCE_DIR_${name}=$($dir.FullName)"
    }
}
& "$ToolchainBin\cmake.exe" -S $PSScriptRoot -B $BuildDir @options
if ($LASTEXITCODE) { throw 'Could not configure the training engine.' }
& "$ToolchainBin\cmake.exe" --build $BuildDir --target melee --parallel $Jobs
if ($LASTEXITCODE) { throw 'Could not build the training engine.' }
