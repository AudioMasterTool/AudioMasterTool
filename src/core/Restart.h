#pragma once

#include <atomic>

namespace amt
{
    /**
        Reinicio del programa (para aplicar el idioma). La interfaz lo pide y la aplicación,
        al cerrarse del todo (tras guardar los ajustes), abre otra vez el programa.
    */
    inline std::atomic<bool>& restartFlag() noexcept
    {
        static std::atomic<bool> flag { false };
        return flag;
    }

    inline void requestRestart() noexcept { restartFlag().store (true); }
    inline bool restartRequested() noexcept { return restartFlag().load(); }
    inline void cancelRestart() noexcept { restartFlag().store (false); }

    /** Argumento con el que se abre el programa nuevo: espera a que el anterior termine. */
    constexpr const char* restartedArgument = "--restarted";
}
