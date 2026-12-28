#include "MainComponent.h"
#include "i18n/I18n.h"

#include "modules/content/ContentComponent.h"
#include "modules/about/AboutComponent.h"
#include "support/AppLog.h"
#include "support/ErrorReportDialog.h"
#include "modules/analysis/AnalysisComponent.h"
#include "modules/mastering/MasteringComponent.h"
#include "modules/editor/EditorComponent.h"
#include "modules/tags/TagsComponent.h"
#include "modules/dj/DjComponent.h"
#include "modules/compose/ComposeComponent.h"
#include "modules/score/ScoreComponent.h"
#include "modules/practice/PracticeComponent.h"
#include "modules/separator/SeparatorComponent.h"
#include "modules/internet/InternetComponent.h"
#include "modules/converter/ConverterComponent.h"
#include "modules/drums/DrumMachineComponent.h"
#include "modules/devices/DevicesComponent.h"
#include "modules/instruments/InstrumentsComponent.h"
#include "modules/help/HelpComponent.h"
#include "modules/learn/LearnComponent.h"
#include "modules/home/HomeComponent.h"
#include "modules/metronome/MetronomeComponent.h"
#include "modules/settings/AudioSettingsComponent.h"
#include "modules/studio/StudioComponent.h"
#include "modules/tuner/TunerComponent.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

namespace amt
{
    namespace
    {
        constexpr int expandedSidebarWidth  = 224;
        constexpr int collapsedSidebarWidth = 72;
        constexpr int brandHeight = 92;
        constexpr int navHeight = 46;
        constexpr int headerHeight = 84;
        constexpr int statusHeight = 30;
        constexpr int radioGroup = 1001;

        constexpr const char* lastPageKey  = "ui.lastPage";
        constexpr const char* collapsedKey = "ui.sidebarCollapsed";
        constexpr const char* studioCollapsedKey = "ui.sidebarCollapsed.studio";
    }

    // =========================================================================
    MainComponent::Toast::Toast()
    {
        setInterceptsMouseClicks (false, false);
        setAlwaysOnTop (true);
    }

    void MainComponent::Toast::show (const juce::String& message, bool positive)
    {
        if (! isVisible())
            lines.clear();

        lines.push_back ({ message, positive });
        while (lines.size() > 4)
            lines.erase (lines.begin());

        shownAt = juce::Time::getMillisecondCounter();
        setAlpha (1.0f);
        setVisible (true);
        if (auto* parent = getParentComponent())
            parent->resized();
        repaint();
        startTimerHz (30);
    }

    int MainComponent::Toast::preferredHeight() const
    {
        return 20 + static_cast<int> (lines.size()) * 30;
    }

    void MainComponent::Toast::timerCallback()
    {
        const auto elapsed = juce::Time::getMillisecondCounter() - shownAt;
        constexpr juce::uint32 visibleMs = 4500, fadeMs = 600;

        if (elapsed >= visibleMs + fadeMs)
        {
            stopTimer();
            setVisible (false);
            return;
        }

        if (elapsed > visibleMs)
            setAlpha (1.0f - static_cast<float> (elapsed - visibleMs) / static_cast<float> (fadeMs));
    }

