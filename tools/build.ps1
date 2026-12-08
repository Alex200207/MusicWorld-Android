<#
.SYNOPSIS
Verifica los recursos y genera dist\MusicWorld-debug.apk.
.DESCRIPTION
Puede invocarse desde otra carpeta: resuelve la raíz desde este script,
ejecuta Gradle mediante el wrapper y copia la APK solo si la compilación termina bien.
#>
$ErrorActionPreference = 'Stop'
$projectRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
Push-Location $projectRoot
try {
    & py (Join-Path $PSScriptRoot 'verify_assets.py')
    if ($LASTEXITCODE -ne 0) { throw 'Asset validation failed.' }
    & .\gradlew.bat :app:assembleDebug --no-daemon
    if ($LASTEXITCODE -ne 0) { throw 'Android build failed.' }
    New-Item -ItemType Directory -Path (Join-Path $projectRoot 'dist') -Force | Out-Null
    Copy-Item -LiteralPath (Join-Path $projectRoot 'app\build\outputs\apk\debug\app-debug.apk') -Destination (Join-Path $projectRoot 'dist\MusicWorld-debug.apk') -Force
    Get-FileHash -LiteralPath (Join-Path $projectRoot 'dist\MusicWorld-debug.apk') -Algorithm SHA256
} finally { Pop-Location }
