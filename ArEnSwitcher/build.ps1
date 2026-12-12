# Builds ArEnSwitcher.exe (static, windowless) and the mapping unit tests.
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $root

function Find-Tool([string]$name) {
    $command = Get-Command $name -ErrorAction SilentlyContinue
    if ($command) { return $command.Source }

    $roots = @(
        (Join-Path $env:LOCALAPPDATA 'Microsoft\WinGet\Packages'),
        'C:\msys64\mingw64\bin',
        'C:\mingw64\bin'
    )
    foreach ($searchRoot in $roots) {
        if (-not (Test-Path $searchRoot)) { continue }
        $hit = Get-ChildItem $searchRoot -Recurse -Filter "$name.exe" -ErrorAction SilentlyContinue |
            Select-Object -First 1
        if ($hit) { return $hit.FullName }
    }
    throw "Required tool '$name' was not found. Install MinGW-w64 (WinLibs) first."
}

$gxx = Find-Tool 'g++'
$windres = Find-Tool 'windres'
Write-Host "Toolchain: $(Split-Path -Parent $gxx)"

$buildDir = Join-Path $root 'build'
$distDir = Join-Path $root 'dist'
New-Item -ItemType Directory -Force -Path $buildDir, $distDir | Out-Null

& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root 'tools\make_icons.ps1')
if ($LASTEXITCODE -ne 0) { throw 'Icon generation failed.' }

$resourceObject = Join-Path $buildDir 'app.res.o'
& $windres --input (Join-Path $root 'assets\app.rc') `
           --output $resourceObject `
           --output-format=coff `
           --include-dir (Join-Path $root 'assets')
if ($LASTEXITCODE -ne 0) { throw 'windres failed.' }

$common = @(
    '-std=c++17'
    '-Os'
    '-DUNICODE'
    '-D_UNICODE'
    '-D_WIN32_WINNT=0x0A00'
    '-DWINVER=0x0A00'
    '-Wall'
    '-Wextra'
    '-ffunction-sections'
    '-fdata-sections'
)

$staticLink = @(
    '-static'
    '-static-libgcc'
    '-static-libstdc++'
    '-Wl,--gc-sections'
    '-Wl,-s'
    '-Wl,--dynamicbase'
    '-Wl,--nxcompat'
    '-lshell32'
    '-ladvapi32'
    '-lgdi32'
    '-luser32'
    '-lkernel32'
)

$exePath = Join-Path $distDir 'ArEnSwitcher.exe'
Write-Host 'Compiling ArEnSwitcher.exe ...'
& $gxx @common -municode -mwindows `
    (Join-Path $root 'src\main.cpp') `
    (Join-Path $root 'src\mapping.cpp') `
    $resourceObject `
    @staticLink -o $exePath
if ($LASTEXITCODE -ne 0) { throw 'Application compilation failed.' }

Write-Host 'Compiling unit tests ...'
$testExe = Join-Path $buildDir 'mapping_tests.exe'
& $gxx @common -municode `
    (Join-Path $root 'tests\test_mapping.cpp') `
    (Join-Path $root 'src\mapping.cpp') `
    @staticLink -o $testExe
if ($LASTEXITCODE -ne 0) { throw 'Test compilation failed.' }

Write-Host ''
Write-Host 'Running mapping unit tests ...'
& $testExe
if ($LASTEXITCODE -ne 0) { throw 'Unit tests failed.' }

Write-Host 'Compiling integration test harness ...'
$harnessExe = Join-Path $buildDir 'test_harness.exe'
& $gxx @common -municode -mwindows `
    (Join-Path $root 'tests\test_harness.cpp') `
    @staticLink -o $harnessExe
if ($LASTEXITCODE -ne 0) { throw 'Harness compilation failed.' }

Write-Host ''
$exe = Get-Item $exePath
[pscustomobject]@{
    Path        = $exe.FullName
    SizeKB      = [math]::Round($exe.Length / 1KB, 1)
    Modified    = $exe.LastWriteTime
} | Format-List
Write-Host 'Build succeeded.'
