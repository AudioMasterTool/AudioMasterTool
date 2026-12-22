// SPDX-License-Identifier: BSD-2-Clause
//
// Añadido de AudioMasterTool a sfizz 1.2.3 (se compila dentro de sfizz, ver cmake/CorregirSfizz.cmake).

#include "Variable.h"
#include "../ModKey.h"
#include "../../BufferPool.h"
#include "../../Config.h"
#include "../../Defaults.h"
#include "../../Opcode.h"
#include "../../Region.h"
#include "../../Resources.h"
#include "../../Voice.h"
#include <algorithm>

namespace sfz {

void VariableSource::generate(const ModKey& sourceKey, NumericId<Voice> voiceId, absl::Span<float> buffer)
{
    std::fill(buffer.begin(), buffer.end(), 0.0f);

    const Voice* voice = voiceManager_.getVoiceById(voiceId);
    const Region* region = voice ? voice->getRegion() : nullptr;
    const unsigned index = sourceKey.parameters().N;
    if (!region || index >= region->variables.size())
        return;

    auto temp = res_.getBufferPool().getBuffer(buffer.size());
    if (!temp)
        return;

    const Region::Variable& variable = region->variables[index];
    bool first = true;
    for (const Region::Variable::Modifier& mod : variable.modifiers) {
        ModKey::Parameters p;
        p.cc = mod.cc;
        p.curve = mod.curve;
        p.smooth = 0;
        p.step = 0.0f;
        controllers_.generate(ModKey(ModId::PerVoiceController, region->getId(), p), voiceId, *temp);
        const float* values = temp->data();
        if (first || !variable.multiply) {
            for (size_t i = 0; i < buffer.size(); ++i)
                buffer[i] += values[i] * mod.depth;
        }
        else {
            for (size_t i = 0; i < buffer.size(); ++i)
                buffer[i] *= values[i] * mod.depth;
        }
        first = false;
    }
}

bool Region::parseVariableOpcode(const Opcode& opcode)
{
    if (opcode.parameters.empty() || opcode.parameters.front() > 255)
        return false;

    const unsigned number = opcode.parameters.front();
    if (variables.size() <= number)
        variables.resize(number + 1);
    Variable& variable = variables[number];

    auto modifier = [&]() -> Variable::Modifier* {
        const unsigned cc = opcode.parameters.back();
        if (cc >= config::numCCs)
            return nullptr;
        for (Variable::Modifier& m : variable.modifiers)
            if (m.cc == cc)
                return &m;
        variable.modifiers.push_back({});
        variable.modifiers.back().cc = static_cast<uint16_t>(cc);
        return &variable.modifiers.back();
    };
    auto target = [&](const ModKey& key, const OpcodeSpec<float>& spec) {
        const ModKey source = ModKey::createNXYZ(ModId::Variable, id, static_cast<uint8_t>(number));
        getOrCreateConnection(source, key).sourceDepth = opcode.read(spec);
        return true;
    };
    // Filtro o banda de ecualizador al que se refiere (si no lleva número, el primero)
    const unsigned item = opcode.parameters.size() > 1 ? opcode.parameters[1] : 1;
    auto ensure = [item](auto& list, unsigned defaultSize) {
        if (item == 0 || item > 32)
            return false;
        if (list.size() < item) {
            list.reserve(std::max<size_t>(defaultSize, item));
            list.resize(item);
        }
        return true;
    };
    const auto n = static_cast<uint8_t>(item - 1);

    switch (opcode.lettersOnlyHash) {
    case hash("var&_mod"):
        variable.multiply = opcode.value == "mult";
        return true;
    case hash("var&_oncc&"):
        if (Variable::Modifier* m = modifier()) {
            static const OpcodeSpec<float> depth { 0.0f, {}, kPermissiveBounds };
            m->depth = opcode.read(depth);
            return true;
        }
        return false;
    case hash("var&_curvecc&"):
        if (Variable::Modifier* m = modifier()) {
            m->curve = opcode.read(Default::curveCC);
            return true;
        }
        return false;

    case hash("var&_amplitude"): return target(ModKey::createNXYZ(ModId::Amplitude, id), Default::amplitudeMod);
    case hash("var&_volume"):    return target(ModKey::createNXYZ(ModId::Volume, id), Default::volumeMod);
    case hash("var&_pan"):       return target(ModKey::createNXYZ(ModId::Pan, id), Default::panMod);
    case hash("var&_width"):     return target(ModKey::createNXYZ(ModId::Width, id), Default::widthMod);
    case hash("var&_position"):  return target(ModKey::createNXYZ(ModId::Position, id), Default::positionMod);
    case hash("var&_pitch"):     return target(ModKey::createNXYZ(ModId::Pitch, id), Default::pitchMod);
    case hash("var&_cutoff"):    // fallthrough
    case hash("var&_cutoff&"):
        return ensure(filters, Default::numFilters)
            && target(ModKey::createNXYZ(ModId::FilCutoff, id, n), Default::filterCutoffMod);
    case hash("var&_resonance"): // fallthrough
    case hash("var&_resonance&"):
        return ensure(filters, Default::numFilters)
            && target(ModKey::createNXYZ(ModId::FilResonance, id, n), Default::filterResonanceMod);
    case hash("var&_fil&gain"):
        return ensure(filters, Default::numFilters)
            && target(ModKey::createNXYZ(ModId::FilGain, id, n), Default::filterGainMod);
    case hash("var&_eq&gain"):
        return ensure(equalizers, Default::numEQs)
            && target(ModKey::createNXYZ(ModId::EqGain, id, n), Default::eqGainMod);
    case hash("var&_eq&freq"):
        return ensure(equalizers, Default::numEQs)
            && target(ModKey::createNXYZ(ModId::EqFrequency, id, n), Default::eqFrequencyMod);
    case hash("var&_eq&bw"):
        return ensure(equalizers, Default::numEQs)
            && target(ModKey::createNXYZ(ModId::EqBandwidth, id, n), Default::eqBandwidthMod);
    default:
        return false;
    }
}

} // namespace sfz
