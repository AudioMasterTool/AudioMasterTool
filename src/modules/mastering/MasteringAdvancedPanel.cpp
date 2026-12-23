#include "modules/mastering/MasteringAdvancedPanel.h"
#include "i18n/I18n.h"

#include "ui/AmtLookAndFeel.h"
#include "ui/Help.h"

#include <cmath>

namespace amt::modules
{
    namespace ms = dsp::mastering;

    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        constexpr int knobWidth = 64, cellHeight = 80, stackWidth = 112, headerHeight = 22, gap = 6;
    }

    // =====================================================================================
    /** Mando giratorio con su nombre encima y el valor debajo. */
    struct MasteringAdvancedPanel::Knob final : public juce::Component
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
        juce::Label caption;

        Knob()
        {
            caption.setFont (ui::makeFont (11.0f, true));
            caption.setColour (juce::Label::textColourId, ui::Colours::textDim);
            caption.setJustificationType (juce::Justification::centred);
            caption.setMinimumHorizontalScale (0.6f);
            slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, knobWidth, 16);
            addAndMakeVisible (slider);
            addAndMakeVisible (caption);
        }
        void resized() override
        {
            auto r = getLocalBounds();
            caption.setBounds (r.removeFromTop (14));
            slider.setBounds (r);
        }
    };

    /** Columna con el nombre de un bloque, su interruptor y un segundo control (auto, tipo...). */
    struct MasteringAdvancedPanel::EqRow final : public juce::Component
    {
        juce::Label title;
        juce::ToggleButton enabled;
        juce::ComboBox type;
        Knob *frequency = nullptr, *gain = nullptr, *q = nullptr;

        EqRow()
        {
            title.setFont (ui::makeFont (12.0f, true));
            title.setColour (juce::Label::textColourId, ui::Colours::brassLight);
            enabled.setButtonText (u ("Activa"));
            type.addItem (u ("Campana"), 1);
            type.addItem (u ("Estantería grave"), 2);
            type.addItem (u ("Estantería aguda"), 3);
            for (auto* c : std::initializer_list<juce::Component*> { &title, &enabled, &type })
                addAndMakeVisible (*c);
        }
        void resized() override
        {
            auto r = getLocalBounds();
            title.setBounds (r.removeFromTop (18));
            enabled.setBounds (r.removeFromTop (24));
            r.removeFromTop (4);
            type.setBounds (r.removeFromTop (24));
        }
    };

    struct MasteringAdvancedPanel::CompRow final : public juce::Component
    {
        juce::Label title, reduction;
        juce::ToggleButton enabled, automatic;
        Knob *threshold = nullptr, *ratio = nullptr, *attack = nullptr, *release = nullptr, *knee = nullptr, *makeup = nullptr;
        Knob* width = nullptr;   // solo en las bandas

        CompRow()
        {
            title.setFont (ui::makeFont (12.0f, true));
            title.setColour (juce::Label::textColourId, ui::Colours::brassLight);
            reduction.setFont (ui::makeFont (11.5f));
            reduction.setColour (juce::Label::textColourId, ui::Colours::amber);
            enabled.setButtonText (u ("Activo"));
            automatic.setButtonText (u ("Umbral auto"));
            automatic.setTooltip (u ("El umbral se calcula con la propia canción (como en el modo sencillo)"));
            for (auto* c : std::initializer_list<juce::Component*> { &title, &reduction, &enabled, &automatic })
                addAndMakeVisible (*c);
        }
        void resized() override
        {
            auto r = getLocalBounds();
            title.setBounds (r.removeFromTop (18));
            enabled.setBounds (r.removeFromTop (20));
            automatic.setBounds (r.removeFromTop (20));
            reduction.setBounds (r);
        }
    };

    // =====================================================================================
    MasteringAdvancedPanel::Knob& MasteringAdvancedPanel::knob (const char* name, double min, double max, double step,
                                                                 const char* suffix, double centre, const char* help)
    {
        auto k = std::make_unique<Knob>();
        k->caption.setText (u (name), juce::dontSendNotification);
        k->slider.setRange (min, max, step);
        if (centre > min && centre < max)
            k->slider.setSkewFactorFromMidPoint (centre);
        k->slider.setTextValueSuffix (u (suffix));
        k->slider.onValueChange = [this] { changed(); };
        ui::setHelp (k->slider, u (name) + "\n" + u (help));
        addAndMakeVisible (*k);
        knobs.push_back (std::move (k));
        return *knobs.back();
    }

    MasteringAdvancedPanel::MasteringAdvancedPanel()
    {
        auto header = [this] (const char* text)
        {
            auto l = std::make_unique<juce::Label>();
            ui::styleSectionHeader (*l, u (text));
            addAndMakeVisible (*l);
            headers.push_back (std::move (l));
        };
        header ("FILTRO Y ECUALIZADOR");
        header ("MULTIBANDA");
        header ("COMPRESOR DE BUS");
        header ("SATURACIÓN Y ESTÉREO");
        header ("LIMITADOR Y VOLUMEN FINAL");

        highPass = &knob ("Paso alto", 0.0, 300.0, 1.0, " Hz", 60.0, "Frecuencia del filtro de subgraves (0 = apagado).");
        highPassOrder.addItem ("12 dB/oct", 2);
        highPassOrder.addItem ("24 dB/oct", 4);
        highPassOrder.onChange = [this] { changed(); };
        highPassOrder.setTooltip (u ("Pendiente del paso alto"));
        addAndMakeVisible (highPassOrder);

        const char* eqNames[4] = { "EQ 1", "EQ 2", "EQ 3", "EQ 4" };
        for (int i = 0; i < 4; ++i)
        {
            auto row = std::make_unique<EqRow>();
            row->title.setText (u (eqNames[i]), juce::dontSendNotification);
            row->enabled.onClick = [this] { changed(); };
            row->type.onChange = [this] { changed(); };
            row->frequency = &knob ("Frecuencia", 20.0, 20000.0, 1.0, " Hz", 1000.0, "Frecuencia central (o de corte de la estantería).");
            row->gain = &knob ("Ganancia", -12.0, 12.0, 0.1, " dB", 0.0, "Cuánto se sube o se baja.");
            row->q = &knob ("Q", 0.1, 10.0, 0.01, "", 1.0, "Anchura de la campana: más Q, más estrecha.");
            addAndMakeVisible (*row);
            eqRows.push_back (std::move (row));
        }

        crossLow = &knob ("Cruce grave", 40.0, 1000.0, 1.0, " Hz", 200.0, "Separación entre la banda grave y la media (Linkwitz-Riley de 4.º orden).");
        crossHigh = &knob ("Cruce agudo", 500.0, 16000.0, 10.0, " Hz", 3000.0, "Separación entre la banda media y la aguda.");
        const char* bandNames[3] = { "Graves", "Medios", "Agudos" };
        auto makeComp = [this] (CompRow& row, bool withWidth)
        {
            row.enabled.onClick = [this] { changed(); };
            row.automatic.onClick = [this] { changed(); };
            row.threshold = &knob ("Umbral", -60.0, 0.0, 0.1, " dB", -20.0, "Nivel (RMS) a partir del que comprime.");
            row.ratio = &knob ("Ratio", 1.0, 20.0, 0.1, ":1", 4.0, "Cuánto comprime lo que pasa del umbral (2:1 suave, 10:1 fuerte).");
            row.attack = &knob ("Ataque", 0.1, 300.0, 0.1, " ms", 20.0, "Lo que tarda en empezar a comprimir: corto controla los golpes, largo los deja pasar.");
            row.release = &knob ("Liberación", 5.0, 3000.0, 1.0, " ms", 200.0, "Lo que tarda en soltar.");
            row.knee = &knob ("Rodilla", 0.0, 24.0, 0.5, " dB", 6.0, "Transición suave alrededor del umbral.");
            row.makeup = &knob ("Ganancia", -12.0, 12.0, 0.1, " dB", 0.0, "Subir o bajar la banda (o el bus) después de comprimir.");
            if (withWidth)
                row.width = &knob ("Anchura", 0.0, 200.0, 1.0, " %", 100.0, "Imagen estéreo de la banda: 0 % = mono, 100 % = igual, 200 % = el doble de lados.");
            addAndMakeVisible (row);
        };
        for (int i = 0; i < 3; ++i)
        {
            auto row = std::make_unique<CompRow>();
            row->title.setText (u (bandNames[i]), juce::dontSendNotification);
            makeComp (*row, true);
            bandRows.push_back (std::move (row));
        }
        glueRow = std::make_unique<CompRow>();
        glueRow->title.setText (u ("Bus"), juce::dontSendNotification);
        makeComp (*glueRow, false);
        sidechain = &knob ("Filtro detección", 0.0, 500.0, 1.0, " Hz", 100.0, "Paso alto en lo que «escucha» el compresor de bus: que el bombo no lo haga bombear (0 = apagado).");

        drive = &knob ("Saturación", 0.0, 18.0, 0.1, " dB", 6.0, "Cuánto se empuja contra la curva de saturación (con sobremuestreo x4).");
        mix = &knob ("Mezcla", 0.0, 100.0, 1.0, " %", 50.0, "Cuánta señal saturada se mezcla con la limpia.");
        width = &knob ("Anchura", 0.0, 200.0, 1.0, " %", 100.0, "Imagen estéreo global.");
        monoBass = &knob ("Graves mono", 0.0, 300.0, 1.0, " Hz", 120.0, "Por debajo de esta frecuencia, los graves al centro (0 = apagado).");

        clip = &knob ("Recorte", 0.0, 12.0, 0.1, " dB", 4.0, "Recorta la punta de los golpes antes del limitador (hasta tantos dB): un máster fuerte sin que el limitador aplaste toda la mezcla. De 3 a 6 dB suele bastar; con más, se oye.");
        lookahead = &knob ("Anticipación", 0.5, 10.0, 0.1, " ms", 2.0, "Cuánto ve venir el limitador: más, picos más suaves pero más pre-eco.");
        release = &knob ("Liberación", 0.0, 2000.0, 1.0, " ms", 150.0, "0 = automática (40-250 ms según lo que trabaje).");
        target = &knob ("Sonoridad", -30.0, -5.0, 0.1, " LUFS", -14.0, "Sonoridad integrada final (EBU R128).");
        ceiling = &knob ("Techo", -6.0, 0.0, 0.1, " dBTP", -1.0, "Pico real máximo (BS.1770).");
        normalizeToggle.setButtonText (u ("Llevar a la sonoridad"));
        normalizeToggle.setTooltip (u ("Si se desmarca, no se cambia el volumen: solo se limita al techo"));
        normalizeToggle.onClick = [this] { changed(); };
        addAndMakeVisible (normalizeToggle);

        copyButton.setButtonText (u ("Partir del modo sencillo"));
        copyButton.setTooltip (u ("Copia aquí lo que hace el modo sencillo con sus mandos (y los umbrales que calculó para esta canción)"));
        copyButton.onClick = [this] { if (onCopyFromSimple) onCopyFromSimple(); };
        saveButton.setButtonText (u ("Guardar preset..."));
        saveButton.onClick = [this] { if (onSavePreset) onSavePreset(); };
        loadButton.setButtonText (u ("Cargar preset..."));
        loadButton.onClick = [this] { if (onLoadPreset) onLoadPreset(); };
        for (auto* b : { &copyButton, &saveButton, &loadButton })
            addAndMakeVisible (*b);

        setAdvanced (ms::advancedFromSimple ({}));
        setLoudness (true, -14.0, -1.0);
    }

    MasteringAdvancedPanel::~MasteringAdvancedPanel() = default;

    void MasteringAdvancedPanel::changed()
    {
        // Los umbrales manuales solo se mueven si no están en automático
        for (auto* row : { bandRows[0].get(), bandRows[1].get(), bandRows[2].get(), glueRow.get() })
            row->threshold->slider.setEnabled (! row->automatic.getToggleState());
        target->slider.setEnabled (normalizeToggle.getToggleState());
        if (! updating && onChange)
            onChange();
    }

    // =====================================================================================
    void MasteringAdvancedPanel::setAdvanced (const ms::Advanced& a)
    {
        const juce::ScopedValueSetter<bool> guard (updating, true);
        auto set = [] (Knob* k, double v) { k->slider.setValue (v, juce::dontSendNotification); };
        set (highPass, a.highPassHz);
        highPassOrder.setSelectedId (a.highPassOrder >= 4 ? 4 : 2, juce::dontSendNotification);
        for (size_t i = 0; i < 4; ++i)
        {
            auto& row = *eqRows[i];
            const auto& e = a.eq[i];
            row.enabled.setToggleState (e.enabled, juce::dontSendNotification);
            row.type.setSelectedId (e.type == ms::EqBand::Type::lowShelf ? 2 : e.type == ms::EqBand::Type::highShelf ? 3 : 1, juce::dontSendNotification);
            set (row.frequency, e.frequency);
            set (row.gain, e.gainDb);
            set (row.q, e.q);
        }
        set (crossLow, a.crossoverLowHz);
        set (crossHigh, a.crossoverHighHz);
        auto setComp = [&set] (CompRow& row, const ms::CompressorSettings& c)
        {
            row.enabled.setToggleState (c.enabled, juce::dontSendNotification);
            row.automatic.setToggleState (std::isnan (c.thresholdDb), juce::dontSendNotification);
            if (! std::isnan (c.thresholdDb))
                set (row.threshold, c.thresholdDb);
            set (row.ratio, c.ratio);
            set (row.attack, c.attackMs);
            set (row.release, c.releaseMs);
            set (row.knee, c.kneeDb);
            set (row.makeup, c.makeupDb);
            row.getProperties().set ("autoPercentile", c.autoPercentile);
            row.getProperties().set ("autoOffset", c.autoOffsetDb);
        };
        for (size_t k = 0; k < 3; ++k)
        {
            setComp (*bandRows[k], a.bands[k]);
            set (bandRows[k]->width, a.bandWidth[k] * 100.0);
        }
        setComp (*glueRow, a.glue);
        set (sidechain, a.glueSidechainHz);
        set (drive, a.saturationDriveDb);
        set (mix, a.saturationMix * 100.0);
        set (width, a.width * 100.0);
        set (monoBass, a.monoBassHz);
        set (lookahead, a.lookaheadMs);
        set (clip, a.clipDb);
        set (release, a.releaseMs);
        changed();
    }

    ms::Advanced MasteringAdvancedPanel::getAdvanced() const
    {
        ms::Advanced a;
        a.enabled = true;
        a.highPassHz = highPass->slider.getValue();
        a.highPassOrder = highPassOrder.getSelectedId() == 2 ? 2 : 4;
        for (size_t i = 0; i < 4; ++i)
        {
            const auto& row = *eqRows[i];
            auto& e = a.eq[i];
            e.enabled = row.enabled.getToggleState();
            e.type = row.type.getSelectedId() == 2 ? ms::EqBand::Type::lowShelf
                   : row.type.getSelectedId() == 3 ? ms::EqBand::Type::highShelf : ms::EqBand::Type::peak;
            e.frequency = row.frequency->slider.getValue();
            e.gainDb = row.gain->slider.getValue();
            e.q = row.q->slider.getValue();
        }
        a.crossoverLowHz = crossLow->slider.getValue();
        a.crossoverHighHz = crossHigh->slider.getValue();
        auto getComp = [] (const CompRow& row)
        {
            ms::CompressorSettings c;
            c.enabled = row.enabled.getToggleState();
            c.thresholdDb = row.automatic.getToggleState() ? std::numeric_limits<double>::quiet_NaN() : row.threshold->slider.getValue();
            c.ratio = row.ratio->slider.getValue();
            c.attackMs = row.attack->slider.getValue();
            c.releaseMs = row.release->slider.getValue();
            c.kneeDb = row.knee->slider.getValue();
            c.makeupDb = row.makeup->slider.getValue();
            c.autoPercentile = static_cast<double> (row.getProperties().getWithDefault ("autoPercentile", 0.95));
            c.autoOffsetDb = static_cast<double> (row.getProperties().getWithDefault ("autoOffset", 3.0));
            return c;
        };
        for (size_t k = 0; k < 3; ++k)
        {
            a.bands[k] = getComp (*bandRows[k]);
            a.bandWidth[k] = bandRows[k]->width->slider.getValue() / 100.0;
        }
        a.glue = getComp (*glueRow);
        a.glueSidechainHz = sidechain->slider.getValue();
        a.saturationDriveDb = drive->slider.getValue();
        a.saturationMix = mix->slider.getValue() / 100.0;
        a.width = width->slider.getValue() / 100.0;
        a.monoBassHz = monoBass->slider.getValue();
        a.lookaheadMs = lookahead->slider.getValue();
        a.clipDb = clip->slider.getValue();
        a.releaseMs = release->slider.getValue();
        return a;
    }

    void MasteringAdvancedPanel::setLoudness (bool normalize, double targetLufs, double ceilingDbTp)
    {
        const juce::ScopedValueSetter<bool> guard (updating, true);
        normalizeToggle.setToggleState (normalize, juce::dontSendNotification);
        target->slider.setValue (targetLufs, juce::dontSendNotification);
        ceiling->slider.setValue (ceilingDbTp, juce::dontSendNotification);
        changed();
    }

    bool MasteringAdvancedPanel::getNormalize() const { return normalizeToggle.getToggleState(); }
    double MasteringAdvancedPanel::getTargetLufs() const { return target->slider.getValue(); }
    double MasteringAdvancedPanel::getCeiling() const { return ceiling->slider.getValue(); }

    void MasteringAdvancedPanel::setReport (const ms::Report& r)
    {
        auto text = [] (bool enabled, double reduction, double threshold, bool automatic)
        {
            if (! enabled)
                return juce::String();
            juce::String t = u ("Reducción máx. ") + juce::String (reduction, 1).replaceCharacter ('.', ',') + " dB";
            if (automatic && ! std::isnan (threshold))
                t << u ("\nUmbral calculado: ") << juce::String (threshold, 1).replaceCharacter ('.', ',') << " dB";
            return t;
        };
        for (size_t k = 0; k < 3; ++k)
            bandRows[k]->reduction.setText (text (bandRows[k]->enabled.getToggleState(), r.bandMaxDb[k], r.effective.bands[k].thresholdDb,
                                                  bandRows[k]->automatic.getToggleState()), juce::dontSendNotification);
        glueRow->reduction.setText (text (glueRow->enabled.getToggleState(), r.glueMaxDb, r.effective.glue.thresholdDb,
                                          glueRow->automatic.getToggleState()), juce::dontSendNotification);
    }

    // =====================================================================================
    juce::var MasteringAdvancedPanel::toVar (const ms::Advanced& a, bool normalize, double targetLufs, double ceilingDb)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("formato", "AudioMasterTool master 1");
        o->setProperty ("highPassHz", a.highPassHz);
        o->setProperty ("highPassOrder", a.highPassOrder);
        juce::Array<juce::var> eq;
        for (const auto& e : a.eq)
        {
            auto* b = new juce::DynamicObject();
            b->setProperty ("on", e.enabled);
            b->setProperty ("type", static_cast<int> (e.type));
            b->setProperty ("freq", e.frequency);
            b->setProperty ("gain", e.gainDb);
            b->setProperty ("q", e.q);
            eq.add (juce::var (b));
        }
        o->setProperty ("eq", eq);
        o->setProperty ("crossLow", a.crossoverLowHz);
        o->setProperty ("crossHigh", a.crossoverHighHz);
        auto comp = [] (const ms::CompressorSettings& c)
        {
            auto* b = new juce::DynamicObject();
            b->setProperty ("on", c.enabled);
            b->setProperty ("auto", std::isnan (c.thresholdDb));
            b->setProperty ("threshold", std::isnan (c.thresholdDb) ? 0.0 : c.thresholdDb);
            b->setProperty ("ratio", c.ratio);
            b->setProperty ("attack", c.attackMs);
            b->setProperty ("release", c.releaseMs);
            b->setProperty ("knee", c.kneeDb);
            b->setProperty ("makeup", c.makeupDb);
            b->setProperty ("autoPercentile", c.autoPercentile);
            b->setProperty ("autoOffset", c.autoOffsetDb);
            return juce::var (b);
        };
        juce::Array<juce::var> bands, widths;
        for (size_t k = 0; k < 3; ++k)
        {
            bands.add (comp (a.bands[k]));
            widths.add (a.bandWidth[k]);
        }
        o->setProperty ("bands", bands);
        o->setProperty ("bandWidth", widths);
        o->setProperty ("glue", comp (a.glue));
        o->setProperty ("sidechain", a.glueSidechainHz);
        o->setProperty ("drive", a.saturationDriveDb);
        o->setProperty ("mix", a.saturationMix);
        o->setProperty ("width", a.width);
        o->setProperty ("monoBass", a.monoBassHz);
        o->setProperty ("lookahead", a.lookaheadMs);
        o->setProperty ("clip", a.clipDb);
        o->setProperty ("release", a.releaseMs);
        o->setProperty ("normalize", normalize);
        o->setProperty ("target", targetLufs);
        o->setProperty ("ceiling", ceilingDb);
        return juce::var (o);
    }

    bool MasteringAdvancedPanel::fromVar (const juce::var& v, ms::Advanced& a, bool& normalize, double& targetLufs, double& ceilingDb)
    {
        if (! v.isObject() || ! v["formato"].toString().startsWith ("AudioMasterTool"))
            return false;
        auto num = [] (const juce::var& x, double def) { return x.isVoid() ? def : static_cast<double> (x); };
        a = ms::Advanced {};
        a.enabled = true;
        a.highPassHz = num (v["highPassHz"], 30.0);
        a.highPassOrder = static_cast<int> (num (v["highPassOrder"], 4));
        if (auto* eq = v["eq"].getArray(); eq != nullptr)
            for (int i = 0; i < std::min (4, eq->size()); ++i)
            {
                const auto& b = (*eq)[i];
                auto& e = a.eq[static_cast<size_t> (i)];
                e.enabled = static_cast<bool> (b["on"]);
                e.type = static_cast<ms::EqBand::Type> (juce::jlimit (0, 2, static_cast<int> (b["type"])));
                e.frequency = num (b["freq"], 1000.0);
                e.gainDb = num (b["gain"], 0.0);
                e.q = num (b["q"], 0.7);
            }
        a.crossoverLowHz = num (v["crossLow"], 150.0);
        a.crossoverHighHz = num (v["crossHigh"], 3000.0);
        auto comp = [&num] (const juce::var& b, ms::CompressorSettings& c)
        {
            c.enabled = static_cast<bool> (b["on"]);
            c.thresholdDb = static_cast<bool> (b["auto"]) ? std::numeric_limits<double>::quiet_NaN() : num (b["threshold"], -20.0);
            c.ratio = num (b["ratio"], 2.0);
            c.attackMs = num (b["attack"], 10.0);
            c.releaseMs = num (b["release"], 150.0);
            c.kneeDb = num (b["knee"], 6.0);
            c.makeupDb = num (b["makeup"], 0.0);
            c.autoPercentile = num (b["autoPercentile"], 0.95);
            c.autoOffsetDb = num (b["autoOffset"], 3.0);
        };
        if (auto* bands = v["bands"].getArray(); bands != nullptr)
            for (int k = 0; k < std::min (3, bands->size()); ++k)
                comp ((*bands)[k], a.bands[static_cast<size_t> (k)]);
        if (auto* widths = v["bandWidth"].getArray(); widths != nullptr)
            for (int k = 0; k < std::min (3, widths->size()); ++k)
                a.bandWidth[static_cast<size_t> (k)] = static_cast<double> ((*widths)[k]);
        comp (v["glue"], a.glue);
        a.glueSidechainHz = num (v["sidechain"], 0.0);
        a.saturationDriveDb = num (v["drive"], 0.0);
        a.saturationMix = num (v["mix"], 0.0);
        a.width = num (v["width"], 1.0);
        a.monoBassHz = num (v["monoBass"], 0.0);
        a.lookaheadMs = num (v["lookahead"], 1.5);
        a.clipDb = num (v["clip"], 0.0);
        a.releaseMs = num (v["release"], 0.0);
        normalize = v["normalize"].isVoid() ? true : static_cast<bool> (v["normalize"]);
        targetLufs = num (v["target"], -14.0);
        ceilingDb = num (v["ceiling"], -1.0);
        return true;
    }

    // =====================================================================================
    int MasteringAdvancedPanel::preferredHeight() const noexcept
    {
        return getProperties().getWithDefault ("preferredHeight", 900);
    }

    void MasteringAdvancedPanel::paint (juce::Graphics&) {}

    void MasteringAdvancedPanel::resized()
    {
        const int panelWidth = std::max (300, getWidth());
        int y = 0;
        int x = 0;
        int rowTop = 0;
        auto newLine = [&] { y = rowTop + cellHeight + gap; x = 0; rowTop = y; };
        auto place = [&] (juce::Component& c, int w)
        {
            if (x > 0 && x + w > panelWidth)
                newLine();
            c.setBounds (x, rowTop, w, cellHeight);
            x += w + gap;
        };
        auto section = [&] (int index)
        {
            if (x > 0)
                newLine();
            headers[static_cast<size_t> (index)]->setBounds (0, y, panelWidth, headerHeight);
            y += headerHeight + 2;
            rowTop = y;
            x = 0;
        };

        // Botones arriba
        {
            auto r = juce::Rectangle<int> (0, 0, panelWidth, 28);
            copyButton.setBounds (r.removeFromLeft (190));
            r.removeFromLeft (6);
            loadButton.setBounds (r.removeFromLeft (130));
            r.removeFromLeft (6);
            saveButton.setBounds (r.removeFromLeft (140));
            y = 36;
            rowTop = y;
        }

        section (0);
        place (*highPass, knobWidth);
        {
            if (x + 96 > panelWidth) newLine();
            highPassOrder.setBounds (x, rowTop + 30, 96, 24);
            x += 96 + gap * 3;
        }
        for (auto& row : eqRows)
        {
            const int w = stackWidth + 3 * (knobWidth + gap);
            if (x > 0 && x + w > panelWidth)
                newLine();
            row->setBounds (x, rowTop, stackWidth, cellHeight);
            x += stackWidth + gap;
            for (auto* k : { row->frequency, row->gain, row->q })
            {
                k->setBounds (x, rowTop, knobWidth, cellHeight);
                x += knobWidth + gap;
            }
            x += gap * 2;
        }

        section (1);
        place (*crossLow, knobWidth);
        place (*crossHigh, knobWidth);
        auto placeComp = [&] (CompRow& row)
        {
            newLine();
            const std::vector<Knob*> ks = row.width != nullptr ? std::vector<Knob*> { row.threshold, row.ratio, row.attack, row.release, row.knee, row.makeup, row.width }
                                                               : std::vector<Knob*> { row.threshold, row.ratio, row.attack, row.release, row.knee, row.makeup };
            place (row, stackWidth + 20);
            for (auto* k : ks)
                place (*k, knobWidth);
        };
        for (auto& row : bandRows)
            placeComp (*row);

        section (2);
        placeComp (*glueRow);
        place (*sidechain, knobWidth + 10);

        section (3);
        place (*drive, knobWidth);
        place (*mix, knobWidth);
        x += gap * 3;
        place (*width, knobWidth);
        place (*monoBass, knobWidth);

        section (4);
        place (*clip, knobWidth);
        place (*lookahead, knobWidth + 8);
        place (*release, knobWidth + 8);
        place (*target, knobWidth + 16);
        place (*ceiling, knobWidth + 16);
        if (x + 170 > panelWidth) newLine();
        normalizeToggle.setBounds (x, rowTop + 30, 170, 24);

        getProperties().set ("preferredHeight", rowTop + cellHeight + gap);
    }
}
