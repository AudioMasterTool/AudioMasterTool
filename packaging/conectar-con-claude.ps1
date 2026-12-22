# Conecta AudioMasterTool a Claude Desktop como servidor MCP local.
#
# Añade (o actualiza) la entrada "audiomastertool" en %APPDATA%\Claude\claude_desktop_config.json
# sin tocar el resto de la configuración (otros servidores, preferencias) y guarda antes una copia.
#
# Uso (con Claude cerrado):
#   powershell -ExecutionPolicy Bypass -File conectar-con-claude.ps1 [-Carpeta <carpeta>] [-Programa <AudioMasterToolCLI.exe>]
#
#   -Carpeta   Carpeta donde la IA puede leer y escribir (por defecto Música\IA; se crea si no existe).
#   -Programa  Ruta de AudioMasterToolCLI.exe. Por defecto: el que está junto a este script. Desde el código
#              fuente, la versión más alta entre el programa instalado y lo compilado en build\. Una compilación
#              Debug solo se usa si no hay otra: calcula el audio muchas veces más despacio.
#   -Pausa     Espera a que se pulse Intro antes de cerrar (lo usa el instalador, que lo abre en su propia ventana).

param(
    [string]$Carpeta = (Join-Path ([Environment]::GetFolderPath('MyMusic')) 'IA'),
    [string]$Programa = '',
    [switch]$Pausa
)

$ErrorActionPreference = 'Stop'

function Esperar {
    if ($Pausa) {
        Write-Host ''
        Read-Host 'Pulsa Intro para cerrar esta ventana' | Out-Null
    }
}

function Fallo ([string]$mensaje) {
    Write-Host ''
    Write-Host "ERROR: $mensaje" -ForegroundColor Red
    Esperar
    exit 1
}

# --- 1. El programa --------------------------------------------------------------------------------
function VersionDe ([string]$ruta) {
    $texto = ''
    try { $texto = (& $ruta --version 2>$null | Out-String).Trim() } catch { }
    $v = [version]'0.0.0'
    if ([version]::TryParse($texto, [ref]$v)) { return $v }
    return [version]'0.0.0'
}

function EsDebug ([string]$ruta) { return $ruta -match '[\\/]Debug[\\/]' }

if (-not $Programa) {
    $junto = Join-Path $PSScriptRoot 'AudioMasterToolCLI.exe'
    if (Test-Path $junto) {
        $Programa = $junto
    } else {
        $candidatos = @()
        if ($env:LOCALAPPDATA) {
            $instalado = Join-Path $env:LOCALAPPDATA 'Programs/AudioMasterTool/AudioMasterToolCLI.exe'
            if (Test-Path $instalado) { $candidatos += Get-Item $instalado }
        }
        $build = Join-Path (Split-Path $PSScriptRoot -Parent) 'build'
        if (Test-Path $build) {
            $candidatos += Get-ChildItem $build -Recurse -Filter 'AudioMasterToolCLI.exe' -ErrorAction SilentlyContinue |
                           Where-Object { $_.FullName -notmatch '_claude-sync' }
        }
        if ($candidatos.Count -eq 0) {
            Fallo 'No encuentro AudioMasterToolCLI.exe. Instala el programa, compílalo o indica la ruta con -Programa.'
        }
        $Programa = ($candidatos | Sort-Object @{ Expression = { EsDebug $_.FullName }; Descending = $false },
                                               @{ Expression = { VersionDe $_.FullName }; Descending = $true },
                                               @{ Expression = { $_.LastWriteTime }; Descending = $true } |
                     Select-Object -First 1).FullName
    }
}
if (-not (Test-Path $Programa -PathType Leaf)) { Fallo "No existe $Programa" }
$Programa = (Resolve-Path $Programa).Path

# Tiene que ser una versión con las herramientas de composición
$herramientas = & $Programa --list-tools 2>$null | Out-String
if ($LASTEXITCODE -ne 0 -or -not $herramientas.Contains('"create_project"')) {
    Fallo "$Programa es de una versión antigua (sin las herramientas para componer). Vuelve a compilar el proyecto y repite."
}
$version = (& $Programa --version 2>$null | Out-String).Trim()
if (EsDebug $Programa) {
    Write-Host 'Aviso: es una compilación Debug, muy lenta al exportar canciones. Instala el programa o compila en Release y repite.' -ForegroundColor Yellow
}

# --- 2. La carpeta de trabajo ---------------------------------------------------------------------------
if (-not (Test-Path $Carpeta)) { New-Item -ItemType Directory -Path $Carpeta | Out-Null }
$Carpeta = (Resolve-Path $Carpeta).Path

# --- 3. La configuración de Claude Desktop ----------------------------------------------------------------
if (Get-Process -Name 'Claude' -ErrorAction SilentlyContinue) {
    Write-Host 'Aviso: Claude está abierto. Ciérralo del todo (icono junto al reloj > Salir) antes de seguir,' -ForegroundColor Yellow
    Write-Host '       o podría volver a escribir su configuración al cerrarse y perderse este cambio.' -ForegroundColor Yellow
    Read-Host 'Pulsa Intro cuando lo hayas cerrado (o Ctrl+C para cancelar)' | Out-Null
}

$dirClaude = Join-Path $env:APPDATA 'Claude'
New-Item -ItemType Directory -Force -Path $dirClaude | Out-Null
$archivo = Join-Path $dirClaude 'claude_desktop_config.json'

$config = [pscustomobject]@{}
if (Test-Path $archivo) {
    $texto = [IO.File]::ReadAllText($archivo)
    if ($texto.Trim()) {
        try { $config = $texto | ConvertFrom-Json }
        catch { Fallo "$archivo no es un JSON válido; no lo toco. Corrígelo o renómbralo y vuelve a ejecutar esto." }
    }
    $copia = "$archivo.copia-$(Get-Date -Format 'yyyyMMdd-HHmmss')"
    Copy-Item $archivo $copia
    Write-Host "Copia de la configuración anterior: $copia"
}

if (-not ($config.PSObject.Properties.Name -contains 'mcpServers') -or $null -eq $config.mcpServers) {
    $config | Add-Member -NotePropertyName 'mcpServers' -NotePropertyValue ([pscustomobject]@{}) -Force
}
$servidor = [pscustomobject]@{
    command = $Programa
    args    = @('--mcp', '--allow', $Carpeta)
}
$config.mcpServers | Add-Member -NotePropertyName 'audiomastertool' -NotePropertyValue $servidor -Force

# UTF-8 sin BOM (con BOM, Claude Desktop no lo lee)
$json = $config | ConvertTo-Json -Depth 32
[IO.File]::WriteAllText($archivo, $json, (New-Object Text.UTF8Encoding $false))

# Comprobación: se vuelve a leer
$leido = [IO.File]::ReadAllText($archivo) | ConvertFrom-Json
if ($leido.mcpServers.audiomastertool.command -ne $Programa) { Fallo 'La configuración no ha quedado bien escrita.' }

$otros = @($leido.mcpServers.PSObject.Properties.Name | Where-Object { $_ -ne 'audiomastertool' })
Write-Host ''
Write-Host 'Listo: AudioMasterTool está conectado a Claude Desktop.' -ForegroundColor Green
Write-Host "  Programa:  $Programa ($version)"
Write-Host "  Carpeta:   $Carpeta (la IA solo lee y escribe aquí)"
if ($otros.Count -gt 0) { Write-Host "  Se conservan los otros servidores: $($otros -join ', ')" }
Write-Host ''
Write-Host 'Abre Claude y pídele, por ejemplo, que te componga una canción.'
Esperar
