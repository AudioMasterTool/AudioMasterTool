# AudioMasterTool

Multiherramienta de audio para Windows (versión completa) y Android (versión Lite, más adelante).
Uso personal y para amigos.

## Estado actual — v0.1.0

| Módulo | Estado |
|---|---|
| Motor de audio (WASAPI / DirectSound), ajustes de dispositivo persistentes | ✅ |
| Metrónomo: 20–300 BPM, 1–16 tiempos, figura del pulso, subdivisiones (2, 3, 4), acento / normal / silencio por tiempo, 3 sonidos, volumen, tap tempo, atajos de teclado | ✅ |
| Afinador: cromático + 11 afinaciones (guitarra, bajo 4/5, ukelele, violín, viola, chelo…), La4 de 415 a 466 Hz, notación C D E o Do Re Mi, medidor de entrada | ✅ |
| Conversor de formatos, gestor de bibliotecas, VST3/SFZ | Siguiente fase |

## Atajos del metrónomo

| Tecla | Acción |
|---|---|
| Espacio | Iniciar / parar |
| ↑ / ↓ | ±1 BPM |
| Re Pág / Av Pág | ±5 BPM |
| T | Tap tempo |

## Compilar en Windows

Requisitos (gratis):

1. **Visual Studio 2022 o 2026 (Community)** con la carga de trabajo
   **"Desarrollo para el escritorio con C++"** (incluye CMake, Ninja y el compilador).
2. **Git para Windows**.

Pasos:

1. Visual Studio → *Clonar un repositorio* → `https://github.com/ccorderodev/AudioMasterTool`.
2. Visual Studio detecta `CMakePresets.json` y configura solo. La primera vez descarga JUCE
   (unos minutos; necesita Internet). En la ventana **Salida → CMake** debe terminar con
   `CMake generation finished`.
3. En la barra superior elige el preset **Windows x64 Release** (o Debug para depurar).
4. Elige el objetivo **AudioMasterTool.exe** y pulsa ▶.

Tests: menú *Prueba* → *Explorador de pruebas* → *Ejecutar todas*.

Desde la terminal ("Developer PowerShell for VS"):

```powershell
cmake --preset windows-release
cmake --build --preset release
ctest --preset tests
```

El ejecutable queda en `build\windows-release\AudioMasterTool_artefacts\Release\AudioMasterTool.exe`.
No necesita instalar nada más: el runtime de C++ va enlazado dentro.

JUCE se descarga en `build\<preset>\_deps\juce-src`. Si esa carpeta existe y tiene `modules\`, la descarga fue bien.

## Compilación automática (GitHub Actions)

Cada `push` a `main` compila en Windows, pasa los tests y deja un `.zip` con el `.exe` en la
pestaña **Actions** del repositorio (sección *Artifacts* de la ejecución).
Al crear una etiqueta `vX.Y.Z` se publica además una *Release* descargable.

## Estructura

```
src/dsp/        Algoritmos puros en C++ (sin JUCE), cubiertos por tests
src/core/       Motor de audio y comunicación entre hilos
src/ui/         Tema visual
src/modules/    Un directorio por herramienta (metrónomo, afinador, ajustes…)
tests/          Tests unitarios
```

Reglas de diseño:

- El hilo de audio nunca reserva memoria ni usa bloqueos.
- Toda la lógica de audio va en `src/dsp` y se prueba sin interfaz.
- Los textos con tildes se escriben con `ui::utf8 ("...")`.

## Datos guardados

Los ajustes se guardan en `%APPDATA%\AudioMasterTool\AudioMasterTool.settings`.
Para volver a la configuración inicial basta con borrar ese archivo.

## Licencia

JUCE se usa bajo AGPLv3, por lo que este proyecto también es AGPLv3: quien reciba el programa
tiene derecho a recibir su código fuente.
