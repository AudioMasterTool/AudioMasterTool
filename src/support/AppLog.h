#pragma once

#include <juce_core/juce_core.h>

/**
    Registro del programa para los informes de errores.

    Cada sesión escribe en Registros/sesion.log (dentro de la carpeta de ajustes), línea a
    línea y vaciando al disco en cada una, para que lo escrito sobreviva a un cierre brusco.
    Una marca «en-curso» se crea al arrancar y se borra al cerrar bien: si al arrancar sigue
    ahí, la sesión anterior se cerró de forma inesperada (fallo, cierre forzado, corte de luz).
    Su registro se guarda aparte (cierre-<fecha>.log, los cinco últimos) para enviarlo.

    Los fallos graves (excepciones sin capturar, accesos a memoria inválidos) se anotan con
    su pila de llamadas si el sistema lo permite.

    Qué se registra: versión, sistema, idioma, cambios de página, el dispositivo de audio
    que se abre y sus errores, y los avisos de error que ve el usuario. No se registran
    contenidos (audio, letras, partituras) ni nada que se teclee.
*/
namespace amt::support
{
    struct PreviousSession
    {
        bool unexpectedClose = false;  // la sesión anterior no terminó bien
        juce::String started;          // cuándo empezó (texto)
        juce::String crashDetails;     // pila o excepción, si se pudo anotar
        juce::File log;                // su registro (cierre-<fecha>.log)
        bool pendingReport = false;    // aún no se ha enviado ni descartado
    };

    class AppLog
    {
    public:
        /** Arranca el registro. Llamar una vez, con el bloqueo de instancia única ya tomado. */
        static void start (const juce::File& settingsFolder, const juce::String& version, const juce::String& language);

        /** Cierre limpio: anota el final y quita la marca de sesión en curso. */
        static void stop();

        /** Añade una línea con la hora (desde cualquier hilo; no desde el hilo de audio). */
        static void write (const juce::String& line);

        /** Anota un fallo grave (excepción sin capturar). */
        static void writeCrash (const juce::String& details);

        static const PreviousSession& previous();

        /** El informe del cierre inesperado ya se ha enviado o descartado: no se vuelve a preguntar. */
        static void markPreviousHandled();

        /** Texto del registro de esta sesión (hasta el momento). */
        static juce::String currentText();

        /** Carpeta de los registros (Registros, dentro de la de ajustes). */
        static juce::File folder();

        static bool isRunning();
    };
}
