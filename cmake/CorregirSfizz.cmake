# Correcciones a sfizz 1.2.3, su última versión: el repositorio está archivado (solo lectura) desde
# junio de 2026, así que se aplican al código descargado. Cada una comprueba que el texto que cambia
# sigue ahí; volver a configurar no las aplica dos veces.
#
# Resumen:
# 1. Límite de controladores (512 aceptado con 512 huecos: cerraba el programa) y una copia nula.
# 2. Controladores propios de cada nota (131 a 137, 140 y 141) en las envolventes: se leían del estado
#    general al principio del bloque, así que una nota en mitad del bloque usaba los valores de la nota
#    anterior (y la primera, 0). Cada voz guarda los suyos al empezar.
# 3. Zonas que suenan al soltar (trigger=release): 131 valía 0 y 132 daba la fuerza de pulsar.
#    Y 136 (al azar de -1 a 1) perdía su mitad negativa al pasar por la curva.
# 4. Variables varNN de ARIA (varNN_onccX, _curveccX, _mod y destinos), que no existían.
# 5. Calcular sin tiempo real: esperar a todas las muestras pedidas, también las que aún no había
#    recogido el hilo que las reparte; y generador de números al azar por hilo, para poder calcular
#    varios instrumentos a la vez.
# 6. Inflexión de una sola nota (noteTuning): la rueda mueve todas las del canal y su recorrido lo fija
#    cada instrumento, así que no sirve para escribir un estirado de tantos semitonos.

function(amt_fix_sfizz fileName before after)
    set(path "${sfizz_SOURCE_DIR}/src/sfizz/${fileName}")
    file(READ "${path}" text)
    string(REPLACE "\r\n" "\n" text "${text}")
    string(FIND "${text}" "${after}" fixed)
    string(FIND "${text}" "${before}" pending)
    if (pending EQUAL -1)
        if (fixed EQUAL -1)
            message(FATAL_ERROR "sfizz ha cambiado: revisa la corrección de ${fileName}")
        endif()
        return()        # ya estaba aplicada
    endif()
    # Si lo corregido contiene lo original (se añade texto), encontrar lo original no dice que falte. Si no lo
    # contiene, sí: el texto corregido puede estar ya en otra parte del archivo y quedar sitios por cambiar.
    string(FIND "${after}" "${before}" contained)
    if (NOT contained EQUAL -1 AND NOT fixed EQUAL -1)
        return()
    endif()
    string(REPLACE "${before}" "${after}" text "${text}")
    file(WRITE "${path}" "${text}")
endfunction()

# --- 1. Límites ---------------------------------------------------------------------------------
amt_fix_sfizz(Defaults.cpp "ccNumber { 0, {0, config::numCCs}, 0 }" "ccNumber { 0, {0, config::numCCs - 1}, 0 }")
amt_fix_sfizz(Region.cpp "opcode.parameters.back() > config::numCCs" "opcode.parameters.back() >= config::numCCs")
# Copiar cero bytes desde un puntero nulo es inofensivo, pero no está permitido (UBSan lo señala).
amt_fix_sfizz(Buffer.h "\n        std::memcpy(normalData, oldNormalData," "\n        if (oldNormalData != nullptr) std::memcpy(normalData, oldNormalData,")

