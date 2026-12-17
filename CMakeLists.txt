cmake_minimum_required(VERSION 3.22)

project(AudioMasterTool VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Runtime de MSVC enlazado de forma estática: el .exe funciona sin instalar
# el "Visual C++ Redistributable" en el PC de destino.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(AMT_BUILD_APP   "Compilar la aplicación (requiere JUCE)" ON)
option(AMT_BUILD_TESTS "Compilar los tests unitarios"           ON)

# MSVC: los fuentes están en UTF-8 (textos con tildes). Afecta a todos los targets.
add_compile_options("$<$<CXX_COMPILER_ID:MSVC>:/utf-8>")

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
)
target_include_directories(amt_dsp PUBLIC src)
set_target_properties(amt_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
if (MSVC)
    target_compile_options(amt_dsp PRIVATE /W4 /permissive-)
else()
    target_compile_options(amt_dsp PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
endif()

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
    )
    target_link_libraries(amt_tests PRIVATE amt_dsp)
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

    juce_add_gui_app(AudioMasterTool
        PRODUCT_NAME  "AudioMasterTool"
        COMPANY_NAME  "AudioMasterTool"
        VERSION       ${PROJECT_VERSION}
        MICROPHONE_PERMISSION_ENABLED TRUE
        MICROPHONE_PERMISSION_TEXT "AudioMasterTool usa la entrada de audio para el afinador y la grabación.")

    target_sources(AudioMasterTool PRIVATE
        src/Main.cpp
        src/MainComponent.cpp
        src/core/AudioEngine.cpp
        src/core/InputTap.cpp
        src/ui/AmtLookAndFeel.cpp
        src/modules/metronome/MetronomeComponent.cpp
        src/modules/metronome/BeatStrip.cpp
        src/modules/tuner/TunerAnalyzer.cpp
        src/modules/tuner/TunerComponent.cpp
        src/modules/tuner/TunerMeter.cpp
        src/modules/settings/AudioSettingsComponent.cpp
    )

    target_compile_definitions(AudioMasterTool PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:AudioMasterTool,JUCE_PRODUCT_NAME>"
        JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:AudioMasterTool,JUCE_VERSION>")

    target_link_libraries(AudioMasterTool
        PRIVATE
            amt_dsp
            juce::juce_audio_utils
            juce::juce_audio_devices
            juce::juce_gui_extra
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endif()
