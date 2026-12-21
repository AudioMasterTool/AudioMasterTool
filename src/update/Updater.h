#pragma once

#include "update/Version.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <functional>

namespace amt::update
{
    /**
        Actualizaciones desde las versiones publicadas en GitHub (Releases).

        Cada versión publicada debe llevar el paquete (zip con AudioMasterTool.exe y
        el resto de archivos) y su huella SHA-256: la calcula GitHub (campo "digest")
        o se lee de un archivo SHA256SUMS.txt publicado junto al paquete. Sin huella
        no se instala nada.

        Si el programa se compiló con una clave pública (packaging/clave-actualizaciones.pub),
        además exige la firma del paquete (<paquete>.sig, ver update/Signature.h): sin ella, o
        si no es de esa clave, no se instala. La huella de GitHub solo prueba que el archivo llegó
        entero; la firma prueba que lo publicó quien tiene la clave privada.

        La instalación descarga y comprueba el paquete, lo extrae en
        %APPDATA%\AudioMasterTool\Actualizaciones y, al cerrar el programa,
        un script de PowerShell copia los archivos nuevos sobre la carpeta del
        programa (guardando antes una copia para volver atrás si falla) y lo abre
        de nuevo. Los ajustes, proyectos y bibliotecas están en otras carpetas y no se tocan.

        Las funciones que acceden a la red bloquean: llamarlas desde un hilo de trabajo.
    */
    struct ReleaseInfo
    {
        Version version { 0, 0, 0 };
        juce::String tag, name, notes, pageUrl;
        juce::String assetName, assetUrl, sha256;
        juce::String checksumsUrl;     // SHA256SUMS.txt si no hay digest
        juce::String signatureUrl;     // <paquete>.sig (firma Ed25519)
        juce::int64 assetSize = 0;
    };

    struct CheckOutcome
    {
        bool ok = false;
        bool newer = false;
        ReleaseInfo release;
        juce::String message;
    };

    /** Repositorio y nombre del paquete (fijados al compilar). */
    juce::String repository();
    juce::String packageName();
    /** Clave pública de las firmas (hexadecimal; vacía si el programa no exige firma). */
    juce::String updatePublicKey();

    /**
        Comprueba la firma (texto hexadecimal del .sig) de un paquete con esa huella SHA-256.
        Devuelve un error o vacío.
    */
    juce::String checkPackageSignature (const juce::String& publicKeyHex, const juce::String& packageName,
                                        const juce::String& sha256Hex, const juce::String& signatureText);
    Version currentVersion();

    /** Interpreta la respuesta de /releases/latest (separado para poder probarlo). */
    CheckOutcome parseRelease (const juce::String& json, const juce::String& assetName, const Version& current);

    CheckOutcome checkForUpdate();

    /** Carpeta de trabajo de las actualizaciones. */
    juce::File updatesFolder();

    /**
        Descarga, comprueba y extrae la versión. Devuelve la carpeta con los archivos nuevos
        (vía 'prepared') o un mensaje de error.
    */
    juce::String prepareUpdate (const ReleaseInfo& release, juce::File& prepared,
                                const std::function<bool (double progress, const juce::String& stage)>& keepGoing);

    /**
        Extrae el paquete en 'destination' sin salir de ella. Si todo va dentro de una
        sola carpeta raíz, se quita. Exige que contenga el ejecutable.
    */
    juce::String extractPackage (const juce::File& zipFile, const juce::File& destination, const juce::String& executableName);

    /** Comprueba si el programa se puede actualizar sin permisos de administrador. */
    bool canWriteProgramFolder();

    /**
        Lanza el script que aplica la actualización cuando el programa se cierre y, si 'restart',
        vuelve a abrirlo. Después hay que cerrar el programa. Solo Windows.
    */
    juce::String launchInstaller (const juce::File& prepared, bool restart = true);

    /** Borra las actualizaciones descargadas de versiones que ya no son más nuevas que la actual. */
    void removeOldUpdates();
}