# --- 2. Controladores de cada nota en las envolventes ---------------------------------------------
amt_fix_sfizz(MidiState.h [=[
public:
    MidiState();
]=] [=[
public:
    // Valores de los controladores 128 a 141 de una nota (AudioMasterTool)
    using VoiceValues = std::array<float, 14>;
    VoiceValues captureVoiceValues() const noexcept
    {
        VoiceValues values {};
        for (int i = 0; i < static_cast<int>(values.size()); ++i)
            values[i] = getCCValue(128 + i);
        return values;
    }
    // Mientras esté puesto, getCCValueAt() da los de esa nota para los controladores que son de cada nota
    void useVoiceValues(const VoiceValues* values) const noexcept { voiceValues_ = values; }

    MidiState();
]=])
amt_fix_sfizz(MidiState.h [=[
private:
]=] [=[
private:
    mutable const VoiceValues* voiceValues_ { nullptr };

]=])
amt_fix_sfizz(MidiState.cpp [=[
    const auto ccEvent = absl::c_lower_bound(
        ccEvents[ccNumber], delay, MidiEventDelayComparator {});
    if (ccEvent != ccEvents[ccNumber].end())
        return ccEvent->value;
    else
        return ccEvents[ccNumber].back().value;
]=] [=[
    if (voiceValues_ != nullptr && ccModulationIsPerVoice(ccNumber))
        return (*voiceValues_)[ccNumber - 128];
    // El último cambio hasta ese momento (antes daba el siguiente)
    const auto next = absl::c_upper_bound(
        ccEvents[ccNumber], delay, MidiEventDelayComparator {});
    return next == ccEvents[ccNumber].begin() ? next->value : std::prev(next)->value;
]=])
amt_fix_sfizz(Voice.h "struct ExtendedCCValues {\n" "struct ExtendedCCValues {\n    std::array<float, 14> all {};   // controladores 128 a 141 de esta nota (AudioMasterTool)\n")
amt_fix_sfizz(Voice.h "#pragma once\n" "#pragma once\n#include <array>\n")
amt_fix_sfizz(Voice.cpp [=[
    extendedCCValues_.keydelta = midiState.getCCValue(AriaExtendedCCs::keydelta);
]=] [=[
    extendedCCValues_.keydelta = midiState.getCCValue(AriaExtendedCCs::keydelta);
    extendedCCValues_.all = midiState.captureVoiceValues();
    if (triggerEvent_.type != TriggerEventType::CC) {
        extendedCCValues_.all[ExtendedCCs::noteOnVelocity - 128] = triggerEvent_.value;
        extendedCCValues_.all[ExtendedCCs::keyboardNoteNumber - 128] = normalize7Bits(triggerEvent_.number);
    }
]=])
amt_fix_sfizz(ADSREnvelope.h [=[
    void stopDynamicUpdates() { dynamic_ = false; }
]=] [=[
    void stopDynamicUpdates() { dynamic_ = false; }

    // Controladores de la nota que toca esta envolvente (AudioMasterTool)
    void setVoiceValues(const std::array<float, 14>& values) noexcept { voiceValues_ = values; }
]=])
amt_fix_sfizz(ADSREnvelope.h "    CurveSet& curveSet_;\n" "    CurveSet& curveSet_;\n    std::array<float, 14> voiceValues_ {};\n")
amt_fix_sfizz(ADSREnvelope.h "#pragma once\n" "#pragma once\n#include <array>\n")
amt_fix_sfizz(ADSREnvelope.cpp [=[
void ADSREnvelope::updateValues(int delay) noexcept
{
]=] [=[
void ADSREnvelope::updateValues(int delay) noexcept
{
    midiState_.useVoiceValues(&voiceValues_);
]=])
amt_fix_sfizz(ADSREnvelope.cpp [=[
    sustainThreshold = this->sustain + config::virtuallyZero;
}
]=] [=[
    sustainThreshold = this->sustain + config::virtuallyZero;
    midiState_.useVoiceValues(nullptr);
}
]=])
amt_fix_sfizz(modulations/sources/ADSREnvelope.cpp "    eg->reset(*desc, " "    eg->setVoiceValues(voice->getExtendedCCValues().all);\n    eg->reset(*desc, ")
amt_fix_sfizz(FlexEnvelope.h "    void start(unsigned triggerDelay);\n" "    void start(unsigned triggerDelay);\n\n    // Controladores de la nota que toca esta envolvente (AudioMasterTool)\n    void setVoiceValues(const std::array<float, 14>& values) noexcept;\n")
amt_fix_sfizz(FlexEnvelope.h "#pragma once\n" "#pragma once\n#include <array>\n")
amt_fix_sfizz(FlexEnvelope.cpp "    size_t delayFramesLeft_ { 0 };\n" "    size_t delayFramesLeft_ { 0 };\n    std::array<float, 14> voiceValues_ {};\n")
amt_fix_sfizz(FlexEnvelope.cpp [=[
void FlexEnvelope::start(unsigned triggerDelay)
]=] [=[
void FlexEnvelope::setVoiceValues(const std::array<float, 14>& values) noexcept
{
    impl_->voiceValues_ = values;
}

void FlexEnvelope::start(unsigned triggerDelay)
]=])
amt_fix_sfizz(FlexEnvelope.cpp [=[
    stageTargetLevel_ = point.getLevel(midiState, delay);
    stageTime_ = point.getTime(midiState, delay);
]=] [=[
    midiState.useVoiceValues(&voiceValues_);
    stageTargetLevel_ = point.getLevel(midiState, delay);
    stageTime_ = point.getTime(midiState, delay);
    midiState.useVoiceValues(nullptr);
]=])
amt_fix_sfizz(modulations/sources/FlexEnvelope.cpp "    eg->configure(&region->flexEGs[egIndex]);\n" "    eg->setVoiceValues(voice->getExtendedCCValues().all);\n    eg->configure(&region->flexEGs[egIndex]);\n")

