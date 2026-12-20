#pragma once

#include <cstddef>
#include <string>
#include <vector>

/**
    Informes de errores: el texto que se envía y las direcciones para mandarlo por correo o
    como issue de GitHub. C++ puro (sin JUCE) para poder probarlo; la recogida de datos del
    equipo y del registro está en la aplicación (support/ErrorReporter).

    Privacidad: el informe solo lleva lo que se ve en la vista previa. Las rutas de la
    carpeta del usuario, su nombre de usuario y el nombre del equipo se sustituyen antes de
    mostrarlo; el equipo (procesador, memoria, pantalla, tarjeta de sonido) solo si el
    usuario lo marca.
*/
namespace amt::support
{
    /** Datos del equipo: solo lo necesario para reproducir un fallo. Vacío = no se envía. */
    struct Hardware
    {
        std::string cpu;               // modelo del procesador
        int logicalCores = 0;
        int physicalCores = 0;
        int memoryMb = 0;
        std::string display;           // "1920 × 1080, escala 125 %"
        std::string audioType;         // "ASIO", "Windows Audio"...
        std::string audioDevice;       // nombre de la tarjeta o interfaz
        double sampleRate = 0.0;
        int bufferSize = 0;
        int inputChannels = 0, outputChannels = 0;

        bool empty() const noexcept;
    };

    struct ReportInput
    {
        std::string version;           // del programa
        std::string system;            // "Windows 11 (64 bits)"
        std::string language;          // "es" / "en"
        std::string description;       // lo que cuenta el usuario
        bool unexpectedClose = false;  // el informe es de un cierre inesperado
        std::string closeTime;         // cuándo empezó la sesión que se cerró mal
        std::string crashDetails;      // pila o excepción, si se pudo registrar
        std::string log;               // registro (la sesión anterior y/o la actual)
        bool includeHardware = false;
        Hardware hardware;
    };

    /** Rótulos del informe, para que salga en el idioma del programa. */
    struct ReportLabels
    {
        std::string title = "Informe de errores de AudioMasterTool";
        std::string version = "Versión";
        std::string system = "Sistema";
        std::string language = "Idioma";
        std::string whatHappened = "Qué ha pasado";
        std::string noDescription = "(sin descripción)";
        std::string unexpectedClose = "El programa se cerró de forma inesperada";
        std::string sessionStarted = "sesión iniciada";
        std::string crashDetails = "Detalles del fallo";
        std::string hardware = "Equipo";
        std::string cpu = "Procesador";
        std::string cores = "núcleos";
        std::string physical = "físicos";
        std::string memory = "Memoria";
        std::string display = "Pantalla";
        std::string audio = "Audio";
        std::string inputs = "entradas";
        std::string outputs = "salidas";
        std::string samples = "muestras";
        std::string log = "Registro";
        std::string emptyLog = "(vacío)";
        std::string cut = "[recortado: el informe completo va en el archivo adjunto]";
    };

    /**
        Quita del texto lo que identifica a la persona: cada ruta de su carpeta (con / o \,
        sin distinguir mayúsculas) pasa a ser "~", y su nombre de usuario y el del equipo
        pasan a "<usuario>" y "<equipo>" (palabras completas; nombres de menos de 3 letras
        no se tocan para no estropear el texto).
    */
    std::string anonymize (const std::string& text, const std::vector<std::string>& homeFolders,
                           const std::string& userName, const std::string& computerName);

    /** Texto completo del informe. */
    std::string buildReport (const ReportInput& input, const ReportLabels& labels = {});

    /** Codificación para URL (RFC 3986): todo salvo letras, cifras y -._~ va en %XX (UTF-8). */
    std::string percentEncode (const std::string& text);

    /**
        Recorta un texto UTF-8 para que, codificado, quepa en maxEncoded caracteres: deja el
        principio (cabecera y descripción) y el final (lo último del registro) y pone
        'marker' en medio. Nunca parte un carácter UTF-8.
    */
    std::string fitEncoded (const std::string& text, std::size_t maxEncoded, const std::string& marker);

    /**
        mailto: con asunto y cuerpo. Windows y muchos programas de correo no admiten
        direcciones largas: el cuerpo se recorta para que todo quepa en maxLength.
    */
    std::string mailtoUrl (const std::string& address, const std::string& subject, const std::string& body,
                           std::size_t maxLength = 1900, const std::string& cutMarker = "[...]");

    /** Página para abrir una issue en GitHub ya rellenada (owner/repo). Se recorta a maxLength. */
    std::string githubIssueUrl (const std::string& repository, const std::string& title, const std::string& body,
                                std::size_t maxLength = 7000, const std::string& cutMarker = "[...]");

    /** Últimas 'maxLines' líneas y como mucho 'maxBytes' bytes de un registro (sin partir UTF-8). */
    std::string tailOf (const std::string& log, std::size_t maxLines, std::size_t maxBytes);
}