    void MainComponent::Toast::paint (juce::Graphics& g)
    {
        const auto bounds = getLocalBounds().toFloat().reduced (4.0f);
        ui::drawPlate (g, bounds, false, 10.0f);
        g.setColour (ui::Colours::brass);
        g.drawRoundedRectangle (bounds, 10.0f, 1.2f);

        auto area = bounds.reduced (16.0f, 10.0f);
        for (const auto& line : lines)
        {
            auto row = area.removeFromTop (30.0f);
            ui::drawLamp (g, row.removeFromLeft (16.0f).withSizeKeepingCentre (14.0f, 14.0f),
                          line.positive ? ui::Colours::good : ui::Colours::warning, 1.0f);
            row.removeFromLeft (10.0f);
            g.setColour (ui::Colours::text);
            g.setFont (ui::makeFont (14.5f));
            g.drawFittedText (line.text, row.toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
        }
    }

    // =========================================================================
    MainComponent::MainComponent (AudioEngine& audioEngine, DeviceHub& deviceHub, library::LibraryManager& lib,
                                  juce::PropertiesFile& settingsFile, const juce::String& startupError)
        : engine (audioEngine),
          devices (deviceHub),
          libraryManager (lib),
          settings (settingsFile)
    {
        statusLabel.setFont (ui::makeFont (13.0f));
        statusLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        statusLabel.setMinimumHorizontalScale (0.7f);
        addAndMakeVisible (statusLabel);

        // --- Herramientas (solo las terminadas) ---------------------------------
        struct Tool
        {
            const char* id;
            const char* title;
            const char* subtitle;
            const char* description;
            ui::Icon icon;
        };

        const Tool tools[] = {
            { "studio", "Estudio", "Graba por pistas con metrónomo y pedalera de efectos",
              "Graba guitarra, voz, teclado o cualquier entrada encima de lo ya grabado, con efectos de pedal y metrónomo que no se graba.",
              ui::Icon::studio },
            { "drums", "Caja de ritmos", "Patrones, compases irregulares, swing y canciones",
              "Programa ritmos en cualquier compás, con kit incluido o baterías de la biblioteca, y tócalos junto al estudio.",
              ui::Icon::drum },
            { "score", "Partituras", "Pentagrama, tablatura, batería y cifrado",
              "Escribe o importa partituras, tócalas con los instrumentos que elijas y expórtalas a PDF, MusicXML, MIDI o audio.",
              ui::Icon::score },
            { "practice", "Práctica", "Cambia el tempo y el tono de una canción",
              "Ralentiza un solo sin cambiar el tono, súbelo o bájalo de tono y repite un tramo A-B hasta sacarlo.",
              ui::Icon::practice },
            { "analysis", "Analizar", "Tempo, compás, tonalidad, acordes y sonoridad",
              "Saca los acordes, el tempo y la tonalidad de una canción, escúchala con los acordes en pantalla y llévalos a una partitura.",
              ui::Icon::analysis },
            { "mastering", "Masterizar", "Volumen final, tono y dinámica, con comparación A/B",
              "Deja tu mezcla lista para publicar: estilo, sonoridad final, ecualización, multibanda, igualar a una canción de referencia y lotes.",
              ui::Icon::mastering },
            { "compose", "Composición", "Progresiones, círculo de quintas, acordes y escalas",
              "Busca acordes que suenen bien juntos, mira cómo se tocan en guitarra y piano, y lleva la progresión al estudio o a partitura.",
              ui::Icon::compose },
            { "editor", "Editor de audio", "Corta, pega, efectos, tempo, tono y quita ruido",
              "Edita un archivo suelto: recorta, corta y pega, fundidos, volumen, tempo, tono, efectos, normalizar, quitar ruido y lotes, con deshacer.",
              ui::Icon::editor },
            { "dj", "Mesa de DJ", "Platos con scratch, mezcla automática y grabación de la sesión",
              "Mezcla como un DJ: platos con scratch, SYNC, bucles, efectos y florituras al tempo, mezcla automática en compás o Auto DJ, y graba tu sesión con su lista de temas.",
              ui::Icon::dj },
            { "tags", "Etiquetas", "Título, artista, álbum, carátula... de tus canciones",
              "Pon o corrige el título, el artista, el álbum, el número de pista y la carátula de MP3, FLAC, M4A, Ogg y WAV, de uno en uno o muchos a la vez.",
              ui::Icon::tag },
            { "separator", "Separar pistas", "Voz, batería, bajo y resto, con IA",
              "Separa una canción en voz, batería, bajo y el resto para quitar la voz, practicar sin un instrumento o remezclar.",
              ui::Icon::stems },
            { "internet", "Descargas", "Audio y vídeo de webs, y el audio de tus vídeos",
              "Baja el audio o el vídeo de una página de internet y sepáralo, o saca el audio de un vídeo de tu equipo.",
              ui::Icon::globe },
            { "instruments", "Instrumentos", "Toca bibliotecas SFZ, SoundFont y plugins VST3",
              "Carga instrumentos de tu biblioteca y tócalos con tu teclado MIDI, el ratón o el teclado del ordenador.",
              ui::Icon::piano },
            { "content", "Biblioteca", "Instrumentos y plugins gratuitos para descargar",
              "Pianos, guitarras, bajos, baterías, cuerdas, vientos y plugins, con su licencia marcada para saber qué puedes publicar.",
              ui::Icon::library },
            { "metronome", "Metrónomo", "Tempo, compás, acentos y subdivisiones",
              "De 20 a 300 BPM, compases de 1 a 16 tiempos, subdivisiones, acentos por tiempo y tap tempo.",
              ui::Icon::metronome },
            { "tuner", "Afinador", "Cromático y por instrumento",
              "Guitarra, bajo, ukelele, violín y más. La4 ajustable y notación C D E o Do Re Mi.",
              ui::Icon::tuner },
            { "converter", "Conversor", "Audio y vídeo a cualquier formato, por lotes",
              "WAV, FLAC, MP3, AAC, Ogg, Opus, ALAC, AIFF y RAW. Arrastra archivos o carpetas enteras.",
              ui::Icon::converter },
            { "devices", "Dispositivos", "Teclados MIDI e instrumentos conectados al PC",
              "Detecta teclados MIDI (USB, Bluetooth) y muestra en qué entrada está cada instrumento.",
              ui::Icon::plug },
            { "audio", "Ajustes", "Idioma, tarjeta de sonido, canales y latencia",
              "Elige el idioma del programa (español o inglés), la tarjeta de sonido, las entradas y salidas y el tamaño de búfer.",
              ui::Icon::gear },
            { "about", "Acerca de", "Versión, actualizaciones y licencias",
              "Comprueba si hay una versión nueva e instálala sin perder tus ajustes ni proyectos.",
              ui::Icon::refresh },
            { "learn", "Aprender", "Curso de autoproducción: de la idea a publicar",
              "Aprende a producirte tú: fundamentos del sonido, grabar, editar, mezclar, masterizar y publicar, con prácticas en cada herramienta.",
              ui::Icon::learn },
            { "help", "Ayuda", "Cómo se usa cada herramienta, atajos y soluciones",
              "Guía detallada con buscador. Además, mantén Alt sobre cualquier cosa para ver qué hace (F1 la deja fija).",
              ui::Icon::help },
        };

        downloadManager = std::make_unique<library::DownloadManager> (libraryManager);

        std::vector<modules::HomeComponent::Entry> entries;
        for (const auto& t : tools)
            entries.push_back ({ t.id, ui::utf8 (t.title), ui::utf8 (t.description), t.icon });

        auto home = std::make_unique<modules::HomeComponent> (std::move (entries));
        home->onOpen = [this] (const juce::String& id) { showModule (indexOf (id)); };
        addModule ("home", ui::utf8 ("Inicio"), {}, ui::Icon::home, std::move (home));

        for (const auto& t : tools)
        {
            std::unique_ptr<juce::Component> content;
            const juce::String id (t.id);

            if (id == "studio")
            {
                auto studioComponent = std::make_unique<modules::StudioComponent> (engine, libraryManager, settings);
                studioComponent->setDownloadManager (downloadManager.get());
                studioComponent->onHelp = [this] { showHelp(); };
                studioComponent->onShowDownloads = [this] { showModule (indexOf ("content")); };
                content = std::move (studioComponent);
                studioPage = content.get();
            }
            else if (id == "drums")
            {
                content = std::make_unique<modules::DrumMachineComponent> (engine, libraryManager, settings);
                drumsPage = content.get();
            }
            else if (id == "score")
            {
                content = std::make_unique<modules::ScoreComponent> (engine, devices, libraryManager, settings);
                scorePage = content.get();
            }
            else if (id == "practice")
            {
                content = std::make_unique<modules::PracticeComponent> (engine, settings);
                practicePage = content.get();
            }
            else if (id == "analysis")
            {
                auto analysisComponent = std::make_unique<modules::AnalysisComponent> (engine, settings);
                analysisComponent->onPractice = [this] (const juce::File& file)
                {
                    if (auto* practice = dynamic_cast<modules::PracticeComponent*> (practicePage))
                    {
                        practice->load (file);
                        showModule (indexOf ("practice"));
                    }
                };
                analysisComponent->onScore = [this] (score::Score generated)
                {
                    if (auto* scorePageComponent = dynamic_cast<modules::ScoreComponent*> (scorePage))
                    {
                        showModule (indexOf ("score"));
                        scorePageComponent->openScore (std::move (generated));
                    }
                };
                analysisPage = analysisComponent.get();
                content = std::move (analysisComponent);
            }
            else if (id == "mastering")
            {
                content = std::make_unique<modules::MasteringComponent> (engine, settings);
                masteringPage = content.get();
            }
            else if (id == "compose")
            {
                auto compose = std::make_unique<modules::ComposeComponent> (engine, settings);
                compose->onScore = [this] (score::Score generated)
                {
                    if (auto* scorePageComponent = dynamic_cast<modules::ScoreComponent*> (scorePage))
                    {
                        showModule (indexOf ("score"));
                        scorePageComponent->openScore (std::move (generated));
                    }
                };
                compose->onShowStudio = [this] { showModule (indexOf ("studio")); };
                composePage = compose.get();
                content = std::move (compose);
            }
            else if (id == "editor")
            {
                content = std::make_unique<modules::EditorComponent> (engine, libraryManager, settings);
                editorPage = content.get();
            }
            else if (id == "dj")
            {
                content = std::make_unique<modules::DjComponent> (engine, devices, settings);
                djPage = content.get();
            }
            else if (id == "tags")
            {
                content = std::make_unique<modules::TagsComponent> (settings);
                tagsPage = content.get();
            }
            else if (id == "separator")
            {
                auto separator = std::make_unique<modules::SeparatorComponent> (engine, settings);
                separator->onPractice = [this] (std::unique_ptr<practice::Track> track)
                {
                    if (auto* practice = dynamic_cast<modules::PracticeComponent*> (practicePage))
                    {
                        practice->setTrack (std::move (track));
                        showModule (indexOf ("practice"));
                    }
                };
                separator->onTranscribe = [this] (const juce::File& file, int stem)
                {
                    if (auto* scorePageComponent = dynamic_cast<modules::ScoreComponent*> (scorePage))
                    {
                        const auto instrument = stem == separation::bass   ? transcription::Instrument::bass
                                              : stem == separation::vocals ? transcription::Instrument::voice
                                              : stem == separation::guitar ? transcription::Instrument::guitar
                                                                           : transcription::Instrument::piano;
                        showModule (indexOf ("score"));
                        scorePageComponent->transcribeFile (file, instrument);
                    }
                };
                separator->onTranscribeStems = [this] (const juce::String& song, const juce::Array<juce::File>& files, const juce::Array<int>& stems, int totalStems)
                {
                    if (auto* scorePageComponent = dynamic_cast<modules::ScoreComponent*> (scorePage))
                    {
                        std::vector<modules::ScoreComponent::StemFile> list;
                        for (int i = 0; i < files.size() && i < stems.size(); ++i)
                        {
                            const int stem = stems[i];
                            modules::ScoreComponent::StemFile f;
                            f.file = files[i];
                            f.name = ui::utf8 (separation::stemName (stem, totalStems));
                            f.drums = stem == separation::drums;
                            f.instrument = stem == separation::bass   ? transcription::Instrument::bass
                                         : stem == separation::vocals ? transcription::Instrument::voice
                                         : stem == separation::guitar ? transcription::Instrument::guitar
                                                                      : transcription::Instrument::piano;
                            list.push_back (std::move (f));
                        }
                        showModule (indexOf ("score"));
                        scorePageComponent->transcribeStems (song, std::move (list));
                    }
                };
                separatorPage = separator.get();
                content = std::move (separator);
            }
            else if (id == "internet")
            {
                auto internet = std::make_unique<modules::InternetComponent> (settings);
                internet->onPractice = [this] (const juce::File& file)
                {
                    if (auto* practice = dynamic_cast<modules::PracticeComponent*> (practicePage))
                    {
                        practice->load (file);
                        showModule (indexOf ("practice"));
                    }
                };
                internet->onSeparate = [this] (const juce::File& file)
                {
                    if (auto* separator = dynamic_cast<modules::SeparatorComponent*> (separatorPage))
                    {
                        separator->setSource (file);
                        showModule (indexOf ("separator"));
                    }
                };
                content = std::move (internet);
            }
            else if (id == "about")
            {
                auto about = std::make_unique<modules::AboutComponent> (settings);
                about->onUpdateAvailable = [this] (const juce::String& message) { toast.show (message, true); };
                about->onReportError = [this] { support::ErrorReportDialog::show (engine, false); };
                aboutPage = about.get();
                content = std::move (about);
            }
            else if (id == "learn")
            {
                auto learn = std::make_unique<modules::LearnComponent> (settings);
                learn->onOpenTool = [this] (const juce::String& tool) { showModule (indexOf (tool)); };
                learn->onOpenHelp = [this] (const juce::String& topic) { showHelp (topic); };
                content = std::move (learn);
            }
            else if (id == "help")
            {
                content = std::make_unique<modules::HelpComponent>();
                helpPage = content.get();
            }
            else if (id == "content")   content = std::make_unique<modules::ContentComponent> (*downloadManager);
            else if (id == "instruments")
            {
                content = std::make_unique<modules::InstrumentsComponent> (engine, devices, libraryManager, settings);
                instrumentsPage = content.get();
            }
            else if (id == "devices")   content = std::make_unique<modules::DevicesComponent> (engine, devices,
                                                                                               [this] { showModule (indexOf ("audio")); });
            else if (id == "metronome") content = std::make_unique<modules::MetronomeComponent> (engine, settings);
            else if (id == "tuner")     content = std::make_unique<modules::TunerComponent> (engine, settings);
            else if (id == "converter") content = std::make_unique<modules::ConverterComponent> (settings);
            else if (id == "audio")     content = std::make_unique<modules::AudioSettingsComponent> (engine, settings);

            jassert (content != nullptr);
            addModule (id, ui::utf8 (t.title), ui::utf8 (t.subtitle), t.icon, std::move (content));
        }

        // --- Ayuda: cada página y cada botón de la barra explican qué hacen ---------
        for (auto& m : modules)
        {
            const int topicIndex = modules::helpTopicIndex (topicFor (m.id));
            const auto* topic = topicIndex >= 0 ? &modules::helpTopics()[static_cast<size_t> (topicIndex)] : nullptr;
            const auto topicTitle = topic != nullptr ? juce::String::fromUTF8 (topic->title.c_str()) : topicFor (m.id);
            juce::String pageHelp = m.title;
            if (topic != nullptr)
                pageHelp << "\n" << juce::String::fromUTF8 (help::summary (*topic).c_str());
            if (m.id != "help")
                pageHelp << ui::utf8 ("\nMás detalles: botón Ayuda de arriba a la derecha (tema «") << topicTitle << ui::utf8 ("»).");
            ui::setHelp (*m.content, pageHelp);

            juce::String navHelp = m.title;
            for (const auto& t : tools)
                if (m.id == t.id)
                    navHelp << "\n" << ui::utf8 (t.description);
            if (m.id == "home")
                navHelp << ui::utf8 ("\nUna tarjeta por herramienta: haz clic en la que quieras usar.");
            ui::setHelp (*m.nav, navHelp);
        }

        helpButton.setWantsKeyboardFocus (false);
        helpButton.onClick = [this] { showHelp(); };
        ui::setHelp (helpButton, ui::utf8 ("Ayuda de esta página\nAbre la guía en el tema de la herramienta que estás usando. "
                                           "Truco: mantén Alt y pasa el ratón por cualquier botón para saber qué hace."));
        addChildComponent (helpButton);

        helpHint.setFont (ui::makeFont (12.5f));
        helpHint.setJustificationType (juce::Justification::centredRight);
        helpHint.setMinimumHorizontalScale (0.7f);
        addAndMakeVisible (helpHint);
        helpBubble.onStickyChanged = [this] (bool) { updateHelpHint(); };
        updateHelpHint();

        addChildComponent (toast);
        devices.onDeviceEvent = [this] (const juce::String& message, bool connected) { toast.show (message, connected); };

        collapseButton.setWantsKeyboardFocus (false);
        collapseButton.onClick = [this] { setSidebarCollapsed (! sidebarCollapsed); };
        addAndMakeVisible (collapseButton);
        navViewport.setViewedComponent (&navContent, false);
        navViewport.setScrollBarsShown (true, false);
        navViewport.setScrollBarThickness (6);
        addAndMakeVisible (navViewport);

        setSidebarCollapsed (settings.getBoolValue (collapsedKey, false));

        // Reproductor pequeño: lo que se queda sonando al cambiar de página
        {
            using Source = ui::MiniPlayer::Source;
            auto trackName = [] (practice::PracticePlayer& p) -> juce::String
            {
                const auto* t = p.getTrack();
                return t != nullptr ? t->name : juce::String();
            };
            auto addPlayer = [this, trackName] (const char* id, const char* label, practice::PracticePlayer& p)
            {
                miniPlayer.addSource (Source { id, ui::utf8 (label), [&p] { return p.isPlaying(); }, [&p, trackName] { return trackName (p); },
                                               [&p] { p.pause(); }, [&p] { p.play(); }, [&p] { p.pause(); p.seek (0.0); }, {} });
            };
            addPlayer ("practice", "Práctica", engine.getPracticePlayer());
            addPlayer ("analysis", "Analizar", engine.getAnalysisPlayer());
            auto& editorPlayer = engine.getEditorPlayer();
            miniPlayer.addSource (Source { "editor", ui::utf8 ("Editor de audio"), [&editorPlayer] { return editorPlayer.isPlaying(); },
                                           [this]
                                           {
                                               auto* e = dynamic_cast<modules::EditorComponent*> (editorPage);
                                               return e != nullptr ? e->getFile().getFileName() : juce::String();
                                           },
                                           [&editorPlayer] { editorPlayer.pause(); }, [&editorPlayer] { editorPlayer.play(); },
                                           [&editorPlayer] { editorPlayer.pause(); }, {} });
            auto& mastering = engine.getMasteringPlayer();
            miniPlayer.addSource (Source { "mastering", ui::utf8 ("Masterizar"), [&mastering] { return mastering.isPlaying(); },
                                           [&mastering] { return mastering.isListeningProcessed() ? ui::utf8 ("masterizada") : ui::utf8 ("original"); },
                                           [&mastering] { mastering.pause(); }, [&mastering] { mastering.play(); }, [&mastering] { mastering.pause(); }, {} });
            auto& studioMastering = engine.getStudioMasteringPlayer();
            miniPlayer.addSource (Source { "studio", ui::utf8 ("Masterizar"), [&studioMastering] { return studioMastering.isPlaying(); },
                                           [&studioMastering] { return studioMastering.isListeningProcessed() ? ui::utf8 ("masterizada") : ui::utf8 ("original"); },
                                           [&studioMastering] { studioMastering.pause(); }, [&studioMastering] { studioMastering.play(); }, [&studioMastering] { studioMastering.pause(); }, {} });
            auto& studio = engine.getStudio();
            miniPlayer.addSource (Source { "studio", ui::utf8 ("Estudio"), [&studio] { return studio.isPlaying(); },
                                           [&studio] { return studio.hasProject() ? studio.getProjectName() : juce::String(); },
                                           [&studio]
                                           {
                                               const auto at = studio.getPosition();
                                               studio.stop();
                                               studio.locate (at);
                                           },
                                           [&studio] { studio.play(); }, [&studio] { studio.stop(); },
                                           [&studio] { return studio.isRecording(); } });
            auto& drums = engine.getDrums();
            miniPlayer.addSource (Source { "drums", ui::utf8 ("Caja de ritmos"), [&drums] { return drums.isPlaying(); }, {},
                                           [&drums] { drums.stop(); }, [&drums] { drums.play(); }, [&drums] { drums.stop(); }, {} });
            auto& score = engine.getScorePlayer();
            auto scoreTick = std::make_shared<int> (0);
            miniPlayer.addSource (Source { "score", ui::utf8 ("Partituras"), [&score] { return score.isPlaying(); }, {},
                                           [&score, scoreTick] { *scoreTick = std::max (0, score.getPlayTick()); score.stop(); },
                                           [&score, scoreTick] { score.play (*scoreTick, false, 0, 0); }, [&score] { score.stop(); },
                                           [&score] { return score.isRecording(); } });
            auto& metronome = engine.getMetronome();
            miniPlayer.addSource (Source { "metronome", ui::utf8 ("Metrónomo"), [&metronome] { return metronome.isRunning(); }, {},
                                           [&metronome] { metronome.stop(); }, [&metronome] { metronome.start(); }, [&metronome] { metronome.stop(); }, {} });
            auto& dj = engine.getDj();
            auto djPaused = std::make_shared<std::array<bool, 2>> ();
            miniPlayer.addSource (Source { "dj", ui::utf8 ("Mesa de DJ"),
                                           [&dj] { return dj.player (0).isPlaying() || dj.player (1).isPlaying(); },
                                           [&dj]
                                           {
                                               juce::StringArray names;
                                               for (int d = 0; d < 2; ++d)
                                                   if (const auto* t = dj.player (d).getTrack(); t != nullptr && dj.player (d).isPlaying())
                                                       names.add (t->name);
                                               return names.joinIntoString (" + ") + (dj.isRecording() ? ui::utf8 (" (grabando la sesión)") : juce::String());
                                           },
                                           [&dj, djPaused]
                                           {
                                               for (int d = 0; d < 2; ++d)
                                               {
                                                   (*djPaused)[static_cast<size_t> (d)] = dj.player (d).isPlaying();
                                                   dj.player (d).pause();
                                               }
                                           },
                                           [&dj, djPaused]
                                           {
                                               for (int d = 0; d < 2; ++d)
                                                   if ((*djPaused)[static_cast<size_t> (d)])
                                                       dj.player (d).play();
                                           },
                                           [&dj] { dj.player (0).pause(); dj.player (1).pause(); },
                                           {} });
            miniPlayer.onGoTo = [this] (const juce::String& id) { showModule (indexOf (id)); };
            addChildComponent (miniPlayer);
        }

        // Si el audio no pudo abrirse, se abre directamente la página de ajustes.
        const int start = startupError.isNotEmpty() ? indexOf ("audio")
                                                    : juce::jmax (0, indexOf (settings.getValue (lastPageKey, "home")));
        showModule (start);

        setSize (1180, 760);

        if (auto* about = dynamic_cast<modules::AboutComponent*> (aboutPage))
            about->autoCheck();

        timerCallback();
        startTimerHz (5);
    }

    MainComponent::~MainComponent()
    {
        stopTimer();
        devices.onDeviceEvent = nullptr;
        if (auto* studio = dynamic_cast<modules::StudioComponent*> (studioPage))
            studio->saveOnExit();
        if (auto* drumMachine = dynamic_cast<modules::DrumMachineComponent*> (drumsPage))
            drumMachine->saveOnExit();
        if (auto* scores = dynamic_cast<modules::ScoreComponent*> (scorePage))
            scores->saveOnExit();
        if (auto* practice = dynamic_cast<modules::PracticeComponent*> (practicePage))
            practice->saveOnExit();
        if (auto* analysisComponent = dynamic_cast<modules::AnalysisComponent*> (analysisPage))
            analysisComponent->saveOnExit();
        if (auto* masteringComponent = dynamic_cast<modules::MasteringComponent*> (masteringPage))
            masteringComponent->saveOnExit();
        if (auto* composeComponent = dynamic_cast<modules::ComposeComponent*> (composePage))
            composeComponent->saveOnExit();
        // Los módulos se destruyen antes que el motor (que es propiedad de la aplicación).
        modules.clear();
        studioPage = nullptr;
        drumsPage = nullptr;
        scorePage = nullptr;
        practicePage = nullptr;
        separatorPage = nullptr;
        analysisPage = nullptr;
        masteringPage = nullptr;
        editorPage = nullptr;
        composePage = nullptr;
        downloadManager.reset();
    }

    void MainComponent::addModule (const juce::String& id, const juce::String& title, const juce::String& subtitle,
                                   ui::Icon icon, std::unique_ptr<juce::Component> content)
    {
        Module m;
        m.id = id;
        m.title = title;
        m.subtitle = subtitle;
        m.icon = icon;
        m.nav = std::make_unique<ui::NavButton> (title, icon);
        m.nav->setRadioGroupId (radioGroup);

        const int index = static_cast<int> (modules.size());
        m.nav->onClick = [this, index] { showModule (index); };

        m.content = std::move (content);
        navContent.addAndMakeVisible (*m.nav);
        addChildComponent (*m.content);

        modules.push_back (std::move (m));
    }

    bool MainComponent::hasUnsavedWork() const
    {
        if (auto* editor = dynamic_cast<modules::EditorComponent*> (editorPage); editor != nullptr && editor->hasUnsavedChanges())
            return true;
        if (auto* tagsEditor = dynamic_cast<modules::TagsComponent*> (tagsPage); tagsEditor != nullptr && tagsEditor->hasUnsavedChanges())
            return true;
        if (auto* instruments = dynamic_cast<modules::InstrumentsComponent*> (instrumentsPage); instruments != nullptr && instruments->hasUnsavedKeys())
            return true;
        return false;
    }

    juce::String MainComponent::topicFor (const juce::String& moduleId)
    {
        static const std::pair<const char*, const char*> map[] {
            { "home", "Primeros pasos" },         { "studio", "Estudio" },
            { "drums", "Caja de ritmos" },        { "score", "Partituras" },
            { "practice", "Práctica" },           { "separator", "Separar pistas" },
            { "analysis", "Analizar" },           { "mastering", "Masterizar" },
            { "editor", "Editor de audio" },      { "compose", "Composición" },
            { "tags", "Etiquetas" },              { "dj", "Mesa de DJ" },
            { "internet", "Descargas" },          { "instruments", "Instrumentos" },
            { "content", "Biblioteca descargable" }, { "metronome", "Metrónomo" },
            { "tuner", "Afinador" },              { "converter", "Conversor" },
            { "devices", "Dispositivos" },        { "audio", "Ajustes" },
            { "about", "Actualizaciones" },       { "help", "Ayuda con Alt y F1" },
            { "learn", "Aprender" },
        };
        for (const auto& [id, topic] : map)
            if (moduleId == id)
                return ui::utf8 (topic);
        return ui::utf8 ("Primeros pasos");
    }

    void MainComponent::showHelp (const juce::String& topic)
    {
        const auto title = topic.isNotEmpty() ? topic
                         : topicFor (current >= 0 ? modules[static_cast<size_t> (current)].id : juce::String ("home"));
        showModule (indexOf ("help"));
        if (auto* page = dynamic_cast<modules::HelpComponent*> (helpPage))
            page->openTopic (title);
    }

    juce::Component* MainComponent::getPage (const juce::String& id) const
    {
        const int i = indexOf (id);
        return i >= 0 ? modules[static_cast<size_t> (i)].content.get() : nullptr;
    }

    void MainComponent::updateHelpHint()
    {
        if (helpBubble.isSticky())
        {
            helpHint.setText (ui::utf8 ("Ayuda fija activada · F1 o Esc para quitarla"), juce::dontSendNotification);
            helpHint.setColour (juce::Label::textColourId, ui::Colours::amber);
        }
        else
        {
            helpHint.setText (ui::utf8 ("Alt + ratón: qué hace cada cosa · F1: ayuda fija"), juce::dontSendNotification);
            helpHint.setColour (juce::Label::textColourId, ui::Colours::textDim);
        }
    }

    int MainComponent::indexOf (const juce::String& id) const
    {
        for (size_t i = 0; i < modules.size(); ++i)
            if (modules[i].id == id)
                return static_cast<int> (i);
        return -1;
    }

    void MainComponent::showModule (int index)
    {
        if (index < 0 || index >= static_cast<int> (modules.size()))
            return;

        for (size_t i = 0; i < modules.size(); ++i)
            modules[i].content->setVisible (static_cast<int> (i) == index);

        if (current != index)
            support::AppLog::write (juce::String::fromUTF8 ("Página: ") + modules[static_cast<size_t> (index)].id);
        current = index;
        modules[static_cast<size_t> (index)].nav->setToggleState (true, juce::dontSendNotification);
        settings.setValue (lastPageKey, modules[static_cast<size_t> (index)].id);
        miniPlayer.setCurrentModule (modules[static_cast<size_t> (index)].id);
        if (const bool collapsed = isStudioPage() ? settings.getBoolValue (studioCollapsedKey, true) : settings.getBoolValue (collapsedKey, false); collapsed != sidebarCollapsed)
            setSidebarCollapsed (collapsed, false);
        resized();
        repaint();
    }

    void MainComponent::setSidebarCollapsed (bool collapsed, bool remember)
    {
        sidebarCollapsed = collapsed;
        if (remember)
            settings.setValue (isStudioPage() ? studioCollapsedKey : collapsedKey, collapsed);

        for (auto& m : modules)
            m.nav->setCollapsed (collapsed);

        collapseButton.setIcon (collapsed ? ui::Icon::chevronRight : ui::Icon::chevronLeft);
        collapseButton.setButtonText (collapsed ? juce::String() : juce::String::fromUTF8 (amt::i18n::tr ("Plegar")));
        collapseButton.setTooltip (collapsed ? ui::utf8 ("Mostrar los nombres") : ui::utf8 ("Dejar solo los iconos"));

        resized();
        repaint();
    }

    int MainComponent::sidebarWidth() const noexcept
    {
        return sidebarCollapsed ? collapsedSidebarWidth : expandedSidebarWidth;
    }

    juce::Rectangle<int> MainComponent::headerArea() const
    {
        auto area = getLocalBounds().withTrimmedLeft (sidebarWidth()).withTrimmedBottom (statusHeight);
        const bool showHeader = current >= 0 && modules[static_cast<size_t> (current)].id != "home" && ! isStudioPage();
        return showHeader ? area.removeFromTop (headerHeight) : juce::Rectangle<int>();
    }

    juce::Rectangle<int> MainComponent::statusArea() const
    {
        return getLocalBounds().withTrimmedLeft (sidebarWidth()).removeFromBottom (statusHeight);
    }

    void MainComponent::timerCallback()
    {
        if (miniPlayer.update())
            resized();
        auto& dm = engine.getDeviceManager();
        juce::String text;

        if (auto* device = dm.getCurrentAudioDevice())
        {
            const double sr = device->getCurrentSampleRate();
            const int buffer = device->getCurrentBufferSizeSamples();
            const double latencyMs = sr > 0.0 ? 1000.0 * (buffer + device->getOutputLatencyInSamples()) / sr : 0.0;

            const auto sep = ui::utf8 ("   ·   ");
            text << dm.getCurrentAudioDeviceType() << sep << device->getName()
                 << sep << juce::String (sr / 1000.0, 1).replaceCharacter ('.', ',') << " kHz"
                 << sep << juce::String (buffer) << juce::String::fromUTF8 (amt::i18n::tr (" muestras (")) << juce::String (latencyMs, 1).replaceCharacter ('.', ',') << " ms)"
                 << sep << "CPU " << juce::String (dm.getCpuUsage() * 100.0, 1).replaceCharacter ('.', ',') << " %";

            int midiInputs = 0;
            for (const auto& d : devices.getMidiInputs())
                midiInputs += d.enabled ? 1 : 0;
            text << sep << juce::String::fromUTF8 (amt::i18n::tr ("MIDI: ")) << midiInputs << (midiInputs == 1 ? juce::String::fromUTF8 (amt::i18n::tr (" dispositivo")) : juce::String::fromUTF8 (amt::i18n::tr (" dispositivos")));

            // Cortes del audio (el búfer se quedó corto) y salida recortada por pasar de 0 dB
            const int xruns = device->getXRunCount();
            if (xruns > 0)
                text << sep << ui::utf8 ("Cortes: ") << xruns << ui::utf8 (" (sube el tamaño del búfer)");
            if (engine.consumeOutputClips() > 0)
                clipHoldTicks = 12;
            const bool clipping = clipHoldTicks > 0;
            if (clipping)
            {
                --clipHoldTicks;
                text << sep << ui::utf8 ("¡SATURA! La salida pasa de 0 dB: baja el volumen");
            }
            statusLabel.setColour (juce::Label::textColourId, clipping ? ui::Colours::bad : ui::Colours::textDim);
            audioOk = true;
        }
        else
        {
            text = juce::String::fromUTF8 (amt::i18n::tr ("Sin dispositivo de audio. Ve a \"Ajustes\" para elegir uno."));
            statusLabel.setColour (juce::Label::textColourId, ui::Colours::warning);
            audioOk = false;
        }

        statusLabel.setText (text, juce::dontSendNotification);
        repaint (statusArea().removeFromLeft (40));
    }

    void MainComponent::paint (juce::Graphics& g)
    {
        const auto bounds = getLocalBounds().toFloat();
        ui::drawPageBackground (g, bounds);

        // --- Barra lateral --------------------------------------------------
        const auto side = bounds.withWidth (static_cast<float> (sidebarWidth()));
        g.setGradientFill (juce::ColourGradient (ui::Colours::sidebar.brighter (0.05f), side.getX(), side.getY(),
                                                 ui::Colours::sidebar, side.getX(), side.getBottom(), false));
        g.fillRect (side);
        g.setColour (ui::Colours::brass.withAlpha (0.035f));
        g.fillPath (ui::makeGearPath ({ side.getX() + 10.0f, side.getBottom() - 40.0f }, 110.0f, 14, 0.12f, 0.5f));

        // Canto de latón
        {
            juce::ColourGradient edge (ui::Colours::brass.withAlpha (0.05f), side.getRight(), side.getY(),
                                       ui::Colours::brass.withAlpha (0.05f), side.getRight(), side.getBottom(), false);
            edge.addColour (0.3, ui::Colours::brass.withAlpha (0.6f));
            edge.addColour (0.7, ui::Colours::brass.withAlpha (0.6f));
            g.setGradientFill (edge);
            g.fillRect (side.getRight() - 1.0f, side.getY(), 1.0f, side.getHeight());
        }

        // Marca
        auto brand = side.withHeight (static_cast<float> (brandHeight)).reduced (14.0f, 18.0f);
        const auto emblem = brand.removeFromLeft (40.0f).withSizeKeepingCentre (40.0f, 40.0f);
        {
            auto gear = ui::makeGearPath (emblem.getCentre(), 19.0f, 10, 0.2f, 0.42f);
            juce::DropShadow (ui::Colours::amber.withAlpha (0.25f), 10, {}).drawForPath (g, gear);
            g.setGradientFill (ui::brassGradient (emblem));
            g.fillPath (gear);
            ui::drawLamp (g, emblem.withSizeKeepingCentre (14.0f, 14.0f), ui::Colours::amber, audioOk ? 1.0f : 0.25f);
        }

        if (! sidebarCollapsed)
        {
            brand.removeFromLeft (10.0f);
            ui::drawBrassText (g, "AudioMaster", brand.removeFromTop (30.0f), ui::titleFont (19.0f),
                               juce::Justification::bottomLeft);
            g.setColour (ui::Colours::textDim);
            g.setFont (ui::makeFont (12.0f, true).withExtraKerningFactor (0.2f));
            g.drawText ("TOOL  v" JUCE_APPLICATION_VERSION_STRING, brand, juce::Justification::topLeft);
        }

        // --- Cabecera de la página ----------------------------------------
        if (const auto header = headerArea(); ! header.isEmpty())
        {
            const auto& m = modules[static_cast<size_t> (current)];
            auto area = header.toFloat().reduced (32.0f, 0.0f);
            area.removeFromTop (16.0f);

            auto titleRow = area.removeFromTop (40.0f);
            ui::drawBrassText (g, m.title, titleRow, ui::titleFont (30.0f), juce::Justification::centredLeft);

            g.setColour (ui::Colours::textDim);
            g.setFont (ui::makeFont (14.5f));
            g.drawText (m.subtitle, area.removeFromTop (20.0f), juce::Justification::centredLeft);

            const float y = static_cast<float> (header.getBottom()) - 2.0f;
            g.setGradientFill (juce::ColourGradient (ui::Colours::brass.withAlpha (0.7f), area.getX(), y,
                                                     ui::Colours::brass.withAlpha (0.0f), area.getRight(), y, false));
            g.fillRect (area.getX(), y, area.getWidth(), 1.2f);
            ui::drawRivet (g, { area.getX(), y + 0.6f }, 2.6f);
        }

        // --- Barra de estado ----------------------------------------------
        const auto status = statusArea().toFloat();
        g.setColour (ui::Colours::sidebar.withAlpha (0.85f));
        g.fillRect (status);
        g.setColour (ui::Colours::brassDark.withAlpha (0.6f));
        g.fillRect (status.getX(), status.getY(), status.getWidth(), 1.0f);
        ui::drawLamp (g, juce::Rectangle<float> (13.0f, 13.0f).withCentre ({ status.getX() + 22.0f, status.getCentreY() }),
                      audioOk ? ui::Colours::good : ui::Colours::warning, 1.0f);
    }

    void MainComponent::resized()
    {
        auto area = getLocalBounds();

        auto side = area.removeFromLeft (sidebarWidth());
        side.removeFromTop (brandHeight);
        auto collapseArea = side.removeFromBottom (54).reduced (12, 9);
        collapseButton.setBounds (collapseArea);

        side.removeFromTop (6);
        // Con muchos módulos o poca altura, las filas se encogen (hasta 24 px); si aun así no caben
        // (pantallas de portátil con la ventana pequeña), la lista se desplaza con la rueda
        const int count = std::max (1, static_cast<int> (modules.size()));
        const int gap = 4;
        const int rowHeight = juce::jlimit (24, navHeight, (side.getHeight() - gap * count) / count);
        const int rowGap = rowHeight < navHeight ? juce::jlimit (0, gap, (side.getHeight() - rowHeight * count) / count) : gap;
        const int contentHeight = count * (rowHeight + rowGap);
        const bool scrolls = contentHeight > side.getHeight();
        navViewport.setBounds (side);
        navContent.setSize (side.getWidth() - (scrolls ? navViewport.getScrollBarThickness() : 0), contentHeight);
        auto rows = navContent.getLocalBounds();
        for (auto& m : modules)
        {
            m.nav->setBounds (rows.removeFromTop (rowHeight).reduced (6, 0));
            rows.removeFromTop (rowGap);
        }

        auto status = area.removeFromBottom (statusHeight);
        helpHint.setBounds (status.removeFromRight (std::min (330, status.getWidth() / 3)).reduced (8, 0));
        if (miniPlayer.isVisible())
            miniPlayer.setBounds (status.removeFromRight (std::min (460, status.getWidth() / 2)));
        statusLabel.setBounds (status.withTrimmedLeft (36).reduced (4, 0));

        const auto header = headerArea();
        const bool showHelpButton = ! header.isEmpty() && current >= 0 && modules[static_cast<size_t> (current)].id != "help";
        helpButton.setVisible (showHelpButton);
        if (showHelpButton)
            helpButton.setBounds (header.getRight() - 32 - 110, header.getY() + 26, 110, 32);
        if (! header.isEmpty())
            area.removeFromTop (header.getHeight());

        for (auto& m : modules)
            if (m.content->isVisible())
                m.content->setBounds (area);

        const int toastWidth = juce::jmin (440, area.getWidth() - 40);
        toast.setBounds (area.getRight() - toastWidth - 20, area.getY() + 12, toastWidth, toast.preferredHeight());
    }

    bool MainComponent::saveModuleIcons (const juce::File& folder, int size)
    {
        if (! folder.createDirectory())
            return false;
        bool ok = true;
        for (const auto& m : modules)
        {
            juce::Image image (juce::Image::ARGB, size, size, true);
            {
                juce::Graphics g (image);
                ui::drawIcon (g, m.icon, juce::Rectangle<float> (0.0f, 0.0f, static_cast<float> (size), static_cast<float> (size)).reduced (size * 0.08f),
                              ui::Colours::brassLight, 1.8f);
            }
            const auto file = folder.getChildFile (m.id + ".png");
            file.deleteFile();
            juce::FileOutputStream out (file);
            juce::PNGImageFormat png;
            ok = out.openedOk() && png.writeImageToStream (image, out) && ok;
        }
        return ok;
    }

    bool MainComponent::saveSnapshots (const juce::File& folder)
    {
        if (! folder.createDirectory())
            return false;

        const int previous = current;
        bool ok = true;

        for (size_t i = 0; i < modules.size(); ++i)
        {
            showModule (static_cast<int> (i));
            const auto image = createComponentSnapshot (getLocalBounds());
            const auto file = folder.getChildFile (modules[i].id + ".png");
            file.deleteFile();

            juce::FileOutputStream out (file);
            juce::PNGImageFormat png;
            ok = out.openedOk() && png.writeImageToStream (image, out) && ok;
        }

        showModule (previous);
        return ok;
    }
}