# --- 3. Zonas que suenan al soltar ----------------------------------------------------------------
# (el valor de un disparo al soltar es la fuerza con que se pulsó esa nota)
amt_fix_sfizz(modulations/sources/Controller.cpp [=[
    case ExtendedCCs::noteOnVelocity: {
            const auto voice = impl_->voiceManager_->getVoiceById(voiceId);
            const float fillValue =
                voice && voice->getTriggerEvent().type == TriggerEventType::NoteOn ?
]=] [=[
    case ExtendedCCs::noteOnVelocity: {
            const auto voice = impl_->voiceManager_->getVoiceById(voiceId);
            const float fillValue =
                voice && voice->getTriggerEvent().type != TriggerEventType::CC ?
]=])
amt_fix_sfizz(modulations/sources/Controller.cpp [=[
                voice && voice->getTriggerEvent().type == TriggerEventType::NoteOff ?
                voice->getTriggerEvent().value : 0.0f;
]=] [=[
                voice && voice->getTriggerEvent().type == TriggerEventType::NoteOff ?
                voice->getExtendedCCValues().all[ExtendedCCs::noteOffVelocity - 128] : 0.0f;
]=])

amt_fix_sfizz(modulations/sources/Controller.cpp [=[
            const float fillValue = voice ? voice->getExtendedCCValues().bipolar : 0.0f;
            sfz::fill(buffer, quantize(transformValue(fillValue)));
]=] [=[
            const float fillValue = voice ? voice->getExtendedCCValues().bipolar : 0.0f;
            sfz::fill(buffer, quantize(fillValue < 0.0f ? -transformValue(-fillValue) : transformValue(fillValue)));
]=])

# --- 4. Variables varNN -----------------------------------------------------------------------------
foreach (amt_variable_file Variable.h Variable.cpp)
    configure_file("${CMAKE_CURRENT_LIST_DIR}/sfizz/${amt_variable_file}"
                   "${sfizz_SOURCE_DIR}/src/sfizz/modulations/sources/${amt_variable_file}" COPYONLY)
endforeach()
target_sources(sfizz_internal PRIVATE "${sfizz_SOURCE_DIR}/src/sfizz/modulations/sources/Variable.cpp")
amt_fix_sfizz(modulations/ModId.h "    PerVoiceController,\n" "    PerVoiceController,\n    Variable,\n")
amt_fix_sfizz(modulations/ModId.cpp "    case ModId::PerVoiceController:\n        return kModIsPerVoice;\n" "    case ModId::PerVoiceController:\n        return kModIsPerVoice;\n    case ModId::Variable:\n        return kModIsPerVoice;\n")
amt_fix_sfizz(modulations/ModKey.cpp "    case ModId::MasterAmplitude:\n" "    case ModId::Variable:\n        return absl::StrCat(\"Variable \", params_.N, \" {\", region_.number(), \"}\");\n    case ModId::MasterAmplitude:\n")
amt_fix_sfizz(Region.h [=[
    // Modulation matrix connections
    struct Connection {
]=] [=[
    // Variables varNN de ARIA (AudioMasterTool)
    struct Variable {
        struct Modifier {
            uint16_t cc { 0 };
            uint8_t curve { 0 };
            float depth { 0.0f };
        };
        bool multiply { false };
        std::vector<Modifier> modifiers;
    };
    std::vector<Variable> variables;
    bool parseVariableOpcode(const Opcode& opcode);

    // Modulation matrix connections
    struct Connection {
]=])
amt_fix_sfizz(Region.cpp [=[
        // Modulation: LFO
        if (absl::StartsWith(letterOnlyName, "lfo&_")) {
]=] [=[
        // Variables de ARIA
        if (absl::StartsWith(letterOnlyName, "var&_")) {
            if (parseVariableOpcode(opcode))
                return true;
        }
        // Modulation: LFO
        if (absl::StartsWith(letterOnlyName, "lfo&_")) {
]=])
amt_fix_sfizz(SynthPrivate.h "#include \"modulations/sources/PolyAftertouch.h\"\n" "#include \"modulations/sources/PolyAftertouch.h\"\n#include \"modulations/sources/Variable.h\"\n")
amt_fix_sfizz(SynthPrivate.h "    std::unique_ptr<PolyAftertouchSource> genPolyAftertouch_;\n" "    std::unique_ptr<PolyAftertouchSource> genPolyAftertouch_;\n    std::unique_ptr<VariableSource> genVariable_;\n")
amt_fix_sfizz(Synth.cpp "    genPolyAftertouch_.reset(new PolyAftertouchSource(voiceManager_, midiState));\n" "    genPolyAftertouch_.reset(new PolyAftertouchSource(voiceManager_, midiState));\n    genVariable_.reset(new VariableSource(resources_, voiceManager_, *genController_));\n")
amt_fix_sfizz(Synth.cpp "                gen = genPolyAftertouch_.get();\n                break;\n" "                gen = genPolyAftertouch_.get();\n                break;\n            case ModId::Variable:\n                gen = genVariable_.get();\n                break;\n")

# --- 5. Calcular sin tiempo real ----------------------------------------------------------------------
amt_fix_sfizz(FilePool.cpp [=[
    std::lock_guard<std::mutex> guard { loadingJobsMutex };

    for (auto& job : loadingJobs)
        job.wait();
]=] [=[
    std::lock_guard<std::mutex> guard { loadingJobsMutex };

    // Lo que el hilo que reparte aún no ha recogido
    QueuedFileData queuedData;
    while (filesToLoad->try_pop(queuedData)) {
        if (!queuedData.id.expired())
            loadingJobs.push_back(
                threadPool->enqueue([this](const QueuedFileData& data) { loadingJob(data); }, std::move(queuedData)));
    }

    for (auto& job : loadingJobs)
        job.wait();
]=])
amt_fix_sfizz(MathHelpers.h "static fast_rand randomGenerator;" "static thread_local fast_rand randomGenerator;")

# --- 6. Inflexión de una sola nota -------------------------------------------------------------------------
amt_fix_sfizz(MidiState.h "    void polyAftertouchEvent(int delay, int noteNumber, float aftertouch) noexcept;\n" "    void polyAftertouchEvent(int delay, int noteNumber, float aftertouch) noexcept;\n\n    // Centésimas de semitono que se aparta una nota (AudioMasterTool)\n    void noteTuningEvent(int delay, int noteNumber, float cents) noexcept;\n    const EventVector& getNoteTuningEvents(int noteNumber) const noexcept;\n")
amt_fix_sfizz(MidiState.h "    std::array<EventVector, 128> polyAftertouchEvents;\n" "    std::array<EventVector, 128> polyAftertouchEvents;\n    std::array<EventVector, 128> noteTuningEvents;\n")
amt_fix_sfizz(MidiState.cpp "    for (auto& events: polyAftertouchEvents)\n        flushEventVector(events);\n" "    for (auto& events: polyAftertouchEvents)\n        flushEventVector(events);\n    for (auto& events: noteTuningEvents)\n        flushEventVector(events);\n")
amt_fix_sfizz(MidiState.cpp "    for (auto& events: polyAftertouchEvents)\n        updateEventBufferSize(events);\n" "    for (auto& events: polyAftertouchEvents)\n        updateEventBufferSize(events);\n    for (auto& events: noteTuningEvents)\n        updateEventBufferSize(events);\n")
amt_fix_sfizz(MidiState.cpp "   for (auto& events : polyAftertouchEvents)\n        clearEvents(events);\n" "   for (auto& events : polyAftertouchEvents)\n        clearEvents(events);\n    for (auto& events : noteTuningEvents)\n        clearEvents(events);\n")
amt_fix_sfizz(MidiState.cpp "void sfz::MidiState::polyAftertouchEvent(int delay, int noteNumber, float aftertouch) noexcept\n" "void sfz::MidiState::noteTuningEvent(int delay, int noteNumber, float cents) noexcept\n{\n    if (noteNumber >= 0 && noteNumber < 128)\n        insertEventInVector(noteTuningEvents[noteNumber], delay, cents);\n}\n\nconst sfz::EventVector& sfz::MidiState::getNoteTuningEvents(int noteNumber) const noexcept\n{\n    return noteNumber >= 0 && noteNumber < 128 ? noteTuningEvents[noteNumber] : nullEvent;\n}\n\nvoid sfz::MidiState::polyAftertouchEvent(int delay, int noteNumber, float aftertouch) noexcept\n")
amt_fix_sfizz(Voice.cpp [=[
    bendSmoother_.process(pitchSpan, pitchSpan);

]=] [=[
    bendSmoother_.process(pitchSpan, pitchSpan);

    // Inflexión de esta nota (AudioMasterTool)
    if (triggerEvent_.type != TriggerEventType::CC) {
        const EventVector& tuning = midiState.getNoteTuningEvents(triggerEvent_.number);
        if (tuning.size() > 1 || tuning.front().value != 0.0f) {
            auto buffer = resources_.getBufferPool().getBuffer(numFrames);
            if (buffer) {
                linearEnvelope(tuning, *buffer, [](float cents) { return cents; });
                add<float>(*buffer, pitchSpan);
            }
        }
    }

]=])
amt_fix_sfizz(Synth.h "    void hdPitchWheel(int delay, float pitch) noexcept;\n" "    void hdPitchWheel(int delay, float pitch) noexcept;\n    /** Centésimas de semitono que se aparta de su tono una nota (AudioMasterTool). */\n    void noteTuning(int delay, int noteNumber, float cents) noexcept;\n")
amt_fix_sfizz(Synth.cpp "void Synth::hdPitchWheel(int delay, float normalizedPitch) noexcept\n" "void Synth::noteTuning(int delay, int noteNumber, float cents) noexcept\n{\n    impl_->resources_.getMidiState().noteTuningEvent(delay, noteNumber, cents);\n}\n\nvoid Synth::hdPitchWheel(int delay, float normalizedPitch) noexcept\n")
amt_fix_sfizz(../sfizz.hpp "    void pitchWheel(int delay, int pitch) noexcept;\n" "    void pitchWheel(int delay, int pitch) noexcept;\n\n    /** Centésimas de semitono que se aparta de su tono una nota (AudioMasterTool). */\n    void noteTuning(int delay, int noteNumber, float cents) noexcept;\n")
amt_fix_sfizz(sfizz.cpp "void sfz::Sfizz::pitchWheel(int delay, int pitch) noexcept\n" "void sfz::Sfizz::noteTuning(int delay, int noteNumber, float cents) noexcept\n{\n    synth->synth.noteTuning(delay, noteNumber, cents);\n}\n\nvoid sfz::Sfizz::pitchWheel(int delay, int pitch) noexcept\n")
