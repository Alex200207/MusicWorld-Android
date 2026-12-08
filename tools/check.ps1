<#
.SYNOPSIS
Validate the original executable and launcher artwork without building the app.
#>
$ErrorActionPreference = 'Stop'
$projectRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
& py (Join-Path $PSScriptRoot 'verify_assets.py')
if ($LASTEXITCODE -ne 0) { throw 'Asset validation failed.' }
