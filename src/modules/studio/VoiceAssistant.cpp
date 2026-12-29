#include "modules/studio/VoiceAssistant.h"
#include "i18n/I18n.h"

#include "dsp/PitchCorrector.h"
#include "dsp/PitchDetector.h"
#include "dsp/fx/Filters.h"
#include "dsp/fx/Presets.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"
#include "ui/Help.h"

#include <cmath>

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        /** Un estilo = un preset de voz de fábrica, con lo que el asistente necesita saber de él. */
        struct Style
        {
            const dsp::fx::Preset* preset = nullptr;
            bool tunes = false;        // tiene afinador que corrige (paso 3)
            bool pitched = false;      // tiene afinador o armonizador (tonalidad y tipo de voz)
            int defaultAmount = -1;    // 0..100 equivalente a su velocidad (-1 = no afina)
        };

        float presetValue (const dsp::fx::PresetPedal& pedal, const char* id, float fallback)
        {
            for (const auto& [key, value] : pedal.values)
                if (key == id)
                    return value;
            return fallback;
        }

        const std::vector<Style>& styles()
        {
            static const std::vector<Style> list = []
            {
                std::vector<Style> out;
                for (const auto& p : dsp::fx::factoryPresets())
                {
                    if (p.category != "Voz")
                        continue;
                    Style s;
                    s.preset = &p;
                    for (const auto& pedal : p.pedals)
                    {
                        if (pedal.effectId == "harmonizer")
                            s.pitched = true;
                        if (pedal.effectId == "autotune")
                        {
                            s.pitched = true;
                            const auto* d = dsp::fx::findEffect ("autotune");
                            const float amount = presetValue (pedal, "amount", d != nullptr ? d->params[3].defaultValue : 1.0f);
                            const float speed = presetValue (pedal, "speed", d != nullptr ? d->params[2].defaultValue : 25.0f);
                            if (amount > 0.0f)
                            {
                                s.tunes = true;
                                // inversa de velocidad = 160 · (1 − x)²
                                s.defaultAmount = juce::jlimit (0, 100, juce::roundToInt (100.0 * (1.0 - std::sqrt (speed / 160.0))));
                            }
                        }
                    }
                    out.push_back (s);
                }
                return out;
            }();
            return list;
        }

        juce::String styleTitle (const Style& s) { return juce::String::fromUTF8 (amt::i18n::tr (s.preset->name).c_str()); }
        juce::String styleDescription (const Style& s) { return juce::String::fromUTF8 (amt::i18n::tr (s.preset->description).c_str()); }
        juce::String styleGroup (const Style& s) { return juce::String::fromUTF8 (amt::i18n::tr (s.preset->group).c_str()); }

        const char* const pitchNames[] { "Do", "Do#", "Re", "Mib", "Mi", "Fa", "Fa#", "Sol", "Lab", "La", "Sib", "Si" };

        void setParam (juce::XmlElement& pedal, const char* id, double value)
        {
            for (auto* p : pedal.getChildWithTagNameIterator ("PARAM"))
                if (p->getStringAttribute ("id") == id)
                {
                    p->setAttribute ("value", value);
                    return;
                }
            auto* p = pedal.createNewChildElement ("PARAM");
            p->setAttribute ("id", id);
            p->setAttribute ("value", value);
        }
    }

    // =====================================================================================
    class VoiceAssistant::StyleCard final : public juce::Component
    {
    public:
        StyleCard (VoiceAssistant& o, int i) : owner (o), index (i)
        {
            setRepaintsOnMouseActivity (true);
            const auto& s = styles()[static_cast<size_t> (i)];
            setTitle (styleTitle (s));
            ui::setHelp (*this, styleTitle (s) + "\n" + styleDescription (s) + u ("\nHaz clic para elegirlo; suena al momento."));
        }

        void paint (juce::Graphics& g) override
        {
            const auto& s = styles()[static_cast<size_t> (index)];
            const bool selected = owner.style == index;
            auto area = getLocalBounds().toFloat().reduced (2.0f);
            g.setColour (selected ? ui::Colours::brass.withAlpha (0.28f) : ui::Colours::panelRaised.withAlpha (isMouseOver() ? 0.9f : 0.6f));
            g.fillRoundedRectangle (area, 7.0f);
            g.setColour (selected ? ui::Colours::brassLight : ui::Colours::outline);
            g.drawRoundedRectangle (area, 7.0f, selected ? 2.0f : 1.0f);
            auto text = area.reduced (10.0f, 6.0f).toNearestInt();
            g.setColour (selected ? ui::Colours::brassLight : ui::Colours::text);
            g.setFont (ui::makeFont (15.0f, true));
            g.drawFittedText (styleTitle (s), text.removeFromTop (20), juce::Justification::centredLeft, 1);
            g.setColour (ui::Colours::textDim);
            g.setFont (ui::makeFont (12.5f));
            g.drawFittedText (styleDescription (s), text, juce::Justification::topLeft, 2, 0.9f);
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (! e.mouseWasDraggedSinceMouseDown())
                owner.selectStyle (index);
        }

    private:
        VoiceAssistant& owner;
        int index;
    };

    // =====================================================================================
    /** Las tarjetas por apartados (Afinación, Armonías, Ambiente...), en tres columnas. */
    class VoiceAssistant::StyleGrid final : public juce::Component
    {
    public:
        explicit StyleGrid (std::vector<std::unique_ptr<StyleCard>>& c) : cards (c)
        {
            for (auto& card : cards)
                addAndMakeVisible (*card);
        }

        void layout (int width)
        {
            headers.clear();
            constexpr int columns = 3, cardHeight = 62, headerHeight = 26;
            const int w = width / columns;
            int y = 0, column = 0;
            juce::String group;
            for (size_t i = 0; i < cards.size(); ++i)
            {
                const auto g = styleGroup (styles()[i]);
                if (i == 0 || g != group)
                {
                    if (column != 0)
                        y += cardHeight;
                    column = 0;
                    group = g;
                    headers.push_back ({ g, y + (i == 0 ? 0 : 6) });
                    y += headerHeight + (i == 0 ? 0 : 6);
                }
                cards[i]->setBounds (column * w, y, w - 6, cardHeight - 4);
                if (++column == columns)
                {
                    column = 0;
                    y += cardHeight;
                }
            }
            if (column != 0)
                y += cardHeight;
            setSize (width, y + 4);
        }

        void paint (juce::Graphics& g) override
        {
            for (const auto& [text, y] : headers)
            {
                g.setColour (ui::Colours::brass);
                g.setFont (ui::makeFont (13.0f, true).withExtraKerningFactor (0.08f));
                g.drawText (ui::toUpperSpanish (text), 2, y, getWidth(), 22, juce::Justification::centredLeft);
            }
        }

    private:
        std::vector<std::unique_ptr<StyleCard>>& cards;
        std::vector<std::pair<juce::String, int>> headers;
    };

    // =====================================================================================
    VoiceAssistant::VoiceAssistant (studio::StudioEngine& s, int t) : studio (s), track (t)
    {
        if (juce::isPositiveAndBelow (track, studio.getNumTracks()))
            previous = studio.getChain (track).saveState();

        title.setFont (ui::makeFont (19.0f, true));
        title.setColour (juce::Label::textColourId, ui::Colours::brassLight);
        title.setText (u ("Voz fácil: mejora tu voz en tres pasos"), juce::dontSendNotification);
        ui::styleSectionHeader (step1, u ("1. ELIGE UN ESTILO"));
        ui::styleSectionHeader (step2, u ("2. ¿EN QUÉ TONALIDAD CANTAS?"));
        ui::styleSectionHeader (step3, u ("3. ¿CUÁNTO QUIERES QUE SE NOTE LA AFINACIÓN?"));
        for (auto* l : { &keyInfo, &amountLow, &amountHigh, &voiceLabel, &note })
        {
            l->setFont (ui::makeFont (13.5f));
            l->setColour (juce::Label::textColourId, ui::Colours::textDim);
        }
        amountLow.setText (u ("Suave, natural"), juce::dontSendNotification);
        amountHigh.setText (u ("Robótica"), juce::dontSendNotification);
        amountHigh.setJustificationType (juce::Justification::centredRight);
        voiceLabel.setText (u ("Tu voz es:"), juce::dontSendNotification);
        note.setText (u ("Los cambios suenan al momento: dale a reproducir en el estudio. Luego puedes retocar cada pedal "
                         "en la pedalera, o volver a lo de antes."), juce::dontSendNotification);
        note.setJustificationType (juce::Justification::topLeft);
        for (auto* c : std::initializer_list<juce::Component*> { &title, &step1, &step2, &step3, &keyInfo, &amountLow, &amountHigh, &voiceLabel, &note })
            addAndMakeVisible (*c);

        for (int i = 0; i < static_cast<int> (styles().size()); ++i)
            cards.push_back (std::make_unique<StyleCard> (*this, i));
        grid = std::make_unique<StyleGrid> (cards);
        gridView.setViewedComponent (grid.get(), false);
        gridView.setScrollBarsShown (true, false);
        gridView.setScrollOnDragMode (juce::Viewport::ScrollOnDragMode::never);
        addAndMakeVisible (gridView);

        keyBox.addItem (u ("No lo sé: que corrija a la nota más cercana"), 1);
        for (int k = 0; k < 12; ++k)
            keyBox.addItem (u (pitchNames[k]) + u (" mayor"), 2 + k);
        for (int k = 0; k < 12; ++k)
            keyBox.addItem (u (pitchNames[k]) + u (" menor"), 14 + k);
        keyBox.setSelectedId (1, juce::dontSendNotification);
        keyBox.onChange = [this] { apply(); };
        addAndMakeVisible (keyBox);
        detectButton.setButtonText (u ("Detectarla en mi toma"));
        detectButton.setTooltip (u ("Escucha lo grabado en esta pista y calcula la tonalidad más probable"));
        detectButton.onClick = [this] { detectKey(); };
        addAndMakeVisible (detectButton);

        amountSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        amountSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        amountSlider.setRange (0.0, 100.0, 1.0);
        amountSlider.onDragStart = [this] { amountTouched = true; };
        amountSlider.onDragEnd = [this] { amountTouched = true; apply(); };
        amountSlider.onValueChange = [this]
        {
            amountTouched = true;
            if (! amountSlider.isMouseButtonDown())
                apply();
        };
        addAndMakeVisible (amountSlider);
        voiceBox.addItem (u ("Grave (bajo, barítono)"), 1);
        voiceBox.addItem (u ("Media (tenor, contralto)"), 2);
        voiceBox.addItem (u ("Aguda (soprano, voz infantil)"), 3);
        voiceBox.setSelectedId (2, juce::dontSendNotification);
        voiceBox.onChange = [this] { apply(); };
        addAndMakeVisible (voiceBox);

        applyButton.setButtonText (u ("Aplicar"));
        ui::setPrimary (applyButton);
        applyButton.onClick = [this] { apply(); };
        undoButton.setButtonText (u ("Volver a lo de antes"));
        undoButton.onClick = [this]
        {
            if (previous != nullptr && onApply)
                onApply (*previous);
        };
        closeButton.setButtonText (u ("Listo"));
        closeButton.onClick = [this] { if (onClose) onClose(); };
        for (auto* b : { &applyButton, &undoButton, &closeButton })
            addAndMakeVisible (*b);

        ui::setHelp (keyBox, u ("Tonalidad\nLas notas a las que se lleva la voz. Si no la sabes, deja «No lo sé»: corrige a la nota más cercana, "
                                "sin escala. Con la tonalidad correcta, la voz nunca cae en una nota que no pega."));
        ui::setHelp (detectButton, u ("Detectar la tonalidad\nEscucha lo grabado en esta pista (hasta 90 segundos) y propone la tonalidad más "
                                      "probable. Hacen falta unos segundos de voz cantada."));
        ui::setHelp (amountSlider, u ("Cuánto se nota la afinación\nHacia la izquierda corrige despacio y no del todo: suena natural y deja "
                                      "pasar el vibrato. Hacia la derecha salta de nota en nota al instante: el efecto robótico (Cher)."));
        ui::setHelp (voiceBox, u ("Tipo de voz\nAyuda a detectar bien las notas. Con voz aguda el efecto tiene algo menos de retraso."));
        ui::setHelp (undoButton, u ("Volver a lo de antes\nDeja la pedalera como estaba al abrir este asistente."));
        ui::setHelp (applyButton, u ("Aplicar\nPone en la pedalera de la pista lo elegido (ya se aplica solo al cambiar algo)."));
        ui::setHelp (closeButton, u ("Listo\nCierra el asistente y deja la pedalera como está. Puedes retocar cada pedal en la pedalera."));
        keyInfo.setText (u ("Si no la sabes, no pasa nada: puedes detectarla o dejar «No lo sé»."), juce::dontSendNotification);
        selectStyle (1);
        setSize (780, 760);
    }

    VoiceAssistant::~VoiceAssistant()
    {
        *alive = false;
        gridView.setViewedComponent (nullptr, false);
    }

    juce::String VoiceAssistant::getStyleName (int index) const
    {
        return juce::isPositiveAndBelow (index, getNumStyles()) ? styleTitle (styles()[static_cast<size_t> (index)]) : juce::String();
    }

    int VoiceAssistant::getNumStyles() const noexcept
    {
        return static_cast<int> (styles().size());
    }

    void VoiceAssistant::selectStyle (int index)
    {
        style = juce::jlimit (0, getNumStyles() - 1, index);
        const auto& s = styles()[static_cast<size_t> (style)];
        amountTouched = false;
        if (s.defaultAmount >= 0)
            amountSlider.setValue (s.defaultAmount, juce::dontSendNotification);
        if (auto* card = juce::isPositiveAndBelow (style, static_cast<int> (cards.size())) ? cards[static_cast<size_t> (style)].get() : nullptr)
            if (card->getHeight() > 0)
                gridView.autoScroll (0, card->getBounds().getCentreY() - gridView.getViewPositionY(), 0, 0);
        refresh();
        apply();
    }

    int VoiceAssistant::getKey() const noexcept
    {
        const int id = keyBox.getSelectedId();
        return id >= 2 ? (id - 2) % 12 : -1;
    }

    bool VoiceAssistant::isMinor() const noexcept
    {
        return keyBox.getSelectedId() >= 14;
    }

    void VoiceAssistant::setKey (int pitchClass, bool minor)
    {
        keyBox.setSelectedId (pitchClass < 0 ? 1 : (minor ? 14 : 2) + ((pitchClass % 12) + 12) % 12, juce::dontSendNotification);
        apply();
    }

    void VoiceAssistant::refresh()
    {
        const auto& s = styles()[static_cast<size_t> (style)];
        for (auto* c : std::initializer_list<juce::Component*> { &keyBox, &voiceBox, &voiceLabel })
            c->setEnabled (s.pitched);
        for (auto* c : std::initializer_list<juce::Component*> { &amountSlider, &amountLow, &amountHigh })
            c->setEnabled (s.tunes);
        step2.setAlpha (s.pitched ? 1.0f : 0.45f);
        step3.setAlpha (s.tunes ? 1.0f : 0.45f);
        detectButton.setEnabled (s.pitched && ! detecting);
        for (auto& c : cards)
            c->repaint();
    }

    std::unique_ptr<juce::XmlElement> VoiceAssistant::buildChain() const
    {
        const auto& s = styles()[static_cast<size_t> (style)];
        auto chain = std::make_unique<juce::XmlElement> ("CHAIN");
        const int key = getKey();
        const double amount = amountSlider.getValue() / 100.0;
        const double voice = voiceBox.getSelectedId() - 1;
        const double scale = key < 0 ? static_cast<double> (dsp::ScaleType::chromatic)
                                     : static_cast<double> (isMinor() ? dsp::ScaleType::naturalMinor : dsp::ScaleType::major);
        for (const auto& pedal : s.preset->pedals)
        {
            auto* px = chain->createNewChildElement ("PEDAL");
            px->setAttribute ("type", juce::String (pedal.effectId));
            px->setAttribute ("bypass", pedal.bypassed);
            for (const auto& [id, value] : pedal.values)
                setParam (*px, id.c_str(), value);

            const bool autotune = pedal.effectId == "autotune";
            if (autotune || pedal.effectId == "harmonizer")
            {
                setParam (*px, "voice", voice);
                setParam (*px, "key", std::max (0, key));
                setParam (*px, "scale", scale);
            }
            // Si se ha movido "cuánto se nota": suave = corrige despacio y no del todo; robótica = al instante.
            // Si no, se respeta la velocidad e intensidad del preset (los que solo transportan no se tocan)
            if (autotune && s.tunes && amountTouched)
            {
                setParam (*px, "speed", 160.0 * (1.0 - amount) * (1.0 - amount));
                setParam (*px, "amount", 0.55 + 0.45 * amount);
            }
        }
        return chain;
    }

    void VoiceAssistant::apply()
    {
        if (onApply)
            onApply (*buildChain());
    }

    // =====================================================================================
    transcription::KeyEstimate VoiceAssistant::detectKeyInAudio (const juce::AudioBuffer<float>& audio, double sampleRate, double& voicedSeconds)
    {
        voicedSeconds = 0.0;
        if (audio.getNumSamples() == 0 || sampleRate <= 0.0)
            return {};
        // Mono, filtrado y submuestreado a unos 11 kHz (el tono de la voz no pasa de 1,2 kHz)
        const int decimation = std::max (1, static_cast<int> (std::floor (sampleRate / 11025.0)));
        const double rate = sampleRate / decimation;
        dsp::fx::Biquad lp1, lp2;
        lp1.set (dsp::fx::Biquad::Kind::lowPass, sampleRate, rate * 0.4, 0.5412);
        lp2.set (dsp::fx::Biquad::Kind::lowPass, sampleRate, rate * 0.4, 1.3066);
        std::vector<float> mono;
        mono.reserve (static_cast<size_t> (audio.getNumSamples() / decimation + 1));
        for (int i = 0; i < audio.getNumSamples(); ++i)
        {
            float v = 0.0f;
            for (int c = 0; c < audio.getNumChannels(); ++c)
                v += audio.getSample (c, i);
            v = lp2.process (lp1.process (v / static_cast<float> (audio.getNumChannels())));
            if (i % decimation == 0)
                mono.push_back (v);
        }

        dsp::PitchDetector detector;
        detector.prepare (rate, 65.0, 1100.0);
        detector.setSilenceThresholdDb (-45.0);
        const int window = detector.getWindowSize();
        const int hop = std::max (1, static_cast<int> (rate * 0.01));
        std::vector<transcription::NoteEvent> notes;
        for (int start = 0; start + window <= static_cast<int> (mono.size()); start += hop)
        {
            const auto r = detector.process (mono.data() + start);
            if (! r.valid)
                continue;
            transcription::NoteEvent n;
            n.start = start / rate;
            n.end = n.start + hop / rate;
            n.pitch = static_cast<int> (std::lround (69.0 + 12.0 * std::log2 (r.frequency / 440.0)));
            notes.push_back (n);
            voicedSeconds += hop / rate;
        }
        return transcription::estimateKey (notes);
    }

    void VoiceAssistant::detectKey()
    {
        if (detecting || ! juce::isPositiveAndBelow (track, studio.getNumTracks()))
            return;
        // Lo grabado en la pista (hasta 90 s)
        const double sr = studio.getSampleRate();
        std::vector<std::shared_ptr<const studio::ClipData>> clips;
        for (const auto& c : studio.getTrack (track).clips)
            if (auto clip = studio.getClip (c.clipId))
                clips.push_back (clip);
        if (clips.empty() || sr <= 0.0)
        {
            keyInfo.setText (u ("Esta pista todavía no tiene nada grabado."), juce::dontSendNotification);
            return;
        }
        detecting = true;
        refresh();
        keyInfo.setText (u ("Escuchando tu toma..."), juce::dontSendNotification);
        std::weak_ptr<bool> weak = alive;
        juce::Thread::launch ([this, weak, clips, sr]
        {
            const int limit = static_cast<int> (sr * 90.0);
            int total = 0;
            for (const auto& c : clips)
                total += static_cast<int> (std::min<std::int64_t> (c->length(), limit));
            juce::AudioBuffer<float> audio (1, std::max (1, std::min (total, limit)));
            audio.clear();
            int pos = 0;
            for (const auto& c : clips)
            {
                const int n = static_cast<int> (std::min<std::int64_t> (c->length(), audio.getNumSamples() - pos));
                if (n <= 0)
                    break;
                juce::AudioBuffer<float> part;
                if (! c->read (part, 0, n))
                    continue;
                for (int ch = 0; ch < part.getNumChannels(); ++ch)
                    audio.addFrom (0, pos, part, ch, 0, n, 1.0f / static_cast<float> (part.getNumChannels()));
                pos += n;
            }
            double voiced = 0.0;
            const auto key = detectKeyInAudio (audio, sr, voiced);
            juce::MessageManager::callAsync ([this, weak, key, voiced]
            {
                if (weak.lock() == nullptr)
                    return;
                detecting = false;
                if (voiced < 3.0 || key.confidence <= 0.0)
                {
                    keyInfo.setText (u ("No hay suficiente voz cantada para saberlo (hacen falta unos segundos)."), juce::dontSendNotification);
                }
                else
                {
                    setKey (key.tonic, key.minor);
                    const auto sure = key.confidence >= 0.75 ? u ("bastante seguro") : key.confidence >= 0.55 ? u ("probable") : u ("dudoso");
                    keyInfo.setText (u ("Parece ") + juce::String::fromUTF8 (transcription::keyName (key).c_str()) + " (" + sure
                                         + u ("). Si te suena raro, prueba otra o «No lo sé»."),
                                     juce::dontSendNotification);
                }
                refresh();
            });
        });
    }

    // =====================================================================================
    void VoiceAssistant::paint (juce::Graphics& g)
    {
        g.fillAll (ui::Colours::background);
        ui::drawPlate (g, getLocalBounds().reduced (6).toFloat(), true, 10.0f);
    }

    void VoiceAssistant::resized()
    {
        auto area = getLocalBounds().reduced (26, 20);
        title.setBounds (area.removeFromTop (30));
        area.removeFromTop (6);
        step1.setBounds (area.removeFromTop (20));
        area.removeFromTop (6);

        // De abajo arriba: botones, nota, paso 3 y paso 2; las tarjetas ocupan lo que queda
        auto buttons = area.removeFromBottom (34);
        closeButton.setBounds (buttons.removeFromRight (110));
        buttons.removeFromRight (8);
        undoButton.setBounds (buttons.removeFromRight (180));
        buttons.removeFromRight (8);
        applyButton.setBounds (buttons.removeFromRight (120));
        area.removeFromBottom (6);
        note.setBounds (area.removeFromBottom (36));
        area.removeFromBottom (4);

        auto voiceRow = area.removeFromBottom (28);
        voiceLabel.setBounds (voiceRow.removeFromLeft (110));
        voiceBox.setBounds (voiceRow.removeFromLeft (280));
        area.removeFromBottom (6);
        auto amountRow = area.removeFromBottom (28);
        amountLow.setBounds (amountRow.removeFromLeft (110));
        amountHigh.setBounds (amountRow.removeFromRight (80));
        amountSlider.setBounds (amountRow);
        area.removeFromBottom (4);
        step3.setBounds (area.removeFromBottom (20));
        area.removeFromBottom (8);
        keyInfo.setBounds (area.removeFromBottom (24));
        auto keyRow = area.removeFromBottom (30);
        detectButton.setBounds (keyRow.removeFromRight (190));
        keyRow.removeFromRight (8);
        keyBox.setBounds (keyRow);
        area.removeFromBottom (4);
        step2.setBounds (area.removeFromBottom (20));
        area.removeFromBottom (10);

        gridView.setBounds (area);
        grid->layout (gridView.getMaximumVisibleWidth());
    }
}
