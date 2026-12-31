# AudioMasterTool: crea el paquete de una versión para publicarla en GitHub (Releases).
#
# Uso (desde la carpeta del repositorio, tras compilar en Release):
#   powershell -ExecutionPolicy Bypass -File packaging\empaquetar.ps1
#   powershell -ExecutionPolicy Bypass -File packaging\empaquetar.ps1 -BuildDir build\windows-release
#
# Genera en la carpeta "dist":
#   AudioMasterTool-windows-x64.zip   (el nombre que buscan las actualizaciones del programa)
#   SHA256SUMS.txt                    (huella del paquete; el programa no instala nada sin huella)

param(
    [string]$BuildDir = "build\windows-release",
    [string]$Config = "Release",
    [string]$OutDir = "dist",
    [string]$PackageName = "AudioMasterTool-windows-x64"
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

$root = Split-Path -Parent $PSScriptRoot
$bin = Join-Path $root (Join-Path $BuildDir "AudioMasterTool_artefacts\$Config")
$exe = Join-Path $bin "AudioMasterTool.exe"
if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) {
    throw "No se encuentra $exe. Compila antes en $Config (cmake --build --preset release)."
}

# Versión del ejecutable (la pone CMake a partir de project(... VERSION x.y.z))
$version = (Get-Item -LiteralPath $exe).VersionInfo.ProductVersion
if ([string]::IsNullOrWhiteSpace($version)) { $version = "(desconocida)" }

$out = Join-Path $root $OutDir
$stage = Join-Path $out $PackageName
if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse -Force }
New-Item -ItemType Directory -Force -Path $stage | Out-Null

# Contenido del paquete: el programa, sus DLL (ONNX Runtime, DirectML 1.15.4 y el runtime de
# Visual C++ que necesita ONNX Runtime), FFmpeg, las licencias y el README.
Copy-Item -LiteralPath $exe -Destination $stage
# Herramienta de consola (uso con IA / MCP)
$cli = Join-Path $bin "AudioMasterToolCLI.exe"
if (Test-Path -LiteralPath $cli -PathType Leaf) { Copy-Item -LiteralPath $cli -Destination $stage }
else { Write-Warning "No se encuentra AudioMasterToolCLI.exe: el paquete no llevará la herramienta de consola." }
foreach ($name in @("LICENCIAS-TERCEROS.txt", "ONNXRUNTIME-TERCEROS.txt", "onnxruntime.dll", "onnxruntime_providers_shared.dll",
                    "DirectML.dll", "DIRECTML-LICENCIA.txt")) {
    $file = Join-Path $bin $name
    if (-not (Test-Path -LiteralPath $file -PathType Leaf)) { throw "Falta $file (se genera al compilar)." }
    Copy-Item -LiteralPath $file -Destination $stage
}
# Runtime de Visual C++ (lo copia CMake junto al ejecutable; redistribuible según la licencia de Visual Studio)
Get-ChildItem -LiteralPath $bin -File -Filter "*.dll" |
    Where-Object { $_.Name -match '^(msvcp|vcruntime|concrt|vccorlib)[0-9_a-z]*\.dll$' } |
    ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $stage }
# Modelo Beat This: pulsos y compases al transcribir a partitura
$beatModel = Join-Path $bin "modelos\beat-this.onnx"
if (-not (Test-Path -LiteralPath $beatModel -PathType Leaf)) { throw "Falta $beatModel (se copia al compilar)." }
New-Item -ItemType Directory -Force -Path (Join-Path $stage "modelos") | Out-Null
Copy-Item -LiteralPath $beatModel -Destination (Join-Path $stage "modelos")
$ffmpeg = Join-Path $bin "ffmpeg"
if (Test-Path -LiteralPath $ffmpeg -PathType Container) {
    Copy-Item -LiteralPath $ffmpeg -Destination (Join-Path $stage "ffmpeg") -Recurse
} else {
    Write-Warning "No hay carpeta ffmpeg junto al ejecutable: el paquete no llevará el conversor."
}
foreach ($name in @("README.md", "README.es.md", "LICENSE", "CREDITOS.md", "CREDITS.md", "LIMITACIONES.md", "KNOWN-ISSUES.md")) {
    Copy-Item -LiteralPath (Join-Path $root $name) -Destination $stage
}
# Script para conectar el programa a Claude Desktop (busca AudioMasterToolCLI.exe junto a él)
Copy-Item -LiteralPath (Join-Path $PSScriptRoot "conectar-con-claude.ps1") -Destination $stage
# Manuales (HTML interactivo, guía de uso, folleto y manual técnico en PDF, en español y en inglés), si están
$docs = Join-Path $root "docs"
foreach ($name in @("Manual-AudioMasterTool.html", "Guia-de-Uso-AudioMasterTool.pdf", "User-Guide-AudioMasterTool.pdf", "Folleto-AudioMasterTool.pdf", "Manual-Tecnico-AudioMasterTool.pdf",
                    "Manual-AudioMasterTool-EN.html", "Brochure-AudioMasterTool.pdf", "Technical-Manual-AudioMasterTool.pdf")) {
    $file = Join-Path $docs $name
    if (Test-Path -LiteralPath $file -PathType Leaf) {
        New-Item -ItemType Directory -Force -Path (Join-Path $stage "Manual") | Out-Null
        Copy-Item -LiteralPath $file -Destination (Join-Path $stage "Manual")
    }
}

# Zip con los archivos en la raíz (el actualizador también acepta una única carpeta raíz).
$zip = Join-Path $out "$PackageName.zip"
if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip -Force }
Compress-Archive -Path (Join-Path $stage "*") -DestinationPath $zip -CompressionLevel Optimal
Remove-Item -LiteralPath $stage -Recurse -Force

# Huella SHA-256 en formato "huella  nombre" (el mismo que sha256sum).
$hash = (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant()
$sums = Join-Path $out "SHA256SUMS.txt"
[System.IO.File]::WriteAllText($sums, "$hash  $PackageName.zip`n", (New-Object System.Text.UTF8Encoding($false)))

Write-Host ""
Write-Host "Versión:  $version"
Write-Host "Paquete:  $zip"
Write-Host "SHA-256:  $hash"
Write-Host ""
Write-Host "Publica una Release en GitHub con la etiqueta v$version y sube los dos archivos de $out."
