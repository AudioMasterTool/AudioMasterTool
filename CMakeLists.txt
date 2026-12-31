cmake_minimum_required(VERSION 3.22)

project(AudioMasterTool VERSION 0.52.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Runtime de MSVC enlazado de forma estática: el .exe funciona sin instalar
# el "Visual C++ Redistributable" en el PC de destino.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(AMT_BUILD_APP   "Compilar la aplicación (requiere JUCE)" ON)
option(AMT_BUILD_TESTS "Compilar los tests unitarios"           ON)
option(AMT_ASIO "Dispositivos ASIO en Windows (latencia mínima; cabeceras del SDK de Steinberg incluidas en JUCE, licencia GPLv3)" ON)
option(AMT_BLUETOOTH_MIDI "Teclados MIDI por Bluetooth en Windows 10/11 (API WinRT de JUCE, experimental)" ON)
# Actualizaciones: repositorio de GitHub cuyas versiones publicadas (Releases) se consultan,
# y nombre del paquete .zip que se descarga de cada versión.
set(AMT_UPDATE_REPOSITORY "AudioMasterTool/AudioMasterTool" CACHE STRING "Repositorio de GitHub (propietario/nombre) para las actualizaciones")
set(AMT_UPDATE_PACKAGE "AudioMasterTool-windows-x64.zip" CACHE STRING "Nombre del paquete de cada versión publicada")
set(AMT_SUPPORT_EMAIL "sondela.soporte@gmail.com" CACHE STRING "Correo al que se envían los informes de errores")
option(AMT_BUNDLE_FFMPEG "Incluir FFmpeg (LGPL) junto al ejecutable (solo Windows)" ON)

# MSVC: los fuentes están en UTF-8 (textos con tildes). Afecta a todos los targets.
add_compile_options("$<$<CXX_COMPILER_ID:MSVC>:/utf-8>")

# -----------------------------------------------------------------------------
# Idioma de la interfaz (C++ puro): traducciones español → inglés.
# -----------------------------------------------------------------------------
add_library(amt_i18n STATIC src/i18n/I18n.cpp)
target_include_directories(amt_i18n PUBLIC src)
set_target_properties(amt_i18n PROPERTIES POSITION_INDEPENDENT_CODE ON)

# -----------------------------------------------------------------------------
# Biblioteca DSP pura (sin dependencias). Se prueba con los tests unitarios.
# -----------------------------------------------------------------------------
add_library(amt_dsp STATIC
    src/dsp/PitchDetector.cpp
    src/dsp/PitchSmoother.cpp
    src/dsp/MetronomeEngine.cpp
    src/dsp/ClickSynth.cpp
    src/dsp/TapTempo.cpp
    src/dsp/NoteUtils.cpp
    src/dsp/TunerPresets.cpp
    src/dsp/TestSynth.cpp
    src/dsp/SpectralEdit.cpp
    src/dsp/SubSynth.cpp
    src/dsp/Transients.cpp
    src/dsp/MixMeter.cpp
    src/dsp/OnsetAlign.cpp
    src/dsp/fx/Bands.cpp
    src/dsp/fx/Clipper.cpp
    src/dsp/fx/Effects.cpp
    src/dsp/fx/MatchedFilters.cpp
    src/dsp/fx/Oversampler4x.cpp
    src/dsp/fx/ParametricEq.cpp
    src/dsp/fx/Presets.cpp
    src/dsp/fx/Saturation.cpp
    src/dsp/fx/Sidechain.cpp
    src/dsp/fx/TrebleFilter.cpp
    src/dsp/fx/Utility.cpp
    src/dsp/DrumSynth.cpp
    src/dsp/DrumSampler.cpp
    src/dsp/Fft.cpp
    src/dsp/TempoEstimator.cpp
    src/dsp/PitchCorrector.cpp
    src/dsp/Loudness.cpp
    src/dsp/PitchEdit.cpp
    src/dsp/Chroma.cpp
    src/dsp/BeatTracker.cpp
    src/dsp/Harmony.cpp
    src/dsp/SongAnalysis.cpp
    src/dsp/Mastering.cpp
    src/dsp/AudioEdit.cpp
    src/dsp/Dereverb.cpp
    src/dsp/Repair.cpp
    src/dsp/ClockBridge.cpp
    src/dsp/Convolver.cpp
    src/dsp/fx/Impulses.cpp
    src/dsp/fx/ImpulseEffect.cpp
    src/dsp/DjEq.cpp
    src/dsp/DjFx.cpp
    src/dsp/Resampler.cpp
    src/dsp/LatencyProbe.cpp
    src/drums/DrumPattern.cpp
)
target_include_directories(amt_dsp PUBLIC src)
set_target_properties(amt_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(amt_dsp PUBLIC amt_i18n)

# -----------------------------------------------------------------------------
# Lógica del conversor (argumentos de FFmpeg, progreso, nombres). Sin JUCE.
# -----------------------------------------------------------------------------
add_library(amt_convert STATIC
    src/convert/ConversionSpec.cpp
    src/convert/FfmpegOutput.cpp
    src/convert/OutputNaming.cpp
)
target_include_directories(amt_convert PUBLIC src)
set_target_properties(amt_convert PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_link_libraries(amt_convert PUBLIC amt_i18n)

# -----------------------------------------------------------------------------
# Monocypher 4.0.2 (BSD-2 o CC0): firmas Ed25519 de las versiones publicadas.
# Se fija por commit; solo los dos archivos .c que hacen falta.
# -----------------------------------------------------------------------------
include(FetchContent)
FetchContent_Declare(monocypher
    GIT_REPOSITORY https://github.com/LoupVaillant/Monocypher.git
    GIT_TAG        0d85f98c9d9b0227e42cf795cb527dff372b40a4
    SOURCE_SUBDIR  no-cmake)
FetchContent_MakeAvailable(monocypher)
add_library(amt_monocypher STATIC
    "${monocypher_SOURCE_DIR}/src/monocypher.c"
    "${monocypher_SOURCE_DIR}/src/optional/monocypher-ed25519.c")
target_include_directories(amt_monocypher SYSTEM PUBLIC
    "${monocypher_SOURCE_DIR}/src" "${monocypher_SOURCE_DIR}/src/optional")
set_target_properties(amt_monocypher PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Clave pública con la que se comprueban las actualizaciones (packaging/clave-actualizaciones.pub,
# 64 cifras hexadecimales). Sin ese archivo, las actualizaciones se comprueban solo con su huella.
set(AMT_UPDATE_PUBLIC_KEY "")
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/packaging/clave-actualizaciones.pub")
    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/packaging/clave-actualizaciones.pub" AMT_UPDATE_PUBLIC_KEY)
    string(STRIP "${AMT_UPDATE_PUBLIC_KEY}" AMT_UPDATE_PUBLIC_KEY)
    if (NOT AMT_UPDATE_PUBLIC_KEY MATCHES "^[0-9a-fA-F]+$")
        message(FATAL_ERROR "packaging/clave-actualizaciones.pub no es una clave pública válida")
    endif()
    string(LENGTH "${AMT_UPDATE_PUBLIC_KEY}" AMT_KEY_LENGTH)
    if (NOT AMT_KEY_LENGTH EQUAL 64)
        message(FATAL_ERROR "packaging/clave-actualizaciones.pub tiene que tener 64 cifras hexadecimales")
    endif()
endif()

# -----------------------------------------------------------------------------
# MIDI (cola hacia el hilo de audio) y catálogo de la biblioteca. Sin JUCE.
# -----------------------------------------------------------------------------
add_library(amt_core_logic STATIC
    src/midi/MidiCapture.cpp
    src/midi/MidiEventQueue.cpp
    src/library/LibraryIndex.cpp
    src/library/ContentCatalog.cpp
    src/studio/Timeline.cpp
    src/studio/StripSilence.cpp
    src/studio/TempoMap.cpp
    src/studio/Automation.cpp
    src/studio/MidiSequence.cpp
    src/studio/MidiEffects.cpp
    src/theory/MusicTheory.cpp
    src/compose/Composer.cpp
    src/compose/SongCheck.cpp
    src/update/Version.cpp
    src/update/Signature.cpp
    src/score/Score.cpp
    src/score/PlaceNotes.cpp
    src/score/MidiFile.cpp
    src/score/LeadSheet.cpp
    src/transcription/Transcription.cpp
    src/transcription/DrumTranscription.cpp
    src/transcription/BeatModel.cpp
    src/help/HelpDoc.cpp
    src/support/ReportText.cpp
    src/media/WavRepair.cpp
    src/singing/Lyrics.cpp
    src/singing/VocalLine.cpp
)
target_include_directories(amt_core_logic PUBLIC src)
set_target_properties(amt_core_logic PROPERTIES POSITION_INDEPENDENT_CODE ON)
find_package(Threads REQUIRED)
target_link_libraries(amt_core_logic PUBLIC Threads::Threads amt_dsp PRIVATE amt_monocypher)

foreach (lib amt_i18n amt_dsp amt_convert amt_core_logic)
    if (MSVC)
        target_compile_options(${lib} PRIVATE /W4 /permissive-)
    else()
        target_compile_options(${lib} PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    endif()
endforeach()

# -----------------------------------------------------------------------------
# Tests
# -----------------------------------------------------------------------------
if (AMT_BUILD_TESTS)
    enable_testing()
    add_executable(amt_tests
        tests/TestMain.cpp
        tests/TestNoteUtils.cpp
        tests/TestPitchDetector.cpp
        tests/TestMetronome.cpp
        tests/TestTapTempo.cpp
        tests/TestMidiCapture.cpp
        tests/TestConversion.cpp
        tests/TestMidiAndLibrary.cpp
        tests/TestMidiTiming.cpp
        tests/TestTestSynth.cpp
        tests/TestEffects.cpp
        tests/TestStudio.cpp
        tests/TestTempoAndAutomation.cpp
        tests/TestDrums.cpp
        tests/TestUpdate.cpp
        tests/TestScore.cpp
        tests/TestTranscription.cpp
        tests/TestPitchCorrector.cpp
        tests/TestHelp.cpp
        tests/TestLoudness.cpp
        tests/TestPitchEdit.cpp
        tests/TestAnalysis.cpp
        tests/TestMastering.cpp
        tests/TestEditing.cpp
        tests/TestSpectralEdit.cpp
        tests/TestStripSilence.cpp
        tests/TestTransients.cpp
        tests/TestDereverb.cpp
        tests/TestRepair.cpp
        tests/TestClockBridge.cpp
        tests/TestConvolver.cpp
        tests/TestImpulses.cpp
        tests/TestMidiEffects.cpp
        tests/TestAudioEdit.cpp
        tests/TestMidiSequence.cpp
        tests/TestMusicTheory.cpp
        tests/TestDjEq.cpp
        tests/TestComposer.cpp
        tests/TestReport.cpp
        tests/TestWavRepair.cpp
        tests/TestSignature.cpp
        tests/TestDrumTranscription.cpp
        tests/TestResampler.cpp
        tests/TestParametricEq.cpp
        tests/TestSidechain.cpp
        tests/TestTrebleFilter.cpp
        tests/TestUtility.cpp
        tests/TestSaturation.cpp
        tests/TestLatencyProbe.cpp
        tests/TestSinging.cpp
        tests/TestOnsetAlign.cpp
        tests/TestNewEffects.cpp
        tests/TestSubSynth.cpp
        tests/TestSongCheck.cpp
    )
    target_compile_definitions(amt_tests PRIVATE AMT_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(amt_tests PRIVATE amt_dsp amt_convert amt_core_logic)
    add_test(NAME amt_tests COMMAND amt_tests)
endif()

# -----------------------------------------------------------------------------
# Aplicación JUCE
# -----------------------------------------------------------------------------
if (AMT_BUILD_APP)
    include(FetchContent)
    # Versión fijada para que todas las compilaciones sean reproducibles.
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.15
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)

    # --- Motores de instrumentos de muestras ---------------------------------
    # sfizz (BSD-2): reproductor SFZ completo. Solo la biblioteca estática.
    set(SFIZZ_JACK OFF CACHE BOOL "" FORCE)
    set(SFIZZ_RENDER OFF CACHE BOOL "" FORCE)
    set(SFIZZ_SHARED OFF CACHE BOOL "" FORCE)
    set(SFIZZ_TESTS OFF CACHE BOOL "" FORCE)
    set(SFIZZ_BENCHMARKS OFF CACHE BOOL "" FORCE)
    set(SFIZZ_DEMOS OFF CACHE BOOL "" FORCE)
    set(SFIZZ_DEVTOOLS OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(sfizz
        GIT_REPOSITORY https://github.com/sfztools/sfizz.git
        GIT_TAG        1.2.3
        GIT_SHALLOW    TRUE
        GIT_SUBMODULES_RECURSE TRUE)
    # sfizz y sus dependencias se escriben para C++17 (con C++20 los literales u8 no compilan).
    # Se fija aquí para que no herede el C++20 del proyecto al volver a configurar.
    set(AMT_SAVED_CXX_STANDARD ${CMAKE_CXX_STANDARD})
    set(CMAKE_CXX_STANDARD 17)
    if (NOT MSVC)
        # Con GCC, Abseil se quedaba en C++14 (su propio string_view) y sfizz en C++17
        # (std::string_view): el enlazado fallaba. Abseil usa el mismo estándar que sfizz.
        set(ABSL_PROPAGATE_CXX_STD ON CACHE BOOL "" FORCE)
        # sfizz crea esta variable en la caché con 14 la primera vez que se configura, y eso borra el 17
        # de arriba. Si ya existe, no la toca.
        if (NOT DEFINED CACHE{CMAKE_CXX_STANDARD})
            set(CMAKE_CXX_STANDARD 17 CACHE STRING "Estándar de C++ de sfizz y sus dependencias")
            set(CMAKE_CXX_STANDARD 17)
        endif()
    endif()
    FetchContent_MakeAvailable(sfizz)
    set(CMAKE_CXX_STANDARD ${AMT_SAVED_CXX_STANDARD})

    # Fallos de sfizz corregidos en el código descargado (la lista y el porqué, en ese archivo)
    include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/CorregirSfizz.cmake")
    # Algunos targets de sfizz piden C++14 y usan literales flotantes hexadecimales (C++17):
    # MSVC los acepta igual, GCC y Clang no. Se suben a C++17.
    foreach (sfizz_target sfizz_internal sfizz_static sfizz_parser sfizz_messaging)
        if (TARGET ${sfizz_target})
            set_target_properties(${sfizz_target} PROPERTIES CXX_STANDARD 17)
        endif()
    endforeach()

    # Lectura de los SFZ (zonas, teclas, piezas internas) con el analizador de sfizz.
    # C++17 como sfizz: sus cabeceras no compilan en C++20.
    add_library(amt_sfz STATIC src/sfz/SfzFile.cpp)
    target_include_directories(amt_sfz PUBLIC src)
    target_link_libraries(amt_sfz PRIVATE sfizz::parser)
    set_target_properties(amt_sfz PROPERTIES CXX_STANDARD 17 POSITION_INDEPENDENT_CODE ON)

    # TinySoundFont (MIT): reproductor SoundFont 2 de un solo archivo de cabecera.
    FetchContent_Declare(tinysoundfont
        GIT_REPOSITORY https://github.com/schellingb/TinySoundFont.git
        GIT_TAG        a3621a19c6504885cd9583e6e26c35bc954fc8ec
        SOURCE_SUBDIR  no-cmake)   # solo se descarga; no tiene proyecto propio que compilar
    FetchContent_MakeAvailable(tinysoundfont)

    # Signalsmith Stretch (MIT): cambio de tempo y de tono del reproductor de práctica.
    # Solo cabeceras; se fijan los dos repositorios por commit (1.4.0 y linear 0.6.6).
    FetchContent_Declare(signalsmith_stretch
        GIT_REPOSITORY https://github.com/Signalsmith-Audio/signalsmith-stretch.git
        GIT_TAG        a670068d9aeb64913331d5cc29337b19a457a7df
        SOURCE_SUBDIR  no-cmake)
    FetchContent_Declare(signalsmith_linear
        GIT_REPOSITORY https://github.com/Signalsmith-Audio/linear.git
        GIT_TAG        7bb1c8f36794d6980080ce817c91f8da8fe56a66
        SOURCE_SUBDIR  no-cmake)
    FetchContent_MakeAvailable(signalsmith_stretch signalsmith_linear)

    # Ableton Link 4.1.1 (GPL-2.0 o posterior): tocar a la vez que otros programas de la red. Solo cabeceras, con
    # ASIO de Christopher Kohlhoff (BSL-1.0, no tiene que ver con el de Steinberg) dentro. Fijado por commit.
    FetchContent_Declare(ableton_link
        GIT_REPOSITORY https://github.com/Ableton/link.git
        GIT_TAG        5ba907ae027a8c2ec8824463e37296dcefc5e9be
        GIT_SUBMODULES modules/asio-standalone
        SOURCE_SUBDIR  no-cmake)
    FetchContent_MakeAvailable(ableton_link)
    add_library(amt_link STATIC src/sync/LinkSession.cpp)
    target_include_directories(amt_link PUBLIC src)
    target_include_directories(amt_link SYSTEM PRIVATE
        "${ableton_link_SOURCE_DIR}/include" "${ableton_link_SOURCE_DIR}/modules/asio-standalone/asio/include")
    set_target_properties(amt_link PROPERTIES POSITION_INDEPENDENT_CODE ON)
    if (WIN32)
        target_compile_definitions(amt_link PRIVATE LINK_PLATFORM_WINDOWS=1 INCL_EXTRA_HTON_FUNCTIONS=1 NOMINMAX _WIN32_WINNT=0x0A00 _SCL_SECURE_NO_WARNINGS)
        target_compile_options(amt_link PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/bigobj>)
        target_link_libraries(amt_link PUBLIC ws2_32 iphlpapi winmm)
    elseif (APPLE)
        target_compile_definitions(amt_link PRIVATE LINK_PLATFORM_MACOSX=1 LINK_PLATFORM_UNIX=1)
    else()
        target_compile_definitions(amt_link PRIVATE LINK_PLATFORM_LINUX=1 LINK_PLATFORM_UNIX=1)
        target_link_libraries(amt_link PUBLIC atomic pthread)
    endif()

    # TagLib 2.3.2 (LGPL-2.1 o MPL-1.1, se usa bajo LGPL-2.1): etiquetas y carátulas de MP3, FLAC,
    # Ogg/Opus, M4A, WAV, AIFF... y utfcpp 4.2.0 (BSL-1.0), que TagLib necesita. Biblioteca estática.
    FetchContent_Declare(utfcpp
        GIT_REPOSITORY https://github.com/nemtrif/utfcpp.git
        GIT_TAG        v4.2.0
        GIT_SHALLOW    TRUE
        SOURCE_SUBDIR  no-cmake)
    FetchContent_MakeAvailable(utfcpp)
    set(utf8cpp_INCLUDE_DIR "${utfcpp_SOURCE_DIR}/source" CACHE PATH "Cabeceras de utfcpp para TagLib" FORCE)
    FetchContent_Declare(taglib
        GIT_REPOSITORY https://github.com/taglib/taglib.git
        GIT_TAG        v2.3.2
        GIT_SHALLOW    TRUE
        GIT_SUBMODULES "")
    set(AMT_SAVED_BUILD_SHARED_LIBS ${BUILD_SHARED_LIBS})
    set(BUILD_SHARED_LIBS OFF)
    set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(BUILD_BINDINGS OFF CACHE BOOL "" FORCE)
    set(WITH_ZLIB OFF CACHE BOOL "" FORCE)        # solo para marcos ID3v2 comprimidos (rarísimos)
    FetchContent_MakeAvailable(taglib)
    set(BUILD_SHARED_LIBS ${AMT_SAVED_BUILD_SHARED_LIBS})
    set(AMT_TAGLIB_INCLUDES "${taglib_SOURCE_DIR}/taglib" "${taglib_SOURCE_DIR}/taglib/toolkit" "${taglib_SOURCE_DIR}/taglib/mpeg"
        "${taglib_SOURCE_DIR}/taglib/mpeg/id3v2" "${taglib_BINARY_DIR}")

    # ONNX Runtime 1.22.0 (Microsoft, MIT) para el separador y el transcriptor. Se carga al usarlo:
    # si faltara la DLL, el resto del programa funciona. En Windows es la versión con DirectML
    # (tarjeta gráfica), que necesita DirectML 1.15.4: se incluye el redistribuible oficial porque
    # el DirectML.dll que trae Windows en System32 es más antiguo.
    option(AMT_ONNXRUNTIME "Incluir ONNX Runtime (separador de pistas)" ON)
    set(AMT_ORT_INCLUDE "")
    set(AMT_ORT_FILES "")
    set(AMT_DML_LICENSE "")
    if (AMT_ONNXRUNTIME AND WIN32)
        FetchContent_Declare(onnxruntime_bin
            URL      https://github.com/microsoft/onnxruntime/releases/download/v1.22.0/Microsoft.ML.OnnxRuntime.DirectML.1.22.0.nupkg
            URL_HASH SHA256=b38d92c31d202d1dc772af9416fe30b6abae8527651e742c380c2d131e5f1817
            DOWNLOAD_NAME onnxruntime-directml-1.22.0.zip
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
        FetchContent_MakeAvailable(onnxruntime_bin)
        set(AMT_ORT_INCLUDE "${onnxruntime_bin_SOURCE_DIR}/build/native/include")
        set(AMT_ORT_FILES "${onnxruntime_bin_SOURCE_DIR}/runtimes/win-x64/native/onnxruntime.dll"
                          "${onnxruntime_bin_SOURCE_DIR}/runtimes/win-x64/native/onnxruntime_providers_shared.dll")
        set(AMT_ORT_LICENSE "${onnxruntime_bin_SOURCE_DIR}/LICENSE")
        set(AMT_ORT_NOTICES "${onnxruntime_bin_SOURCE_DIR}/ThirdPartyNotices.txt")

        # DirectML 1.15.4 (Microsoft.AI.DirectML, firmado por Microsoft; unos 200 MB de descarga,
        # de los que solo se usa DirectML.dll de x64). Su licencia permite redistribuirlo dentro de
        # aplicaciones que usan frameworks de aprendizaje automático, solo en Windows y Xbox.
        FetchContent_Declare(directml_bin
            URL      https://www.nuget.org/api/v2/package/Microsoft.AI.DirectML/1.15.4
            URL_HASH SHA256=4e7cb7ddce8cf837a7a75dc029209b520ca0101470fcdf275c1f49736a3615b9
            DOWNLOAD_NAME microsoft.ai.directml.1.15.4.zip
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
        FetchContent_MakeAvailable(directml_bin)
        list(APPEND AMT_ORT_FILES "${directml_bin_SOURCE_DIR}/bin/x64-win/DirectML.dll")
        set(AMT_DML_LICENSE "${directml_bin_SOURCE_DIR}/LICENSE.txt")
    elseif (AMT_ONNXRUNTIME AND UNIX AND NOT APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
        FetchContent_Declare(onnxruntime_bin
            URL      https://github.com/microsoft/onnxruntime/releases/download/v1.22.0/onnxruntime-linux-x64-1.22.0.tgz
            URL_HASH SHA256=8344d55f93d5bc5021ce342db50f62079daf39aaafb5d311a451846228be49b3
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
        FetchContent_MakeAvailable(onnxruntime_bin)
        set(AMT_ORT_INCLUDE "${onnxruntime_bin_SOURCE_DIR}/include")
        file(GLOB AMT_ORT_FILES "${onnxruntime_bin_SOURCE_DIR}/lib/libonnxruntime*.so*")
        set(AMT_ORT_LICENSE "${onnxruntime_bin_SOURCE_DIR}/LICENSE")
        set(AMT_ORT_NOTICES "${onnxruntime_bin_SOURCE_DIR}/ThirdPartyNotices.txt")
    endif()

    # --- Avisos de licencia de las bibliotecas incluidas en el ejecutable ---------
    set(AMT_NOTICES "${CMAKE_CURRENT_BINARY_DIR}/LICENCIAS-TERCEROS.txt")
    file(WRITE "${AMT_NOTICES}"
"AudioMasterTool se distribuye bajo la GNU Affero General Public License v3 (archivo LICENSE).\n"
"Incluye software de terceros. Sus licencias y avisos de copyright (créditos completos en CREDITOS.md):\n\n")
    set(AMT_LICENSE_FILES
        "JUCE (usado bajo AGPLv3)|${juce_SOURCE_DIR}/LICENSE.md"
        "SDK de ASIO de Steinberg (usado bajo GPLv3)|${juce_SOURCE_DIR}/modules/juce_audio_devices/native/asio/LICENSE.txt"
        "sfizz|${sfizz_SOURCE_DIR}/LICENSE"
        "TinySoundFont|${tinysoundfont_SOURCE_DIR}/LICENSE"
        "Signalsmith Stretch|${signalsmith_stretch_SOURCE_DIR}/LICENSE.txt"
        "ONNX Runtime (sus componentes de terceros están en ONNXRUNTIME-TERCEROS.txt)|${AMT_ORT_LICENSE}"
        "Ableton Link (se usa bajo la GPL, versión 2 o posterior; el código fuente está en https://github.com/Ableton/link)|${ableton_link_SOURCE_DIR}/LICENSE.md"
        "Asio de Christopher M. Kohlhoff (parte de Ableton Link)|${ableton_link_SOURCE_DIR}/modules/asio-standalone/LICENSE_1_0.txt"
        "Signalsmith Linear (parte de Signalsmith Stretch)|${signalsmith_linear_SOURCE_DIR}/LICENSE.txt"
        "TagLib (se usa bajo la LGPL 2.1; el código fuente está en https://github.com/taglib/taglib)|${taglib_SOURCE_DIR}/COPYING.LGPL"
        "pyaaf2 (genera las definiciones comunes de los AAF)|${CMAKE_CURRENT_SOURCE_DIR}/resources/exchange/PYAAF2-LICENSE.txt"
        "utfcpp (parte de TagLib)|${utfcpp_SOURCE_DIR}/LICENSE"
        "Abseil (parte de sfizz)|${sfizz_SOURCE_DIR}/external/abseil-cpp/LICENSE"
        "ghc::filesystem (parte de sfizz)|${sfizz_SOURCE_DIR}/external/filesystem/LICENSE"
        "SIMDe (parte de sfizz)|${sfizz_SOURCE_DIR}/external/simde/COPYING"
        "atomic_queue (parte de sfizz)|${sfizz_SOURCE_DIR}/external/atomic_queue/LICENSE"
        "cephes (parte de sfizz)|${sfizz_SOURCE_DIR}/external/cephes/LICENSE.txt"
        "jsl (parte de sfizz)|${sfizz_SOURCE_DIR}/external/jsl/LICENSE.md"
        "st_audiofile (parte de sfizz)|${sfizz_SOURCE_DIR}/external/st_audiofile/LICENSE.md"
        "dr_libs (parte de sfizz)|${sfizz_SOURCE_DIR}/external/st_audiofile/thirdparty/dr_libs/LICENSE"
        "stb_vorbis (parte de sfizz)|${sfizz_SOURCE_DIR}/external/st_audiofile/thirdparty/stb_vorbis/LICENSE"
        "WavPack (parte de sfizz)|${sfizz_SOURCE_DIR}/external/st_audiofile/thirdparty/wavpack/COPYING"
        "libaiff (parte de sfizz)|${sfizz_SOURCE_DIR}/external/st_audiofile/thirdparty/libaiff/LICENSE"
        "Chakra Petch|${CMAKE_CURRENT_SOURCE_DIR}/resources/fonts/OFL-ChakraPetch.txt"
        "Cinzel Decorative|${CMAKE_CURRENT_SOURCE_DIR}/resources/fonts/OFL-CinzelDecorative.txt"
        "Share Tech Mono|${CMAKE_CURRENT_SOURCE_DIR}/resources/fonts/OFL-ShareTechMono.txt"
        "Bravura (tipografía musical SMuFL)|${CMAKE_CURRENT_SOURCE_DIR}/resources/fonts/OFL-Bravura.txt"
        "Basic Pitch (modelo de transcripción de Spotify)|${CMAKE_CURRENT_SOURCE_DIR}/resources/models/BASIC-PITCH-LICENSE.txt"
        "Beat This (modelo de pulsos y compases del Institute of Computational Perception, JKU Linz)|${CMAKE_CURRENT_SOURCE_DIR}/resources/models/BEAT-THIS-LICENSE.txt"
        "CMUdict (diccionario de pronunciación inglés de la voz cantada)|${CMAKE_CURRENT_SOURCE_DIR}/resources/lyrics/CMUDICT-LICENSE.txt"
        "OpenUtau (la preparación de los datos para la voz cantada sigue su código)|${CMAKE_CURRENT_SOURCE_DIR}/resources/lyrics/OPENUTAU-LICENSE.txt"
        "Monocypher (firmas de las actualizaciones; se usa bajo la licencia BSD de 2 cláusulas)|${monocypher_SOURCE_DIR}/LICENCE.md")
    foreach (entry IN LISTS AMT_LICENSE_FILES)
        string(FIND "${entry}" "|" bar)
        string(SUBSTRING "${entry}" 0 ${bar} licenseName)
        math(EXPR pathStart "${bar} + 1")
        string(SUBSTRING "${entry}" ${pathStart} -1 licensePath)
        if (EXISTS "${licensePath}")
            file(READ "${licensePath}" licenseText)
            file(APPEND "${AMT_NOTICES}" "==============================================================================\n${licenseName}\n==============================================================================\n\n${licenseText}\n\n")
        endif()
    endforeach()
    file(APPEND "${AMT_NOTICES}" "FFmpeg se incluye en la carpeta 'ffmpeg' con su propia licencia (LGPLv3) y su aviso FFMPEG-LEEME.txt.\n"
                                 "El SDK de VST3 que usa JUCE para cargar plugins se distribuye bajo licencia MIT (Steinberg Media Technologies).\n")

    # Icono y datos del ejecutable (Propiedades → Detalles en Windows). El icono sale de packaging/icono
    # (generar-icono.py): el grande para 48 y 256 px y el pequeño, solo el engranaje, para 16 y 32 px.
    set(AMT_ICON_BIG   "${CMAKE_CURRENT_SOURCE_DIR}/packaging/icono/icono-512.png")
    set(AMT_ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/packaging/icono/icono-32.png")
    set(AMT_COPYRIGHT  "Copyright (C) 2025-2026 Carlos (ccorderodev). Licencia AGPLv3.")

    juce_add_gui_app(AudioMasterTool
        PRODUCT_NAME  "AudioMasterTool"
        COMPANY_NAME  "AudioMasterTool"
        COMPANY_COPYRIGHT "${AMT_COPYRIGHT}"
        COMPANY_WEBSITE "https://github.com/${AMT_UPDATE_REPOSITORY}"
        ICON_BIG      "${AMT_ICON_BIG}"
        ICON_SMALL    "${AMT_ICON_SMALL}"
        VERSION       ${PROJECT_VERSION}
        MICROPHONE_PERMISSION_ENABLED TRUE
        MICROPHONE_PERMISSION_TEXT "AudioMasterTool usa la entrada de audio para el afinador y la grabación.")

    target_sources(AudioMasterTool PRIVATE
        src/Main.cpp
        src/MainComponent.cpp
        src/app/ToolCatalog.cpp
        src/app/ToolPicker.cpp
        src/app/ChoiceCard.cpp
        src/app/RecentSongs.cpp
        src/app/SongTemplates.cpp
        src/app/DataFolderChooser.cpp
        src/app/StartComponent.cpp
        src/core/AudioEngine.cpp
        src/core/SystemAudio.cpp
        src/core/ErrorText.cpp
        src/core/InputTap.cpp
        src/core/DeviceHub.cpp
        src/midi/MidiOutputs.cpp
        src/sync/LinkControl.cpp
        src/instruments/BuiltinInstrument.cpp
        src/instruments/SfzInstrument.cpp
        src/instruments/Sf2Instrument.cpp
        src/instruments/PluginInstrument.cpp
        src/instruments/InstrumentHost.cpp
        src/instruments/LayerRack.cpp
        src/library/LibraryManager.cpp
        src/plugins/PluginBridge.cpp
        src/plugins/PluginWorker.cpp
        src/plugins/RemotePlugin.cpp
        src/plugins/Vst3Preset.cpp
        src/exchange/AafReader.cpp
        src/exchange/AafWriter.cpp
        src/exchange/CompoundFile.cpp
        src/exchange/DawProject.cpp
        src/exchange/Song.cpp
        src/library/PortablePath.cpp
        src/library/SampleScan.cpp
        src/library/DownloadManager.cpp
        src/library/OnlineSearch.cpp
        src/fx/EffectChain.cpp
        src/fx/ImpulseFile.cpp
        src/studio/AudioClip.cpp
        src/studio/ClipCache.cpp
        src/studio/ClipStream.cpp
        src/studio/DiskStreamer.cpp
        src/studio/StudioEngine.cpp
        src/studio/StudioMixer.cpp
        src/studio/StudioTracks.cpp
        src/drums/DrumEngine.cpp
        src/ui/AmtLookAndFeel.cpp
        src/ui/Drawing.cpp
        src/ui/Icons.cpp
        src/ui/NavButton.cpp
        src/ui/Widgets.cpp
        src/ui/Help.cpp
        src/ui/EffectHelp.cpp
        src/ui/EqCurveView.cpp
        src/modules/help/HelpComponent.cpp
        src/modules/learn/LearnComponent.cpp
        src/ui/Translations.cpp
        src/i18n/LanguageSetup.cpp
        src/modules/home/HomeComponent.cpp
        src/modules/devices/DevicesComponent.cpp
        src/modules/instruments/InstrumentsComponent.cpp
        src/modules/instruments/KeyMapEditor.cpp
        src/modules/instruments/InstrumentControlsPanel.cpp
        src/modules/metronome/MetronomeComponent.cpp
        src/modules/metronome/BeatStrip.cpp
        src/modules/tuner/TunerAnalyzer.cpp
        src/modules/tuner/TunerComponent.cpp
        src/modules/tuner/TunerMeter.cpp
        src/modules/settings/AudioSettingsComponent.cpp
        src/modules/converter/FfmpegTools.cpp
        src/modules/converter/ConverterComponent.cpp
        src/modules/studio/PedalboardComponent.cpp
        src/modules/studio/VoiceAssistant.cpp
        src/modules/studio/ElasticEditor.cpp
        src/modules/studio/PitchEditor.cpp
        src/modules/studio/PianoRoll.cpp
        src/modules/studio/AutomationEditor.cpp
        src/modules/studio/RoutePanel.cpp
        src/modules/studio/MasterMeters.cpp
        src/modules/studio/Shortcuts.cpp
        src/keys/Shortcuts.cpp
        src/keys/ShortcutTables.cpp
        src/keys/ShortcutsPanel.cpp
        src/modules/studio/StretchPanel.cpp
        src/modules/studio/StripPanel.cpp
        src/modules/studio/MidiEffectsPanel.cpp
        src/studio/AudioWarp.cpp
        src/studio/ClipStretch.cpp
        src/studio/ProjectPackage.cpp
        src/modules/analysis/AnalysisComponent.cpp
        src/modules/mastering/MasteringComponent.cpp
        src/modules/editor/EditorComponent.cpp
        src/modules/editor/EditorProcessing.cpp
        src/modules/editor/EditorProcessPanel.cpp
        src/modules/editor/SpectralPanel.cpp
        src/tags/AudioTags.cpp
        src/modules/tags/TagsComponent.cpp
        src/dj/DjEngine.cpp
    src/dj/DjSampler.cpp
    src/dj/DjKeys.cpp
    src/dj/DjLibrary.cpp
    src/dj/DjWave.cpp
        src/dj/DjMidiMap.cpp
        src/ui/MiniPlayer.cpp
        src/ui/Scaling.cpp
        src/modules/dj/DjComponent.cpp
        src/modules/dj/DjDeck.cpp
        src/modules/dj/DjLibraryView.cpp
        src/modules/dj/DjMidi.cpp
        src/modules/dj/DjMixer.cpp
        src/modules/dj/DjMoves.cpp
        src/modules/dj/DjPanels.cpp
        src/modules/dj/DjShared.cpp
        src/modules/dj/DjWaves.cpp
        src/modules/compose/ComposeComponent.cpp
        src/modules/compose/TheoryViews.cpp
        src/modules/mastering/MasteringAdvancedPanel.cpp
        src/modules/studio/StudioComponent.cpp
        src/modules/studio/StudioWorkspace.cpp
        src/modules/studio/StudioConnections.cpp
        src/modules/studio/StudioArrange.cpp
        src/modules/studio/StudioDrop.cpp
        src/modules/studio/BrowserPanel.cpp
        src/modules/studio/MixerPanel.cpp
        src/modules/content/ContentComponent.cpp
        src/modules/drums/DrumMachineComponent.cpp
        src/modules/about/AboutComponent.cpp
        src/modules/score/ScoreComponent.cpp
        src/score/ScoreRenderer.cpp
        src/score/ScorePlayer.cpp
        src/score/ScoreFiles.cpp
        src/score/PdfWriter.cpp
        src/practice/PracticePlayer.cpp
        src/practice/ABPlayer.cpp
        src/core/SequencePlayer.cpp
        src/practice/TrackLoader.cpp
        src/modules/practice/PracticeComponent.cpp
        src/ml/OrtRuntime.cpp
        src/separation/StemSeparator.cpp
        src/transcription/Transcriber.cpp
        src/singing/Singer.cpp
        src/singing/VocalTake.cpp
        src/singing/VoiceStore.cpp
        src/generation/MusicGenerator.cpp
        src/generation/MusicModelStore.cpp
        src/modules/studio/MusicPanel.cpp
        src/modules/studio/SingPanel.cpp
        src/modules/studio/SynthPanel.cpp
        src/instruments/LevelMatch.cpp
        src/modules/score/TranscribePanel.cpp
        src/modules/score/MultiTranscribePanel.cpp
        src/separation/ModelStore.cpp
        src/media/WebDownloader.cpp
        src/media/AudioFileWriter.cpp
        src/modules/separator/SeparatorComponent.cpp
        src/modules/internet/InternetComponent.cpp
        src/update/Updater.cpp
        src/support/AppLog.cpp
        src/support/ErrorReportDialog.cpp
    )

    # Tipografías (SIL Open Font License 1.1, ver resources/fonts/OFL-*.txt)
    # Traducciones de la interfaz (también las usa AudioMasterToolCLI)
    juce_add_binary_data(amt_i18n_data
        HEADER_NAME AmtI18nData.h
        NAMESPACE   AmtI18n
        SOURCES
            resources/i18n/en.json)

    # Diccionario de pronunciación inglés (CMUdict) para la voz cantada: en el programa y en AudioMasterToolCLI
    juce_add_binary_data(amt_lyrics_data
        HEADER_NAME AmtLyricsData.h
        NAMESPACE   AmtLyrics
        SOURCES
            resources/lyrics/cmudict.txt.gz)

    # Lo que es igual en todos los AAF (packaging/aaf/generar-plantilla.py)
    juce_add_binary_data(amt_exchange_data
        HEADER_NAME AmtExchangeData.h
        NAMESPACE   AmtExchange
        SOURCES
            resources/exchange/aaf-plantilla.bin.gz)

    juce_add_binary_data(amt_resources
        HEADER_NAME AmtBinaryData.h
        NAMESPACE   AmtBinary
        SOURCES
            resources/fonts/ChakraPetch-Regular.ttf
            resources/fonts/ChakraPetch-SemiBold.ttf
            resources/fonts/ChakraPetch-Bold.ttf
            resources/fonts/CinzelDecorative-Bold.ttf
            resources/fonts/ShareTechMono-Regular.ttf
            resources/fonts/Bravura.otf
            # Modelo Basic Pitch (Apache-2.0, ver resources/models/BASIC-PITCH-LICENSE.txt)
            resources/models/basic-pitch-nmp.onnx
            # Ayuda del programa y curso de autoproducción
            resources/help/ayuda.md
            resources/help/help-en.md
            resources/learn/aprender.md
            resources/learn/learn-en.md)

    if (AMT_ORT_INCLUDE)
        target_include_directories(AudioMasterTool SYSTEM PRIVATE "${AMT_ORT_INCLUDE}")
        target_compile_definitions(AudioMasterTool PRIVATE AMT_HAS_ONNXRUNTIME=1)
        # Beat This (23 MB): va en un archivo aparte, no dentro del ejecutable
        add_custom_command(TARGET AudioMasterTool POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:AudioMasterTool>/modelos"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/resources/models/beat-this-int8.onnx"
                    "$<TARGET_FILE_DIR:AudioMasterTool>/modelos/beat-this.onnx"
            VERBATIM)
        foreach (ortFile IN LISTS AMT_ORT_FILES)
            add_custom_command(TARGET AudioMasterTool POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different "${ortFile}" "$<TARGET_FILE_DIR:AudioMasterTool>"
                VERBATIM)
        endforeach()
        if (EXISTS "${AMT_ORT_NOTICES}")
            add_custom_command(TARGET AudioMasterTool POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different "${AMT_ORT_NOTICES}" "$<TARGET_FILE_DIR:AudioMasterTool>/ONNXRUNTIME-TERCEROS.txt"
                VERBATIM)
        endif()
        if (AMT_DML_LICENSE AND EXISTS "${AMT_DML_LICENSE}")
            add_custom_command(TARGET AudioMasterTool POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different "${AMT_DML_LICENSE}" "$<TARGET_FILE_DIR:AudioMasterTool>/DIRECTML-LICENCIA.txt"
                VERBATIM)
        endif()
    endif()
    # onnxruntime.dll usa el runtime de C++ de Visual Studio en DLL: se copia junto al programa
    # para que funcione en equipos sin el «Visual C++ Redistributable» (despliegue local permitido).
    if (MSVC AND AMT_ORT_INCLUDE)
        set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
        set(CMAKE_INSTALL_UCRT_LIBRARIES FALSE)
        include(InstallRequiredSystemLibraries)
        foreach (runtimeDll IN LISTS CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS)
            add_custom_command(TARGET AudioMasterTool POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different "${runtimeDll}" "$<TARGET_FILE_DIR:AudioMasterTool>"
                VERBATIM)
        endforeach()
    endif()

    # SYSTEM: los avisos de las cabeceras de terceros no se mezclan con los del programa
    target_include_directories(AudioMasterTool SYSTEM PRIVATE ${AMT_TAGLIB_INCLUDES} "${tinysoundfont_SOURCE_DIR}"
        "${signalsmith_stretch_SOURCE_DIR}/include" "${signalsmith_linear_SOURCE_DIR}/include")
    if (MSVC)
        set_source_files_properties(src/practice/PracticePlayer.cpp PROPERTIES COMPILE_OPTIONS "/bigobj")
    endif()

    target_compile_definitions(AudioMasterTool PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_USE_MP3AUDIOFORMAT=1
        JUCE_PLUGINHOST_VST3=1
        JUCE_PLUGINHOST_AU=0
        JUCE_PLUGINHOST_LADSPA=0
        JUCE_PLUGINHOST_LV2=0
        $<$<AND:$<BOOL:${AMT_BLUETOOTH_MIDI}>,$<PLATFORM_ID:Windows>>:JUCE_USE_WINRT_MIDI=1>
        $<$<AND:$<BOOL:${AMT_ASIO}>,$<PLATFORM_ID:Windows>>:JUCE_ASIO=1>
        JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:AudioMasterTool,JUCE_PRODUCT_NAME>"
        JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:AudioMasterTool,JUCE_VERSION>"
        AMT_UPDATE_REPOSITORY="${AMT_UPDATE_REPOSITORY}"
        AMT_UPDATE_PACKAGE="${AMT_UPDATE_PACKAGE}"
        AMT_UPDATE_PUBLIC_KEY="${AMT_UPDATE_PUBLIC_KEY}"
        AMT_SUPPORT_EMAIL="${AMT_SUPPORT_EMAIL}")

    target_link_libraries(AudioMasterTool
        PRIVATE
            amt_dsp
            amt_convert
            amt_core_logic
            amt_resources
            amt_i18n_data
            amt_exchange_data
            amt_lyrics_data
            tag
            amt_link
            amt_sfz
            sfizz::sfizz
            juce::juce_audio_utils
            juce::juce_audio_processors
            juce::juce_audio_devices
            juce::juce_cryptography
            juce::juce_gui_extra
        PUBLIC
            juce::juce_recommended_config_flags
            # LTO solo con MSVC: con GCC (Linux) estropea el dibujo del texto de JUCE 8
            $<$<CXX_COMPILER_ID:MSVC>:juce::juce_recommended_lto_flags>
            juce::juce_recommended_warning_flags)

    # -------------------------------------------------------------------------
    # FFmpeg para el conversor. Se usa como programa aparte (ffmpeg.exe /
    # ffprobe.exe), no se enlaza con la aplicación. Compilación LGPLv3 de
    # FFmpeg 9.1 de FFmpeg-Builds. Se fija una compilación de fin de mes
    # porque esas se conservan (las diarias se borran a los pocos días).
    # El hash garantiza que el archivo descargado es exactamente este.
    # -------------------------------------------------------------------------
    add_custom_command(TARGET AudioMasterTool POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${AMT_NOTICES}" "$<TARGET_FILE_DIR:AudioMasterTool>"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE" "${CMAKE_CURRENT_SOURCE_DIR}/CREDITOS.md" "${CMAKE_CURRENT_SOURCE_DIR}/CREDITS.md" "$<TARGET_FILE_DIR:AudioMasterTool>"
        VERBATIM)

    if (WIN32 AND AMT_BUNDLE_FFMPEG)
        set(AMT_FFMPEG_BUILD   "ffmpeg-n9.1-7-gb19b76de55-win64-lgpl-shared-9.1")
        set(AMT_FFMPEG_URL     "https://github.com/FFmpeg-Builds/FFmpeg-Builds/releases/download/autobuild-2026-11-30-12-45/${AMT_FFMPEG_BUILD}.zip")
        set(AMT_FFMPEG_SHA256  "6a8af335105d39a89a4314b03d913e5e2d37a54301ba3c88e9d4a02b04fdced7")

        FetchContent_Declare(ffmpeg_bin
            URL      ${AMT_FFMPEG_URL}
            URL_HASH SHA256=${AMT_FFMPEG_SHA256}
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
        FetchContent_MakeAvailable(ffmpeg_bin)

        set(AMT_FFMPEG_BIN "${ffmpeg_bin_SOURCE_DIR}/bin")
        foreach (required ffmpeg.exe ffprobe.exe)
            if (NOT EXISTS "${AMT_FFMPEG_BIN}/${required}")
                message(FATAL_ERROR "Falta ${required} en la descarga de FFmpeg (${AMT_FFMPEG_BIN}).")
            endif()
        endforeach()
        file(GLOB AMT_FFMPEG_DLLS "${AMT_FFMPEG_BIN}/*.dll")

        # Aviso de licencia que acompaña a los binarios (LGPL: indicar versión y dónde está el código).
        set(AMT_FFMPEG_NOTICE "${CMAKE_CURRENT_BINARY_DIR}/FFMPEG-LEEME.txt")
        file(WRITE "${AMT_FFMPEG_NOTICE}"
"Esta carpeta contiene FFmpeg, que AudioMasterTool usa para el conversor.\n"
"\n"
"Compilación: ${AMT_FFMPEG_BUILD}\n"
"Origen de los binarios: ${AMT_FFMPEG_URL}\n"
"Scripts de compilación: https://github.com/FFmpeg-Builds/FFmpeg-Builds\n"
"Código fuente de FFmpeg (rama release/9.1, commit b19b76de55): https://git.ffmpeg.org/ffmpeg.git\n"
"\n"
"FFmpeg se distribuye bajo la licencia GNU LGPL versión 3 (ver LICENSE.txt).\n"
"FFmpeg es una marca registrada de Fabrice Bellard, creador del proyecto FFmpeg.\n")

        add_custom_command(TARGET AudioMasterTool POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:AudioMasterTool>/ffmpeg"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${AMT_FFMPEG_BIN}/ffmpeg.exe"
                    "${AMT_FFMPEG_BIN}/ffprobe.exe"
                    ${AMT_FFMPEG_DLLS}
                    "${ffmpeg_bin_SOURCE_DIR}/LICENSE.txt"
                    "${AMT_FFMPEG_NOTICE}"
                    "$<TARGET_FILE_DIR:AudioMasterTool>/ffmpeg"
            COMMENT "Copiando FFmpeg junto al ejecutable"
            VERBATIM)
    endif()

    # -------------------------------------------------------------------------
    # AudioMasterToolCLI: las herramientas de audio sin interfaz (JSON) y servidor
    # MCP por stdio para asistentes de IA. Se compila con la aplicación y se copia
    # a su carpeta, así encuentra el mismo FFmpeg.
    # -------------------------------------------------------------------------
    juce_add_console_app(AudioMasterToolCLI
        PRODUCT_NAME "AudioMasterToolCLI"
        COMPANY_NAME "AudioMasterTool"
        COMPANY_COPYRIGHT "${AMT_COPYRIGHT}"
        COMPANY_WEBSITE "https://github.com/${AMT_UPDATE_REPOSITORY}"
        ICON_BIG     "${AMT_ICON_BIG}"
        ICON_SMALL   "${AMT_ICON_SMALL}"
        VERSION      ${PROJECT_VERSION})

    target_sources(AudioMasterToolCLI PRIVATE
        src/cli/CliMain.cpp
        src/i18n/LanguageSetup.cpp
        src/ai/AudioTools.cpp
        src/ai/BackgroundJobs.cpp
        src/ai/ComposeTools.cpp
        src/ai/EditTools.cpp
        src/ai/GenerateTools.cpp
        src/ai/McpServer.cpp
        src/ai/MixTools.cpp
        src/ai/ToolSupport.cpp
        src/studio/AudioWarp.cpp
        src/studio/ClipStretch.cpp
        src/library/PortablePath.cpp
        src/library/SampleScan.cpp
        src/instruments/LevelMatch.cpp
        src/plugins/Vst3Preset.cpp
        src/fx/EffectChain.cpp
        src/fx/ImpulseFile.cpp
        src/instruments/BuiltinInstrument.cpp
        src/instruments/InstrumentHost.cpp
        src/instruments/Sf2Instrument.cpp
        src/instruments/SfzInstrument.cpp
        src/studio/AudioClip.cpp
        src/studio/ClipCache.cpp
        src/studio/ClipStream.cpp
        src/studio/DiskStreamer.cpp
        src/studio/StudioEngine.cpp
        src/studio/StudioMixer.cpp
        src/studio/StudioTracks.cpp
        src/ui/EffectHelp.cpp
        src/core/ErrorText.cpp
        src/media/AudioFileWriter.cpp
        src/ml/OrtRuntime.cpp
        src/singing/Singer.cpp
        src/singing/VocalTake.cpp
        src/singing/VoiceStore.cpp
        src/generation/MusicGenerator.cpp
        src/generation/MusicModelStore.cpp
        src/modules/converter/FfmpegTools.cpp
        src/practice/PracticePlayer.cpp
        src/practice/TrackLoader.cpp
        src/tags/AudioTags.cpp)

    target_include_directories(AudioMasterToolCLI PRIVATE src)
    target_include_directories(AudioMasterToolCLI SYSTEM PRIVATE ${AMT_TAGLIB_INCLUDES} "${tinysoundfont_SOURCE_DIR}"
        "${signalsmith_stretch_SOURCE_DIR}/include" "${signalsmith_linear_SOURCE_DIR}/include")
    # La voz cantada usa ONNX Runtime: se carga al cantar, junto al programa (el CLI se copia a su carpeta).
    # También se deja junto al CLI en su carpeta de compilación, para probarlo desde ahí.
    if (AMT_ORT_INCLUDE)
        target_include_directories(AudioMasterToolCLI SYSTEM PRIVATE "${AMT_ORT_INCLUDE}")
        target_compile_definitions(AudioMasterToolCLI PRIVATE AMT_HAS_ONNXRUNTIME=1)
        foreach (ortFile IN LISTS AMT_ORT_FILES)
            add_custom_command(TARGET AudioMasterToolCLI POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different "${ortFile}" "$<TARGET_FILE_DIR:AudioMasterToolCLI>"
                VERBATIM)
        endforeach()
    endif()
    # (PracticePlayer.cpp ya lleva /bigobj en MSVC: la propiedad es del archivo en este directorio)

    target_compile_definitions(AudioMasterToolCLI PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        # Sin plugins: el CLI compone con los instrumentos incluidos y los SFZ/SoundFont de la biblioteca
        JUCE_PLUGINHOST_VST3=0
        JUCE_PLUGINHOST_AU=0
        JUCE_PLUGINHOST_LADSPA=0
        JUCE_PLUGINHOST_LV2=0
        JUCE_USE_MP3AUDIOFORMAT=1
        JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:AudioMasterToolCLI,JUCE_PRODUCT_NAME>"
        JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:AudioMasterToolCLI,JUCE_VERSION>")

    target_link_libraries(AudioMasterToolCLI
        PRIVATE
            amt_dsp
            amt_convert
            amt_core_logic
            amt_i18n_data
            amt_lyrics_data
            tag
            amt_sfz
            sfizz::sfizz
            juce::juce_audio_formats
            juce::juce_audio_processors
            juce::juce_data_structures
            juce::juce_cryptography
            $<$<PLATFORM_ID:Windows>:shell32>
        PUBLIC
            juce::juce_recommended_config_flags
            # LTO solo con MSVC: con GCC (Linux) estropea el dibujo del texto de JUCE 8
            $<$<CXX_COMPILER_ID:MSVC>:juce::juce_recommended_lto_flags>
            juce::juce_recommended_warning_flags)

    # -------------------------------------------------------------------------
    # amt_dj_tests: pruebas del motor de la mesa de DJ (necesitan JUCE y Signalsmith,
    # por eso van aparte de amt_tests)
    # -------------------------------------------------------------------------
    if (AMT_BUILD_TESTS)
        juce_add_console_app(amt_dj_tests PRODUCT_NAME "amt_dj_tests")
        target_sources(amt_dj_tests PRIVATE
            tests/TestMain.cpp
            tests/TestDjEngine.cpp
            tests/TestDjLibrary.cpp
            src/dj/DjEngine.cpp
    src/dj/DjSampler.cpp
    src/dj/DjKeys.cpp
    src/dj/DjLibrary.cpp
    src/dj/DjWave.cpp
            src/practice/PracticePlayer.cpp)
        target_include_directories(amt_dj_tests PRIVATE src)
        target_include_directories(amt_dj_tests SYSTEM PRIVATE
            "${signalsmith_stretch_SOURCE_DIR}/include" "${signalsmith_linear_SOURCE_DIR}/include")
        target_compile_definitions(amt_dj_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
        target_link_libraries(amt_dj_tests
            PRIVATE
                amt_dsp
                amt_core_logic
                juce::juce_audio_formats
            PUBLIC
                juce::juce_recommended_config_flags
                juce::juce_recommended_warning_flags)
        add_test(NAME amt_dj_tests COMMAND amt_dj_tests)

        # Imita al motor de música con IA (audio.cpp) para probar todo lo demás sin modelo ni tarjeta gráfica
        juce_add_console_app(amt_fake_music_engine PRODUCT_NAME "audiocpp_cli")
        target_sources(amt_fake_music_engine PRIVATE tests/cli/FakeMusicEngine.cpp)
        target_compile_definitions(amt_fake_music_engine PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
        target_link_libraries(amt_fake_music_engine
            PRIVATE juce::juce_audio_formats
            PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

        # amt_studio_tests: motor del estudio, cadena de pedales e instrumentos (necesitan JUCE)
        juce_add_console_app(amt_studio_tests PRODUCT_NAME "amt_studio_tests")
        target_sources(amt_studio_tests PRIVATE
            tests/TestMain.cpp
            tests/TestStudioEngine.cpp
            tests/TestDiskStreaming.cpp
            tests/TestStudioMixer.cpp
            tests/TestStudioTracks.cpp
            tests/TestConnections.cpp
            tests/TestLink.cpp
            src/sync/LinkControl.cpp
            src/midi/MidiOutputs.cpp
            src/instruments/PluginInstrument.cpp
            tests/TestAudioWarp.cpp
            tests/TestInstrumentHost.cpp
            tests/TestLayerRack.cpp
            tests/TestSfzFile.cpp
            tests/TestDrumEngine.cpp
            tests/TestSfzControls.cpp
            src/drums/DrumEngine.cpp
            tests/TestModelStore.cpp
            tests/TestVocalTake.cpp
            tests/TestMusicGeneration.cpp
            tests/TestDataFolder.cpp
            tests/TestSystemAudio.cpp
            tests/TestSequencePlayer.cpp
            tests/TestPortablePath.cpp
            tests/TestProjectPackage.cpp
            tests/TestExchange.cpp
            src/exchange/AafReader.cpp
            src/exchange/AafWriter.cpp
            src/exchange/CompoundFile.cpp
            src/exchange/DawProject.cpp
            src/exchange/Song.cpp
            src/plugins/Vst3Preset.cpp
            tests/TestStudioTemplates.cpp
            tests/TestTempoAudio.cpp
            tests/TestShortcuts.cpp
            tests/TestStart.cpp
            src/dj/DjMidiMap.cpp
            src/keys/Shortcuts.cpp
            src/keys/ShortcutTables.cpp
            src/app/ToolCatalog.cpp
            src/app/RecentSongs.cpp
            src/app/SongTemplates.cpp
            src/core/ErrorText.cpp
            src/core/SequencePlayer.cpp
            src/core/SystemAudio.cpp
            src/practice/PracticePlayer.cpp
            src/studio/AudioWarp.cpp
            src/studio/ClipStretch.cpp
            src/studio/ProjectPackage.cpp
            src/ml/OrtRuntime.cpp
            src/singing/Singer.cpp
            src/singing/VocalTake.cpp
            src/singing/VoiceStore.cpp
            src/generation/MusicGenerator.cpp
            src/generation/MusicModelStore.cpp
            src/separation/ModelStore.cpp
            src/library/PortablePath.cpp
            src/studio/StudioEngine.cpp
            src/studio/StudioMixer.cpp
            src/studio/StudioTracks.cpp
            src/studio/AudioClip.cpp
            src/studio/ClipCache.cpp
            src/studio/ClipStream.cpp
            src/studio/DiskStreamer.cpp
            src/fx/EffectChain.cpp
            src/fx/ImpulseFile.cpp
            src/instruments/InstrumentHost.cpp
            src/instruments/LayerRack.cpp
            src/instruments/SfzInstrument.cpp
            src/instruments/BuiltinInstrument.cpp)
        target_include_directories(amt_studio_tests PRIVATE src)
        target_include_directories(amt_studio_tests SYSTEM PRIVATE
            "${signalsmith_stretch_SOURCE_DIR}/include" "${signalsmith_linear_SOURCE_DIR}/include")
        target_compile_definitions(amt_studio_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
            AMT_FAKE_MUSIC_ENGINE="$<TARGET_FILE:amt_fake_music_engine>")
        add_dependencies(amt_studio_tests amt_fake_music_engine)
        target_link_libraries(amt_studio_tests
            PRIVATE
                amt_dsp
                amt_core_logic
                amt_i18n
                amt_exchange_data
                amt_lyrics_data
                amt_link
                amt_sfz
                sfizz::sfizz
                juce::juce_audio_devices
                juce::juce_audio_formats
                juce::juce_audio_processors
                juce::juce_cryptography
            PUBLIC
                juce::juce_recommended_config_flags
                juce::juce_recommended_warning_flags)
        add_test(NAME amt_studio_tests COMMAND amt_studio_tests)

        # amt_i18n_tests: idiomas y tabla de traducciones incluida en el programa (necesita JUCE)
        juce_add_console_app(amt_i18n_tests PRODUCT_NAME "amt_i18n_tests")
        target_sources(amt_i18n_tests PRIVATE
            tests/TestMain.cpp
            tests/TestI18n.cpp
            src/i18n/LanguageSetup.cpp)
        target_include_directories(amt_i18n_tests PRIVATE src)
        target_compile_definitions(amt_i18n_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
            AMT_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
        target_link_libraries(amt_i18n_tests
            PRIVATE
                amt_i18n
                amt_i18n_data
                juce::juce_data_structures
            PUBLIC
                juce::juce_recommended_config_flags
                juce::juce_recommended_warning_flags)
        add_test(NAME amt_i18n_tests COMMAND amt_i18n_tests)

        # amt_plugin_tests: plugins en un proceso aparte, con un VST3 de verdad que falla cuando se le pide
        juce_add_plugin(amt_test_plugin
            PRODUCT_NAME "AMT Test"
            COMPANY_NAME "AudioMasterTool"
            BUNDLE_ID "org.audiomastertool.testplugin"
            PLUGIN_MANUFACTURER_CODE Amtt
            PLUGIN_CODE Test
            FORMATS VST3
            NEEDS_MIDI_INPUT TRUE
            VST3_AUTO_MANIFEST FALSE
            COPY_PLUGIN_AFTER_BUILD FALSE)
        target_sources(amt_test_plugin PRIVATE tests/plugin/TestPlugin.cpp)
        target_compile_definitions(amt_test_plugin PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
        target_link_libraries(amt_test_plugin
            PRIVATE juce::juce_audio_utils
            PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

        juce_add_console_app(amt_plugin_tests PRODUCT_NAME "amt_plugin_tests")
        target_sources(amt_plugin_tests PRIVATE
            tests/TestRemotePlugin.cpp
            src/studio/TempoMap.cpp
            src/i18n/LanguageSetup.cpp
            src/plugins/PluginBridge.cpp
            src/plugins/PluginWorker.cpp
            src/plugins/RemotePlugin.cpp
            src/plugins/Vst3Preset.cpp)
        target_include_directories(amt_plugin_tests PRIVATE src tests)
        target_compile_definitions(amt_plugin_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_PLUGINHOST_VST3=1
            JUCE_MODAL_LOOPS_PERMITTED=1
            AMT_TEST_PLUGIN="$<GENEX_EVAL:$<TARGET_PROPERTY:amt_test_plugin_VST3,JUCE_PLUGIN_ARTEFACT_FILE>>")
        add_dependencies(amt_plugin_tests amt_test_plugin_VST3)
        target_link_libraries(amt_plugin_tests
            PRIVATE
                amt_i18n
                amt_i18n_data
                juce::juce_audio_processors
                juce::juce_data_structures
            PUBLIC
                juce::juce_recommended_config_flags
                juce::juce_recommended_warning_flags)
        add_test(NAME amt_plugin_tests COMMAND amt_plugin_tests)
    endif()

    add_dependencies(AudioMasterTool AudioMasterToolCLI)
    add_custom_command(TARGET AudioMasterTool POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:AudioMasterToolCLI>" "$<TARGET_FILE_DIR:AudioMasterTool>"
        COMMENT "Copiando AudioMasterToolCLI junto a la aplicación"
        VERBATIM)
endif()
