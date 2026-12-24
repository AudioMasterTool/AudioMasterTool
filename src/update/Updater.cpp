#include "update/Updater.h"
#include "i18n/I18n.h"

#include "library/ContentCatalog.h"
#include "update/Signature.h"

#include <juce_cryptography/juce_cryptography.h>
#include <juce_events/juce_events.h>

#if JUCE_WINDOWS
 #include <process.h>
#else
 #include <unistd.h>
#endif

#ifndef AMT_UPDATE_REPOSITORY
 #define AMT_UPDATE_REPOSITORY "AudioMasterTool/AudioMasterTool"
#endif
#ifndef AMT_UPDATE_PACKAGE
 #define AMT_UPDATE_PACKAGE "AudioMasterTool-windows-x64.zip"
#endif
#ifndef AMT_UPDATE_PUBLIC_KEY
 #define AMT_UPDATE_PUBLIC_KEY ""
#endif

namespace amt::update
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        const char* const executable = "AudioMasterTool.exe";

        std::unique_ptr<juce::InputStream> open (const juce::URL& url, const juce::String& headers, int& status)
        {
            status = 0;
            juce::StringPairArray responseHeaders;
            return url.createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                              .withExtraHeaders (headers)
                                              .withConnectionTimeoutMs (20000)
                                              .withNumRedirectsToFollow (10)
                                              .withStatusCode (&status)
                                              .withResponseHeaders (&responseHeaders));
        }

        juce::String fetchText (const juce::URL& url, const juce::String& headers, int& status)
        {
            auto stream = open (url, headers, status);
            if (stream == nullptr)
                return {};
            juce::MemoryOutputStream out;
            out.writeFromInputStream (*stream, 2 * 1024 * 1024);
            return out.toUTF8();
        }

        const char* const apiHeaders = "Accept: application/vnd.github+json\r\nX-GitHub-Api-Version: 2022-11-28\r\nUser-Agent: AudioMasterTool\r\n";
    }

    juce::String repository()  { return AMT_UPDATE_REPOSITORY; }
    juce::String packageName() { return AMT_UPDATE_PACKAGE; }
    juce::String updatePublicKey() { return AMT_UPDATE_PUBLIC_KEY; }

    juce::String checkPackageSignature (const juce::String& publicKeyHex, const juce::String& package,
                                        const juce::String& sha256Hex, const juce::String& signatureText)
    {
        const auto key = parsePublicKey (publicKeyHex.toStdString());
        if (! key.has_value())
            return u ("La clave pública de las actualizaciones no es válida.");
        const auto signature = parseSignature (signatureText.toStdString());
        if (! signature.has_value())
            return u ("La firma de la versión publicada no tiene un formato válido. No se ha instalado nada.");
        if (! verify (*key, signedStatement (package.toStdString(), sha256Hex.toStdString()), *signature))
            return u ("La firma de la versión publicada no es válida: el paquete no lo ha publicado el autor del programa. No se ha instalado nada.");
        return {};
    }

    Version currentVersion()
    {
       #ifdef JUCE_APPLICATION_VERSION_STRING
        if (const auto built = parseVersion (JUCE_APPLICATION_VERSION_STRING))
            return *built;
       #endif
        return parseVersion (juce::JUCEApplicationBase::getInstance() != nullptr
                                 ? juce::JUCEApplicationBase::getInstance()->getApplicationVersion().toStdString()
                                 : std::string ("0.0.0"))
            .value_or (Version { 0, 0, 0 });
    }

    juce::File updatesFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("AudioMasterTool").getChildFile ("Actualizaciones");
    }

    CheckOutcome parseRelease (const juce::String& json, const juce::String& assetName, const Version& current)
    {
        CheckOutcome outcome;
        const auto root = juce::JSON::parse (json);
        if (! root.isObject())
        {
            outcome.message = u ("Respuesta de GitHub no válida.");
            return outcome;
        }
        if (static_cast<bool> (root.getProperty ("draft", false)) || static_cast<bool> (root.getProperty ("prerelease", false)))
        {
            outcome.message = u ("La última versión publicada es de prueba; no se instala automáticamente.");
            return outcome;
        }

        auto& r = outcome.release;
        r.tag = root.getProperty ("tag_name", {}).toString();
        const auto version = parseVersion (r.tag.toStdString());
        if (! version.has_value())
        {
            outcome.message = u ("La versión publicada no tiene un número válido (") + r.tag + ").";
            return outcome;
        }
        r.version = *version;
        r.name = root.getProperty ("name", r.tag).toString();
        r.notes = root.getProperty ("body", {}).toString().substring (0, 20000);
        r.pageUrl = root.getProperty ("html_url", {}).toString();

        if (const auto* assets = root.getProperty ("assets", {}).getArray())
        {
            for (const auto& a : *assets)
            {
                const auto name = a.getProperty ("name", {}).toString();
                if (name == assetName)
                {
                    r.assetName = name;
                    r.assetUrl = a.getProperty ("browser_download_url", {}).toString();
                    r.assetSize = static_cast<juce::int64> (a.getProperty ("size", 0));
                    r.sha256 = juce::String (checksumFromDigest (a.getProperty ("digest", {}).toString().toStdString()));
                }
                else if (name == assetName + ".sig")
                {
                    r.signatureUrl = a.getProperty ("browser_download_url", {}).toString();
                }
                else if (name.equalsIgnoreCase ("SHA256SUMS.txt") || name.equalsIgnoreCase ("SHA256SUMS"))
                {
                    r.checksumsUrl = a.getProperty ("browser_download_url", {}).toString();
                }
            }
        }

        outcome.ok = true;
        outcome.newer = compareVersions (r.version, current) > 0;
        if (! outcome.newer)
            outcome.message = u ("Tienes la última versión (") + juce::String (toString (current)) + ").";
        else if (r.assetUrl.isEmpty())
        {
            outcome.ok = false;
            outcome.message = u ("La versión ") + r.tag + u (" no incluye el paquete ") + assetName + ".";
        }
        else if (! r.assetUrl.startsWith ("https://"))
        {
            outcome.ok = false;
            outcome.message = u ("Dirección de descarga no válida.");
        }
        else
            outcome.message = u ("Hay una versión nueva: ") + juce::String (toString (r.version));
        return outcome;
    }

    CheckOutcome checkForUpdate()
    {
        int status = 0;
        const auto body = fetchText (juce::URL ("https://api.github.com/repos/" + repository() + "/releases/latest"), apiHeaders, status);
        if (status == 404)
        {
            CheckOutcome o;
            o.message = u ("Todavía no hay versiones publicadas (o el repositorio no es público).");
            return o;
        }
        if (status != 200)
        {
            CheckOutcome o;
            o.message = status == 0 ? u ("No se pudo conectar con GitHub.")
                      : (status == 403 || status == 429) ? u ("GitHub limita las consultas sin cuenta. Inténtalo más tarde.")
                                                         : u ("GitHub respondió con el código ") + juce::String (status) + ".";
            return o;
        }
        return parseRelease (body, packageName(), currentVersion());
    }

    juce::String extractPackage (const juce::File& zipFile, const juce::File& destination, const juce::String& executableName)
    {
        juce::ZipFile zip (zipFile);
        if (zip.getNumEntries() == 0)
            return u ("El paquete no es un zip válido.");

        // ¿Todo dentro de una única carpeta raíz?
        juce::String commonRoot;
        bool single = true;
        for (int i = 0; i < zip.getNumEntries() && single; ++i)
        {
            const auto name = zip.getEntry (i)->filename.replaceCharacter ('\\', '/');
            const auto root = name.upToFirstOccurrenceOf ("/", false, false);
            if (! name.containsChar ('/'))
                single = false;
            else if (commonRoot.isEmpty())
                commonRoot = root;
            else if (root != commonRoot)
                single = false;
        }

        destination.deleteRecursively();
        if (! destination.createDirectory())
            return u ("No se puede crear ") + destination.getFullPathName();

        for (int i = 0; i < zip.getNumEntries(); ++i)
        {
            const auto* entry = zip.getEntry (i);
            const auto relative = library::safeRelativePath (entry->filename.toStdString(), single);
            if (relative.empty())
                continue;
            const auto target = destination.getChildFile (juce::String::fromUTF8 (relative.c_str()));
            if (! target.isAChildOf (destination))
                continue;
            if (entry->filename.endsWithChar ('/'))
            {
                target.createDirectory();
                continue;
            }
            target.getParentDirectory().createDirectory();
            std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (i));
            juce::FileOutputStream out (target);
            if (in == nullptr || ! out.openedOk())
                return u ("No se pudo extraer ") + entry->filename;
            out.setPosition (0);
            out.truncate();
            out.writeFromInputStream (*in, -1);
            out.flush();
            if (out.getStatus().failed())
                return u ("Error al extraer ") + entry->filename + u (" (¿disco lleno?).");
        }

        if (! destination.getChildFile (executableName).existsAsFile())
            return u ("El paquete no contiene ") + executableName + ".";
        return {};
    }

    juce::String prepareUpdate (const ReleaseInfo& release, juce::File& prepared,
                                const std::function<bool (double, const juce::String&)>& keepGoing)
    {
        const auto folder = updatesFolder().getChildFile (juce::String (toString (release.version)));
        if (! folder.createDirectory())
            return u ("No se puede crear ") + folder.getFullPathName();

        if (! release.assetUrl.startsWith ("https://"))
            return u ("Dirección de descarga no válida.");

        // Huella esperada
        auto expected = release.sha256;
        if (expected.isEmpty() && release.checksumsUrl.startsWith ("https://"))
        {
            int status = 0;
            const auto sums = fetchText (juce::URL (release.checksumsUrl), "User-Agent: AudioMasterTool\r\n", status);
            if (status == 200)
                expected = juce::String (findChecksum (sums.toStdString(), release.assetName.toStdString()));
        }
        if (expected.isEmpty())
            return u ("La versión publicada no trae huella SHA-256 del paquete; por seguridad no se instala.");

        // Descarga
        const auto package = folder.getChildFile ("paquete.zip");
        {
            int status = 0;
            auto in = open (juce::URL (release.assetUrl), "User-Agent: AudioMasterTool\r\n", status);
            if (in == nullptr || status != 200)
                return u ("No se pudo descargar la actualización (código ") + juce::String (status) + ").";

            juce::FileOutputStream out (package);
            if (! out.openedOk())
                return u ("No se puede escribir en ") + package.getFullPathName();
            out.setPosition (0);
            out.truncate();

            const auto total = release.assetSize > 0 ? release.assetSize : in->getTotalLength();
            const auto limit = std::max<juce::int64> (total, 0) * 2 + 64ll * 1024 * 1024;
            juce::HeapBlock<char> buffer (256 * 1024);
            juce::int64 done = 0;
            while (! in->isExhausted())
            {
                const int n = in->read (buffer.get(), 256 * 1024);
                if (n < 0)
                    return u ("Error de red durante la descarga.");
                if (n == 0)
                    continue;
                if (! out.write (buffer.get(), static_cast<size_t> (n)))
                    return u ("Error al escribir la descarga (¿disco lleno?).");
                done += n;
                if (done > limit)
                    return u ("La descarga es mayor de lo esperado; se ha detenido por seguridad.");
                if (keepGoing && ! keepGoing (total > 0 ? 0.85 * static_cast<double> (done) / static_cast<double> (total) : -1.0,
                                              u ("Descargando...")))
                    return u ("Cancelado.");
            }
            out.flush();
            if (out.getStatus().failed())
                return u ("Error al escribir la descarga.");
        }

        // Comprobación
        if (keepGoing && ! keepGoing (0.88, u ("Comprobando la huella...")))
            return u ("Cancelado.");
        {
            juce::FileInputStream in (package);
            const auto hash = juce::SHA256 (in).toHexString();
            if (! hash.equalsIgnoreCase (expected))
            {
                package.deleteFile();
                return u ("El paquete descargado no coincide con su huella SHA-256. No se ha instalado nada.");
            }

            // Firma: prueba que el paquete lo publicó quien tiene la clave privada (no basta con la huella,
            // que viene de la misma publicación)
            if (const auto key = updatePublicKey(); key.isNotEmpty())
            {
                if (! release.signatureUrl.startsWith ("https://"))
                {
                    package.deleteFile();
                    return u ("La versión publicada no está firmada; por seguridad no se instala.");
                }
                int status = 0;
                const auto signature = fetchText (juce::URL (release.signatureUrl), "User-Agent: AudioMasterTool\r\n", status);
                if (status != 200)
                {
                    package.deleteFile();
                    return u ("No se pudo descargar la firma de la actualización (código ") + juce::String (status) + ").";
                }
                if (const auto error = checkPackageSignature (key, release.assetName, hash, signature); error.isNotEmpty())
                {
                    package.deleteFile();
                    return error;
                }
            }
        }

        // Extracción
        if (keepGoing && ! keepGoing (0.92, u ("Preparando los archivos...")))
            return u ("Cancelado.");
        const auto appFolder = folder.getChildFile ("programa");
        if (auto error = extractPackage (package, appFolder, executable); error.isNotEmpty())
            return error;

        package.deleteFile();
        prepared = appFolder;
        if (keepGoing)
            keepGoing (1.0, u ("Listo."));
        return {};
    }

    bool canWriteProgramFolder()
    {
        const auto folder = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
        const auto probe = folder.getNonexistentChildFile (".amt-prueba-escritura", ".tmp", false);
        const bool ok = probe.replaceWithText ("ok");
        probe.deleteFile();
        return ok;
    }

    void removeOldUpdates()
    {
        const auto current = currentVersion();
        for (const auto& entry : juce::RangedDirectoryIterator (updatesFolder(), false, "*", juce::File::findDirectories))
        {
            const auto v = parseVersion (entry.getFile().getFileName().toStdString());
            if (v.has_value() && compareVersions (*v, current) <= 0)
                entry.getFile().deleteRecursively();
        }
    }

    juce::String launchInstaller (const juce::File& prepared, bool restart)
    {
       #if ! JUCE_WINDOWS
        juce::ignoreUnused (prepared, restart);
        return u ("La instalación automática solo está disponible en Windows.");
       #else
        const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
        const auto target = exe.getParentDirectory();
        if (! prepared.getChildFile (executable).existsAsFile())
            return u ("La actualización preparada no es válida.");
        if (! canWriteProgramFolder())
            return u ("No se puede escribir en la carpeta del programa (") + target.getFullPathName()
                 + u ("). Cierra el programa y copia a mano el contenido de ") + prepared.getFullPathName() + ".";

        const auto script = updatesFolder().getChildFile ("aplicar-actualizacion.ps1");
        const auto backup = updatesFolder().getChildFile ("copia-anterior");
        const auto log = updatesFolder().getChildFile ("actualizacion.log");

        // Solo se tocan los archivos que trae el paquete: se guarda una copia de cada uno que se
        // sustituye y, si algo falla, se restauran y se borran los nuevos.
        const juce::String text = R"PS(# AudioMasterTool: aplica una actualización ya descargada y comprobada.
param([int]$ProcessId, [string]$Source, [string]$Target, [string]$Backup, [string]$Exe, [string]$Log, [switch]$NoRestart)
$ErrorActionPreference = 'Stop'
function Write-Log($m) { Add-Content -LiteralPath $Log -Value ("{0}  {1}" -f (Get-Date -Format s), $m) -Encoding UTF8 }
function Show-Error($m) {
    Add-Type -AssemblyName System.Windows.Forms
    [System.Windows.Forms.MessageBox]::Show($m, 'AudioMasterTool', 'OK', 'Error') | Out-Null
}
function Copy-WithRetry($from, $to) {
    for ($i = 0; $i -lt 10; $i++) {
        try { Copy-Item -LiteralPath $from -Destination $to -Force; return } catch { Start-Sleep -Milliseconds 500 }
    }
    Copy-Item -LiteralPath $from -Destination $to -Force
}

Write-Log "Esperando a que se cierre el programa ($ProcessId)"
try { Wait-Process -Id $ProcessId -Timeout 120 -ErrorAction SilentlyContinue } catch {}
Start-Sleep -Milliseconds 500
if (Get-Process -Id $ProcessId -ErrorAction SilentlyContinue) {
    Write-Log "El programa no se ha cerrado; se cancela."
    Show-Error "No se pudo actualizar: el programa sigue abierto."
    exit 1
}

$Source = $Source.TrimEnd('\')
if (Test-Path -LiteralPath $Backup) { Remove-Item -LiteralPath $Backup -Recurse -Force }
New-Item -ItemType Directory -Path $Backup -Force | Out-Null
$replaced = New-Object System.Collections.Generic.List[string]
$created = New-Object System.Collections.Generic.List[string]
$failed = $false

foreach ($file in Get-ChildItem -LiteralPath $Source -Recurse -File) {
    $rel = $file.FullName.Substring($Source.Length + 1)
    $dst = Join-Path $Target $rel
    $bak = Join-Path $Backup $rel
    try {
        New-Item -ItemType Directory -Path (Split-Path -Parent $dst) -Force | Out-Null
        if (Test-Path -LiteralPath $dst) {
            New-Item -ItemType Directory -Path (Split-Path -Parent $bak) -Force | Out-Null
            Copy-WithRetry $dst $bak
            $replaced.Add($rel)
        } else {
            $created.Add($rel)
        }
        Copy-WithRetry $file.FullName $dst
    } catch {
        Write-Log "Error con ${rel}: $_"
        $failed = $true
        break
    }
}

if ($failed) {
    Write-Log "Restaurando la versión anterior"
    foreach ($rel in $replaced) { try { Copy-WithRetry (Join-Path $Backup $rel) (Join-Path $Target $rel) } catch { Write-Log "No se pudo restaurar ${rel}: $_" } }
    foreach ($rel in $created) { try { Remove-Item -LiteralPath (Join-Path $Target $rel) -Force } catch {} }
    Show-Error "No se pudo instalar la actualización. Se ha dejado la versión anterior (detalles en $Log)."
    if (-not $NoRestart) { Start-Process -FilePath $Exe }
    exit 1
}

Write-Log ("Actualización instalada: {0} archivos" -f ($replaced.Count + $created.Count))

# Si el programa se instaló con AudioMasterTool-Setup.exe (en esta carpeta), «Aplicaciones» de Windows
# tiene que mostrar la versión nueva. El identificador es el AppId de packaging/instalador.iss.
try {
    $key = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\{6C1E4A72-3B8D-4F5E-9A21-7D0C5B9E8F43}_is1'
    if (Test-Path -LiteralPath $key) {
        $location = (Get-ItemProperty -LiteralPath $key -ErrorAction Stop).InstallLocation
        if ($location -and ([IO.Path]::GetFullPath($location).TrimEnd('\') -ieq [IO.Path]::GetFullPath($Target).TrimEnd('\'))) {
            $version = (Get-Item -LiteralPath $Exe).VersionInfo.ProductVersion
            if ($version) {
                Set-ItemProperty -LiteralPath $key -Name 'DisplayVersion' -Value $version
                Write-Log "Versión en Aplicaciones: $version"
            }
        }
    }
} catch { Write-Log "No se pudo cambiar la versión en Aplicaciones: $_" }
# La carpeta preparada ya no hace falta
try { Remove-Item -LiteralPath (Split-Path -Parent $Source) -Recurse -Force } catch {}
if (-not $NoRestart) { Start-Process -FilePath $Exe }
exit 0
)PS";

        {
            script.deleteFile();
            juce::FileOutputStream out (script);
            if (! out.openedOk())
                return u ("No se puede crear el script de actualización.");
            const unsigned char bom[] = { 0xef, 0xbb, 0xbf };   // UTF-8 con BOM: PowerShell 5 lo lee bien
            out.write (bom, 3);
            out.writeText (text.replace ("\n", "\r\n"), false, false, nullptr);
            out.flush();
            if (out.getStatus().failed())
                return u ("No se pudo escribir el script de actualización.");
        }

        const auto powershell = juce::File::getSpecialLocation (juce::File::windowsSystemDirectory)
                                    .getChildFile ("WindowsPowerShell").getChildFile ("v1.0").getChildFile ("powershell.exe");
        if (! powershell.existsAsFile())
            return u ("No se encuentra PowerShell en este equipo.");

        auto quote = [] (const juce::File& f) { return "\"" + f.getFullPathName() + "\""; };
        const auto args = juce::String ("-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File ") + quote (script)
                        + " -ProcessId " + juce::String (static_cast<int> (_getpid()))
                        + " -Source " + quote (prepared)
                        + " -Target " + quote (target)
                        + " -Backup " + quote (backup)
                        + " -Exe " + quote (exe)
                        + " -Log " + quote (log)
                        + (restart ? juce::String() : juce::String (" -NoRestart"));

        if (! powershell.startAsProcess (args))
            return u ("No se pudo lanzar el instalador.");
        return {};
       #endif
    }
}
