# AudioMasterTool: crea el instalador (AudioMasterTool-Setup.exe) a partir del paquete de empaquetar.ps1.
#
# Uso (desde la carpeta del repositorio, después de packaging\empaquetar.ps1):
#   powershell -ExecutionPolicy Bypass -File packaging\crear-instalador.ps1
#   powershell -ExecutionPolicy Bypass -File packaging\crear-instalador.ps1 -OutDir dist -InstalarInnoSetup
#
# Necesita Inno Setup 6 (gratuito) solo en el equipo que crea el instalador; quien instala el programa no
# necesita nada. Con -InstalarInnoSetup lo instala con winget o Chocolatey si no está (lo usa GitHub Actions).
#
# El instalador lleva exactamente el contenido de AudioMasterTool-windows-x64.zip (el paquete de las
# actualizaciones) y su huella se añade a SHA256SUMS.txt.

param(
    [string]$OutDir = "dist",
    [string]$PackageName = "AudioMasterTool-windows-x64",
    [switch]$InstalarInnoSetup
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

$root = Split-Path -Parent $PSScriptRoot
$out = Join-Path $root $OutDir
$zip = Join-Path $out "$PackageName.zip"
if (-not (Test-Path -LiteralPath $zip -PathType Leaf)) {
    throw "No se encuentra $zip. Ejecuta antes packaging\empaquetar.ps1."
}

# Versión: la de CMakeLists.txt (la misma que lleva el ejecutable y la que comprueba la etiqueta vX.Y.Z)
$cmake = Get-Content -LiteralPath (Join-Path $root "CMakeLists.txt") -Raw
$match = [regex]::Match($cmake, 'project\(AudioMasterTool VERSION ([0-9]+\.[0-9]+\.[0-9]+)')
if (-not $match.Success) { throw "No se encuentra la versión en CMakeLists.txt." }
$version = $match.Groups[1].Value

# Inno Setup
function Find-Iscc {
    $command = Get-Command "iscc.exe" -ErrorAction SilentlyContinue
    if ($command) { return $command.Source }
    $candidates = @()
    foreach ($base in @(${env:ProgramFiles(x86)}, $env:ProgramFiles, (Join-Path $env:LOCALAPPDATA "Programs"))) {
        if ($base) { $candidates += Join-Path $base "Inno Setup 6\ISCC.exe" }
    }
    foreach ($candidate in $candidates) {
        if (Test-Path -LiteralPath $candidate -PathType Leaf) { return $candidate }
    }
    return $null
}

$iscc = Find-Iscc
if (-not $iscc -and $InstalarInnoSetup) {
    Write-Host "Instalando Inno Setup 6..."
    if (Get-Command "choco.exe" -ErrorAction SilentlyContinue) {
        choco install innosetup --no-progress -y | Out-Host
    } elseif (Get-Command "winget.exe" -ErrorAction SilentlyContinue) {
        winget install --id JRSoftware.InnoSetup -e --silent --accept-package-agreements --accept-source-agreements | Out-Host
    }
    $iscc = Find-Iscc
}
if (-not $iscc) {
    throw "No se encuentra Inno Setup 6 (ISCC.exe). Instálalo desde https://jrsoftware.org/isdl.php o con: winget install JRSoftware.InnoSetup"
}

# Contenido: el mismo zip de las actualizaciones, descomprimido
$source = Join-Path $out "instalador-contenido"
if (Test-Path -LiteralPath $source) { Remove-Item -LiteralPath $source -Recurse -Force }
Expand-Archive -LiteralPath $zip -DestinationPath $source
if (-not (Test-Path -LiteralPath (Join-Path $source "AudioMasterTool.exe") -PathType Leaf)) {
    throw "El paquete no tiene AudioMasterTool.exe en su raíz."
}

$setup = Join-Path $out "AudioMasterTool-Setup.exe"
if (Test-Path -LiteralPath $setup) { Remove-Item -LiteralPath $setup -Force }

# Repositorio del proyecto (el mismo que usan las actualizaciones): así, si cambia de dueño, basta con CMakeLists.txt
$cmakeText = Get-Content -LiteralPath (Join-Path $PSScriptRoot "..\CMakeLists.txt") -Raw -Encoding utf8
$repoMatch = [regex]::Match($cmakeText, 'set\(AMT_UPDATE_REPOSITORY "([A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+)"')
if (-not $repoMatch.Success) { throw "No se encuentra AMT_UPDATE_REPOSITORY en CMakeLists.txt." }
$appUrl = "https://github.com/" + $repoMatch.Groups[1].Value

& $iscc "/Qp" "/DAppVersion=$version" "/DSourceDir=$source" "/DOutputDir=$out" "/DAppUrl=$appUrl" (Join-Path $PSScriptRoot "instalador.iss")
if ($LASTEXITCODE -ne 0) { throw "Inno Setup ha fallado (código $LASTEXITCODE)." }
Remove-Item -LiteralPath $source -Recurse -Force
if (-not (Test-Path -LiteralPath $setup -PathType Leaf)) { throw "No se ha generado $setup." }

# Huella en SHA256SUMS.txt (sustituye la línea del instalador si ya estaba)
$hash = (Get-FileHash -LiteralPath $setup -Algorithm SHA256).Hash.ToLowerInvariant()
$sums = Join-Path $out "SHA256SUMS.txt"
$lines = @()
if (Test-Path -LiteralPath $sums) {
    $lines = @(Get-Content -LiteralPath $sums | Where-Object { $_ -and $_ -notmatch '\sAudioMasterTool-Setup\.exe$' })
}
$lines += "$hash  AudioMasterTool-Setup.exe"
[System.IO.File]::WriteAllText($sums, (($lines -join "`n") + "`n"), (New-Object System.Text.UTF8Encoding($false)))

Write-Host ""
Write-Host "Versión:     $version"
Write-Host "Instalador:  $setup"
Write-Host "SHA-256:     $hash"
