<#
.SYNOPSIS
Comprueba la identidad del ejecutable y del logotipo, sin compilar ni abrir el juego.
#>
$ErrorActionPreference = 'Stop'
$projectRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
& py (Join-Path $PSScriptRoot 'verify_assets.py')
if ($LASTEXITCODE -ne 0) { throw 'Asset validation failed.' }
