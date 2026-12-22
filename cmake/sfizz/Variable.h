// SPDX-License-Identifier: BSD-2-Clause
//
// Añadido de AudioMasterTool a sfizz 1.2.3 (se compila dentro de sfizz, ver cmake/CorregirSfizz.cmake).

#pragma once
#include "../ModGenerator.h"
#include "../../VoiceManager.h"

namespace sfz {

class Resources;

/**
 * Variables de ARIA: varNN_onccX, varNN_curveccX, varNN_mod y varNN_<destino>.
 *
 * El valor de una variable es la suma (add) o el producto (mult) de sus controladores, cada uno
 * pasado por su curva y multiplicado por su varNN_onccX. Ese valor modula los destinos de la variable.
 * Los controladores propios de cada nota (131 fuerza, 133 número de nota...) valen lo de su nota.
 */
class VariableSource : public ModGenerator {
public:
    VariableSource(Resources& res, VoiceManager& manager, ModGenerator& controllers)
        : res_(res), voiceManager_(manager), controllers_(controllers) {}
    void init(const ModKey&, NumericId<Voice>, unsigned) override {}
    void generate(const ModKey& sourceKey, NumericId<Voice> voiceId, absl::Span<float> buffer) override;

private:
    Resources& res_;
    VoiceManager& voiceManager_;
    ModGenerator& controllers_;
};

} // namespace sfz
