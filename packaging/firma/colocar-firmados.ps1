# AudioMasterTool: comprueba los archivos que devuelve SignPath y los pone en su sitio.
#
#   ./packaging/firma/colocar-firmados.ps1 -Origen firmados -Destino <carpeta> -Archivos AudioMasterTool.exe,AudioMasterToolCLI.exe
#
# Falla si falta alguno, si la firma no es válida o no lleva sello de tiempo (sin él caduca con el certificado).
# Con -Huellas, además, pone al día la línea de cada archivo en ese SHA256SUMS.txt.

param(
    [Parameter(Mandatory)] [string]$Origen,
    [Parameter(Mandatory)] [string]$Destino,
    [Parameter(Mandatory)] [string[]]$Archivos,
    [string]$Huellas = ""
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

foreach ($name in $Archivos) {
    $signed = Join-Path $Origen $name
    if (-not (Test-Path -LiteralPath $signed -PathType Leaf)) { throw "SignPath no ha devuelto $name." }
    $signature = Get-AuthenticodeSignature -LiteralPath $signed
    if ($signature.Status -ne "Valid") { throw "La firma de $name no es válida: $($signature.Status) ($($signature.StatusMessage))" }
    if ($null -eq $signature.TimeStamperCertificate) { throw "La firma de $name no lleva sello de tiempo." }
    Copy-Item -LiteralPath $signed -Destination (Join-Path $Destino $name) -Force
    Write-Host "$name firmado por: $($signature.SignerCertificate.Subject)"

    if ($Huellas) {
        $hash = (Get-FileHash -LiteralPath (Join-Path $Destino $name) -Algorithm SHA256).Hash.ToLowerInvariant()
        $lines = @()
        if (Test-Path -LiteralPath $Huellas) {
            $lines = @(Get-Content -LiteralPath $Huellas | Where-Object { $_ -and -not $_.EndsWith("  $name") })
        }
        $lines += "$hash  $name"
        [System.IO.File]::WriteAllText((Resolve-Path -LiteralPath (Split-Path -Parent $Huellas)).Path + [IO.Path]::DirectorySeparatorChar + (Split-Path -Leaf $Huellas),
                                       (($lines -join "`n") + "`n"), (New-Object System.Text.UTF8Encoding($false)))
    }
}
