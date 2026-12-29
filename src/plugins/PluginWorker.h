#pragma once

#include <juce_core/juce_core.h>

namespace amt::plugins
{
    /** El programa se ha arrancado para alojar un plugin (lo dice su línea de órdenes). */
    bool isWorkerCommand (const juce::String& commandLine);

    /**
        Se conecta con el programa que lo arrancó y atiende sus órdenes en el hilo de mensajes. Al perder la conexión, el
        proceso termina. false si no se pudo conectar. Llamar con el gestor de mensajes ya en marcha.
    */
    bool startWorker (const juce::String& commandLine);
}
