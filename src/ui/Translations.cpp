#include "ui/Translations.h"

#include <juce_core/juce_core.h>

namespace amt::ui
{
    void installSpanishTranslations()
    {
        // Formato de juce::LocalisedStrings: "original" = "traducción"
        static const char* const text = R"TXT(language: Spanish
countries: es

"Audio device type:" = "Controlador:"
"Device:" = "Dispositivo:"
"Output:" = "Salida:"
"Input:" = "Entrada:"
"Test" = "Probar"
"Plays a test tone" = "Reproduce un tono de prueba"
"Sample rate:" = "Frecuencia:"
"Audio buffer size:" = "Tamaño de búfer:"
"Active output channels:" = "Canales de salida:"
"Active input channels:" = "Canales de entrada:"
"Control Panel" = "Panel de control"
"Opens the device's own control panel" = "Abre el panel de control del propio dispositivo"
"Reset Device" = "Reiniciar dispositivo"
"Resets the audio interface - sometimes needed after changing a device's properties in its custom control panel" = "Reinicia la interfaz de audio. A veces hace falta tras cambiar ajustes en su panel de control"
"Show advanced settings..." = "Mostrar ajustes avanzados…"
"none" = "ninguno"
"Left" = "Izquierdo"
"Right" = "Derecho"
"(no audio input channels found)" = "(no hay canales de entrada)"
"(no audio output channels found)" = "(no hay canales de salida)"
"Active MIDI inputs:" = "Entradas MIDI activas:"
"No MIDI inputs available" = "No hay entradas MIDI"
"MIDI Output:" = "Salida MIDI:"
"Error when trying to open audio device!" = "Error al abrir el dispositivo de audio"
"Couldn't open the input device!" = "No se pudo abrir el dispositivo de entrada"
"Couldn't open the output device!" = "No se pudo abrir el dispositivo de salida"
"Couldn't open the output device (buffer size mismatch)" = "No se pudo abrir la salida (tamaño de búfer incompatible)"
"Couldn't start the input device!" = "No se pudo iniciar la entrada"
"Couldn't start the output device!" = "No se pudo iniciar la salida"
"The input and output devices don't share a common sample rate!" = "La entrada y la salida no tienen ninguna frecuencia en común"
"OK" = "Aceptar"
"Cancel" = "Cancelar"
"Open" = "Abrir"
"Save" = "Guardar"
"Choose" = "Elegir"
"file:" = "archivo:"
"folder:" = "carpeta:"
"Choose a file to open..." = "Elige un archivo para abrir…"
"Choose a file to save..." = "Elige dónde guardar…"
"Choose a directory..." = "Elige una carpeta…"
"File already exists" = "El archivo ya existe"
"There's already a file called: FLNM" = "Ya hay un archivo llamado FLNM"
"Are you sure you want to overwrite it?" = "¿Quieres sustituirlo?"
"Overwrite" = "Sustituir"
"Go up to parent directory" = "Subir a la carpeta superior"
"Yes" = "Sí"
"No" = "No"
)TXT";

        juce::LocalisedStrings::setCurrentMappings (new juce::LocalisedStrings (juce::String::fromUTF8 (text), false));
    }
}
