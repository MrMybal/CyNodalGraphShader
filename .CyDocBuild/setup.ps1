param([Parameter(Mandatory = $true)][string]$CyDocDirectory)
$ErrorActionPreference = 'Stop'
$source = (Resolve-Path -LiteralPath $CyDocDirectory).Path
$package = Get-Content -LiteralPath (Join-Path $source 'package.json') -Raw | ConvertFrom-Json
if ($package.name -ne 'cydoc' -or $package.version -ne '0.2.0') { throw 'Use the built CyDoc 0.2.0 SDK' }
$archiveDirectory = Join-Path $PSScriptRoot '.packages'
$cache = Join-Path (Split-Path $PSScriptRoot -Parent) 'build/npm-cache'
New-Item -ItemType Directory -Path $archiveDirectory -Force | Out-Null
& npm.cmd pack $source --ignore-scripts --pack-destination $archiveDirectory --cache $cache --json
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& npm.cmd install --prefix $PSScriptRoot --ignore-scripts --no-audit --no-fund --cache $cache
exit $LASTEXITCODE
