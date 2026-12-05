$ErrorActionPreference = 'Stop'
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vsRoot = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vsRoot) { throw 'Visual Studio C++ tools were not found' }
$devCmd = Join-Path $vsRoot 'Common7\Tools\VsDevCmd.bat'
$vcVersion = (Get-ChildItem -LiteralPath (Join-Path $vsRoot 'VC/Tools/MSVC') -Directory | Sort-Object { [version]$_.Name } -Descending | Select-Object -First 1).Name
if ($env:CYNG_DEV_READY -ne '1') {
    # VsDevCmd invokes vswhere.exe by name: make it resolvable.
    if (($env:PATH -split ';') -notcontains (Split-Path $vswhere)) { $env:PATH = "$(Split-Path $vswhere);$env:PATH" }
    $devLines = & $env:ComSpec /d /c "call `"$devCmd`" -no_logo -arch=x64 -host_arch=x64 -vcvars_ver=$vcVersion >nul && set"
    if ($LASTEXITCODE) { throw 'Visual Studio environment initialization failed' }
    foreach ($line in $devLines) { if ($line -match '^([^=]+)=(.*)$') { [Environment]::SetEnvironmentVariable($matches[1], $matches[2], 'Process') } }
}
$cmake = Join-Path $vsRoot 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
$ninja = Join-Path $vsRoot 'Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'
$llvm = Join-Path $vsRoot 'VC\Tools\Llvm\x64\bin'
$env:VSLANG = '1033'
if ($env:CYNG_DEV_READY -ne '1') { $env:PATH = "$llvm;$(Split-Path $ninja);$env:PATH"; $env:CYNG_DEV_READY = '1' }
