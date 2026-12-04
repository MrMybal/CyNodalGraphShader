param([Parameter(Mandatory = $true)][string]$SdkDirectory)
$ErrorActionPreference = 'Stop'
$source = (Resolve-Path -LiteralPath $SdkDirectory).Path
$projectRoot = Split-Path $PSScriptRoot -Parent
$destination = Join-Path $projectRoot 'build/shader-tools/slang'
$compiler = Join-Path $source 'bin/slangc.exe'
if (!(Test-Path -LiteralPath $compiler -PathType Leaf)) { throw "Missing compiler: $compiler" }
$version = (& $compiler -version 2>&1 | Out-String).Trim()
if ($LASTEXITCODE) { throw 'Source slangc did not run successfully' }
New-Item -ItemType Directory -Path $destination -Force | Out-Null
if ([IO.Path]::GetFullPath($source) -ne [IO.Path]::GetFullPath($destination)) {
    Copy-Item -LiteralPath (Join-Path $source 'bin') -Destination $destination -Recurse -Force
    foreach ($notice in @('LICENSE', 'LICENSES', 'third-party-notices')) {
        $noticePath = Join-Path $source $notice
        if (Test-Path -LiteralPath $noticePath) { Copy-Item -LiteralPath $noticePath -Destination $destination -Recurse -Force }
    }
}
$installedCompiler = Join-Path $destination 'bin/slangc.exe'
$installedVersion = (& $installedCompiler -version 2>&1 | Out-String).Trim()
if ($LASTEXITCODE -or $installedVersion -ne $version) { throw 'Installed compiler version differs from source SDK' }
$files = @('bin/slangc.exe', 'bin/slang-compiler.dll') | ForEach-Object {
    $file = Join-Path $destination $_
    if (!(Test-Path -LiteralPath $file -PathType Leaf)) { throw "Missing installed runtime: $file" }
    @{ path = $_; sha256 = (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash.ToLowerInvariant() }
}
@{ version = $version; sourceSdk = $source; files = $files } | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $destination 'install-manifest.json') -Encoding utf8
Write-Output "Installed Slang ${installedVersion}: $installedCompiler"
