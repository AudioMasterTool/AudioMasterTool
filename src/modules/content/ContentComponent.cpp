#include "modules/content/ContentComponent.h"
#include "app/DataFolderChooser.h"
#include "i18n/I18n.h"

#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"
#include "ui/Licence.h"
#include "library/LibraryIndex.h"
#include "library/OnlineSearch.h"

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        juce::String u (const std::string& text) { return juce::String::fromUTF8 (amt::i18n::tr (text).c_str()); }

        constexpr int rowHeight = 112;

        void drawBadge (juce::Graphics& g, juce::Rectangle<float> area, library::LicenseUse use)
        {
            const auto colour = ui::licenseColour (use);
            g.setColour (colour.withAlpha (0.16f));
            g.fillRoundedRectangle (area, area.getHeight() * 0.5f);
            g.setColour (colour);
            g.drawRoundedRectangle (area, area.getHeight() * 0.5f, 1.0f);
            g.setFont (ui::makeFont (12.0f, true));
            g.drawFittedText (u (library::licenseUseLabel (use)), area.toNearestInt().reduced (8, 0), juce::Justification::centred, 1, 0.7f);
        }
    }

    // =====================================================================================
    class ContentComponent::Row final : public juce::Component
    {
    public:
        Row (library::DownloadManager& d, const library::ContentItem& i) : downloads (d), item (i)
        {
            action.onClick = [this] { primaryAction(); };
            licence.setTooltip (u ("Abrir el texto de la licencia: ") + u (item.license));
            if (item.fromSearch)
            {
                licence.setButtonText (u ("Página"));
                licence.setTooltip (u ("Abrir la página del repositorio en GitHub (descripción y licencia)"));
            }
            licence.onClick = [this] { juce::URL (u (item.licenseUrl)).launchInDefaultBrowser(); };
            attribution.setButtonText (u ("Atribución"));
            attribution.setTooltip (u ("Copiar al portapapeles el texto para citar al autor en tu canción"));
            attribution.onClick = [this]
            {
                juce::SystemClipboard::copyTextToClipboard (u (library::attributionText (item)));
                attribution.setButtonText (u ("Copiado"));
            };
            open.setTooltip (u ("Abrir la carpeta donde está instalado"));
            open.onClick = [this] { library::DownloadManager::installFolder (item).revealToUser(); };

            for (auto* b : { &action, &licence, &attribution, &open })
            {
                b->setWantsKeyboardFocus (false);
                addAndMakeVisible (*b);
            }
            attribution.setVisible (item.use == library::LicenseUse::attribution || item.use == library::LicenseUse::conditions);
            refresh();
        }

        const library::ContentItem& getItem() const noexcept { return item; }

        void refresh()
        {
            status = downloads.getStatus (item.id);
            using S = library::DownloadManager::State;
            switch (status.state)
            {
                case S::notInstalled:
                case S::failed:      action.setButtonText (status.state == S::failed ? u ("Reintentar") : u ("Descargar"));
                                     action.setIcon (ui::Icon::download); ui::setPrimary (action, true); break;
                case S::queued:
                case S::downloading:
                case S::verifying:
                case S::installing:  action.setButtonText (u ("Cancelar")); action.setIcon (ui::Icon::remove); ui::setPrimary (action, false); break;
                case S::installed:   action.setButtonText (u ("Eliminar")); action.setIcon (ui::Icon::trash); ui::setPrimary (action, false); break;
            }
            open.setVisible (status.state == S::installed);
            resized();
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (2.0f, 3.0f);
            g.setColour (ui::Colours::panelRaised);
            g.fillRoundedRectangle (r, 8.0f);
            if (item.recommended)
            {
                g.setColour (ui::Colours::brass.withAlpha (0.5f));
                g.drawRoundedRectangle (r, 8.0f, 1.0f);
            }

            auto text = r.reduced (14.0f, 8.0f).toNearestInt();
            text.removeFromRight (buttonsWidth);
            auto top = text.removeFromTop (24);
            drawBadge (g, top.removeFromRight (160).toFloat().reduced (2.0f, 2.0f), item.use);

            g.setColour (ui::Colours::text);
            g.setFont (ui::makeFont (16.0f, true));
            g.drawFittedText (u (item.name) + (item.recommended ? u ("  ·  recomendado") : juce::String()), top, juce::Justification::centredLeft, 1, 0.8f);

            g.setColour (ui::Colours::textDim);
            g.setFont (ui::makeFont (12.5f));
            g.drawFittedText (u (item.category) + u ("  ·  ") + u (library::formatBytes (item.approxBytes)) + u ("  ·  ") + u (item.author)
                                  + u ("  ·  ") + u (item.license),
                              text.removeFromTop (18), juce::Justification::centredLeft, 1, 0.7f);

            g.setColour (ui::Colours::text.withAlpha (0.85f));
            g.setFont (ui::makeFont (13.0f));
            auto line = u (item.description);
            if (! item.licenseNotes.empty())
                line << u ("  ") << u (item.licenseNotes);
            g.drawFittedText (line, text.removeFromTop (34), juce::Justification::centredLeft, 2, 0.8f);

            // Estado
            using S = library::DownloadManager::State;
            auto statusArea = text.removeFromTop (18);
            juce::String label;
            juce::Colour colour = ui::Colours::textDim;
            switch (status.state)
            {
                case S::notInstalled: label = u ("No instalado"); break;
                case S::queued:       label = u ("En cola..."); break;
                case S::downloading:  label = u ("Descargando"); colour = ui::Colours::amber; break;
                case S::verifying:    label = u ("Verificando la descarga..."); colour = ui::Colours::amber; break;
                case S::installing:   label = u ("Instalando"); colour = ui::Colours::amber; break;
                case S::installed:    label = u ("Instalado en ") + library::DownloadManager::installFolder (item).getFullPathName(); colour = ui::Colours::good; break;
                case S::failed:       label = status.message; colour = ui::Colours::bad; break;
            }

            if (status.state == S::downloading || status.state == S::installing)
            {
                auto bar = statusArea.removeFromLeft (220).toFloat().reduced (0.0f, 4.0f);
                ui::drawRecess (g, bar, 4.0f);
                if (status.progress >= 0.0f)
                {
                    g.setColour (ui::Colours::amber);
                    g.fillRoundedRectangle (bar.reduced (1.5f).withWidth ((bar.getWidth() - 3.0f) * status.progress), 3.0f);
                }
                statusArea.removeFromLeft (10);
                if (status.progress >= 0.0f)
                    label << " " << juce::String (juce::roundToInt (status.progress * 100.0f)) << " %";
            }

            g.setColour (colour);
            g.setFont (ui::makeFont (12.5f));
            g.drawFittedText (label, statusArea, juce::Justification::centredLeft, 1, 0.6f);
        }

        void resized() override
        {
            auto area = getLocalBounds().reduced (14, 12).removeFromRight (buttonsWidth - 10);
            auto first = area.removeFromTop (32);
            action.setBounds (first.removeFromLeft (first.getWidth() / 2).reduced (3, 0));
            licence.setBounds (first.reduced (3, 0));
            area.removeFromTop (8);
            auto second = area.removeFromTop (30);
            if (open.isVisible())
                open.setBounds (second.removeFromLeft (second.getWidth() / 2).reduced (3, 0));
            if (attribution.isVisible())
                attribution.setBounds (second.removeFromLeft (open.isVisible() ? second.getWidth() : second.getWidth() / 2).reduced (3, 0));
        }

    private:
        void primaryAction()
        {
            using S = library::DownloadManager::State;
            switch (status.state)
            {
                case S::notInstalled:
                case S::failed:
                {
                    if (! item.fromSearch)
                    {
                        downloads.download (item.id);
                        break;
                    }
                    // Encontrado en Internet: la licencia no está revisada y el tamaño es aproximado.
                    juce::String warning = u ("Este contenido viene del buscador de Internet. La licencia (")
                                         + u (item.license) + u (") es la que declara el repositorio en GitHub y no está revisada: "
                                                                 "compruébala en su página antes de publicar música hecha con él.");
                    if (item.use == library::LicenseUse::unknown)
                        warning += u ("\n\nEl repositorio no declara licencia: sin permiso expreso del autor, úsalo solo para uso privado.");
                    if (item.approxBytes > 1024ull * 1024ull * 1024ull)
                        warning += u ("\n\nTamaño aproximado: ") + u (library::formatBytes (item.approxBytes)) + ".";
                    juce::Component::SafePointer<Row> safe (this);
                    juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, u ("Descargar ") + u (item.name),
                        warning, u ("Descargar"), u ("Cancelar"), nullptr,
                        juce::ModalCallbackFunction::create ([safe] (int ok)
                        {
                            if (safe == nullptr || ok == 0)
                                return;
                            safe->downloads.downloadItem (safe->item);
                            safe->refresh();
                        }));
                    break;
                }
                case S::queued:
                case S::downloading:
                case S::verifying:
                case S::installing:
                    downloads.cancel (item.id);
                    break;
                case S::installed:
                {
                    juce::Component::SafePointer<Row> safe (this);
                    juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, u ("Eliminar"),
                        u ("¿Borrar ") + u (item.name) + u (" del disco?\nLos proyectos que lo usen dejarán de encontrarlo."),
                        u ("Borrar"), u ("Cancelar"), nullptr,
                        juce::ModalCallbackFunction::create ([safe] (int ok)
                        {
                            if (safe == nullptr || ok == 0)
                                return;
                            const auto error = safe->downloads.uninstall (safe->item.id);
                            if (error.isNotEmpty())
                                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, u ("Eliminar"), error);
                            safe->refresh();
                        }));
                    break;
                }
            }
            refresh();
        }

        static constexpr int buttonsWidth = 270;

        library::DownloadManager& downloads;
        const library::ContentItem& item;
        library::DownloadManager::Status status;
        ui::IconTextButton action { "Descargar", ui::Icon::download };
        ui::IconTextButton licence { "Licencia", ui::Icon::window };
        ui::IconTextButton attribution { {}, ui::Icon::star };
        ui::IconTextButton open { "Carpeta", ui::Icon::folder };
    };

    // =====================================================================================
    ContentComponent::ContentComponent (library::DownloadManager& d) : downloads (d)
    {
        intro.setText (u ("Instrumentos y efectos gratuitos verificados. Se descargan a tu carpeta de datos y se añaden solos a la biblioteca. "
                          "La etiqueta indica si puedes publicar música hecha con ellos (guía orientativa: manda el texto de cada licencia)."),
                       juce::dontSendNotification);
        intro.setFont (ui::makeFont (13.5f));
        intro.setColour (juce::Label::textColourId, ui::Colours::textDim);
        intro.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (intro);

        summary.setFont (ui::makeFont (13.0f, true));
        summary.setColour (juce::Label::textColourId, ui::Colours::text);
        addAndMakeVisible (summary);

        filter.addItem (u ("Todo"), 1);
        filter.addItem (u ("Instalado"), 2);
        filter.addItem (u ("Recomendado"), 3);
        filter.addSeparator();
        juce::StringArray categories;
        for (const auto& item : library::contentCatalog())
            categories.addIfNotAlreadyThere (u (item.category));
        for (int i = 0; i < categories.size(); ++i)
            filter.addItem (categories[i], 10 + i);
        filter.setSelectedId (1, juce::dontSendNotification);
        filter.onChange = [this] { rebuild(); };
        addAndMakeVisible (filter);

        packButton.setTooltip (u ("Descarga el pack recomendado: piano, piano eléctrico, guitarra, bajo, batería, chelo, flauta, GeneralUser GS y los plugins Dexed y Dragonfly"));
        packButton.onClick = [this]
        {
            const int count = downloads.downloadRecommended();
            if (count == 0)
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, u ("Pack recomendado"),
                                                        u ("Ya tienes instalado todo el pack recomendado."));
            refresh();
        };
        ui::setPrimary (packButton);
        addAndMakeVisible (packButton);

        folderButton.onClick = []
        {
            const auto folder = library::DownloadManager::contentRoot();
            folder.createDirectory();
            folder.revealToUser();
        };
        addAndMakeVisible (folderButton);
        changeFolderButton.setTooltip (u ("Elegir dónde se guardan los instrumentos que descargas (otro disco, por ejemplo), las canciones y los modelos de IA"));
        changeFolderButton.onClick = [this]
        {
            app::chooseDataFolder (this, [safe = juce::Component::SafePointer<ContentComponent> (this)] { if (safe != nullptr) safe->refresh(); });
        };
        addAndMakeVisible (changeFolderButton);

        // Pestañas: catálogo revisado / buscador de Internet
        catalogTab.setButtonText (u ("Catálogo revisado"));
        onlineTab.setButtonText (u ("Buscar en Internet"));
        catalogTab.setTooltip (u ("Contenido comprobado a mano: enlace fijo, huella o commit verificado y licencia revisada"));
        onlineTab.setTooltip (u ("Busca más bibliotecas SFZ y SoundFont gratuitas en GitHub (licencia según cada repositorio)"));
        catalogTab.onClick = [this] { setOnlineMode (false); };
        onlineTab.onClick = [this] { setOnlineMode (true); };
        for (auto* b : { &catalogTab, &onlineTab })
        {
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (*b);
        }

        searchBox.setTextToShowWhenEmpty (u ("Buscar: piano, guitarra, batería, 808..."), ui::Colours::textDim);
        searchBox.setFont (ui::makeFont (14.0f));
        searchBox.onTextChange = [this] { if (! onlineMode) rebuild(); };
        searchBox.onReturnKey = [this] { if (onlineMode) runOnlineSearch(); };
        addAndMakeVisible (searchBox);

        kindBox.addItem (u ("Bibliotecas SFZ"), 1);
        kindBox.addItem (u ("SoundFont (.sf2)"), 2);
        kindBox.setSelectedId (1, juce::dontSendNotification);
        addChildComponent (kindBox);
        searchButton.onClick = [this] { runOnlineSearch(); };
        ui::setPrimary (searchButton);
        addChildComponent (searchButton);

        searchStatus.setFont (ui::makeFont (13.0f));
        searchStatus.setColour (juce::Label::textColourId, ui::Colours::textDim);
        searchStatus.setText (u ("Escribe qué buscas (por ejemplo: piano, guitarra, drums) y pulsa Buscar."), juce::dontSendNotification);
        addChildComponent (searchStatus);

        viewport.setViewedComponent (&list, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);

        downloads.addChangeListener (this);
        setOnlineMode (false);
    }

    ContentComponent::~ContentComponent()
    {
        *alive = false;
        downloads.removeChangeListener (this);
    }

    void ContentComponent::setOnlineMode (bool online)
    {
        onlineMode = online;
        ui::setPrimary (catalogTab, ! online);
        ui::setPrimary (onlineTab, online);
        filter.setVisible (! online);
        packButton.setVisible (! online);
        folderButton.setVisible (! online);
        changeFolderButton.setVisible (! online);
        summary.setVisible (! online);
        kindBox.setVisible (online);
        searchButton.setVisible (online);
        searchStatus.setVisible (online);

        intro.setText (online
            ? u ("Busca bibliotecas gratuitas en GitHub. Se descarga exactamente el commit actual y se comprueba antes de instalar. "
                 "La licencia es la que declara cada repositorio y NO está revisada a mano: compruébala antes de publicar música.")
            : u ("Instrumentos y efectos gratuitos verificados. Se descargan a tu carpeta de datos y se añaden solos a la biblioteca. "
                 "La etiqueta indica si puedes publicar música hecha con ellos (guía orientativa: manda el texto de cada licencia)."),
            juce::dontSendNotification);
        searchBox.setTextToShowWhenEmpty (online ? u ("Qué buscar en GitHub: piano, guitarra, drums, strings...")
                                                 : u ("Filtrar el catálogo: piano, guitarra, batería, 808..."),
                                          ui::Colours::textDim);
        rebuild();
        resized();
        repaint();
    }

    bool ContentComponent::matchesText (const library::ContentItem& item) const
    {
        const auto query = library::normaliseForSearch (searchBox.getText().toStdString());
        if (query.empty())
            return true;
        const auto haystack = library::normaliseForSearch (item.name + " " + item.category + " " + item.author + " "
                                                           + item.description + " " + item.license);
        juce::StringArray words;
        words.addTokens (juce::String::fromUTF8 (query.c_str()), " ", "");
        words.removeEmptyStrings();
        for (const auto& w : words)
            if (haystack.find (w.toStdString()) == std::string::npos)
                return false;
        return true;
    }

    void ContentComponent::runOnlineSearch()
    {
        if (searching)
            return;
        searching = true;
        searchButton.setEnabled (false);
        searchStatus.setText (u ("Buscando en GitHub..."), juce::dontSendNotification);

        const auto query = searchBox.getText();
        const auto kind = kindBox.getSelectedId() == 2 ? library::online::Kind::soundFont : library::online::Kind::sfz;
        std::weak_ptr<bool> weak = alive;
        juce::Thread::launch ([this, weak, query, kind]
        {
            auto outcome = std::make_shared<library::online::Outcome> (library::online::search (query, kind));
            juce::MessageManager::callAsync ([this, weak, outcome]
            {
                if (weak.lock() == nullptr)
                    return;
                searching = false;
                searchButton.setEnabled (true);
                if (outcome->error.isNotEmpty())
                {
                    searchStatus.setText (outcome->error, juce::dontSendNotification);
                    return;
                }
                searchResults = std::move (outcome->items);
                searchStatus.setText (searchResults.empty()
                                          ? u ("No se ha encontrado nada. Prueba con otras palabras (en inglés suele haber más resultados).")
                                          : juce::String (searchResults.size()) + u (" resultados (de ") + juce::String (outcome->totalCount)
                                                + u (" en GitHub), ordenados por estrellas."),
                                      juce::dontSendNotification);
                rebuild();
            });
        });
    }

    void ContentComponent::changeListenerCallback (juce::ChangeBroadcaster*)
    {
        refresh();
    }

    void ContentComponent::rebuild()
    {
        rows.clear();

        auto addRow = [this] (const library::ContentItem& item)
        {
            auto row = std::make_unique<Row> (downloads, item);
            list.addAndMakeVisible (*row);
            rows.push_back (std::move (row));
        };

        if (onlineMode)
        {
            for (const auto& item : searchResults)
                addRow (item);
        }
        else
        {
            const int f = filter.getSelectedId();
            const auto category = filter.getText();
            for (const auto& item : library::contentCatalog())
            {
                const bool installed = downloads.isInstalled (item);
                if ((f == 2 && ! installed) || (f == 3 && ! item.recommended) || (f >= 10 && u (item.category) != category)
                    || ! matchesText (item))
                    continue;
                addRow (item);
            }

            // Lo instalado desde el buscador también aparece (con su licencia según GitHub)
            if (f == 1 || f == 2)
                for (const auto* item : library::DownloadManager::installedFromSearch())
                    if (matchesText (*item))
                        addRow (*item);
        }
        resized();
        refresh();
    }

    void ContentComponent::refresh()
    {
        for (auto& r : rows)
            r->refresh();

        int installed = 0, total = 0, recommendedLeft = 0;
        std::uint64_t recommendedBytes = 0;
        for (const auto& item : library::contentCatalog())
        {
            ++total;
            if (downloads.isInstalled (item))
                ++installed;
            else if (item.recommended)
            {
                ++recommendedLeft;
                recommendedBytes += item.approxBytes;
            }
        }

        summary.setText (u ("Instalados: ") + juce::String (installed) + u (" de ") + juce::String (total)
                             + (recommendedLeft > 0 ? u ("  ·  Pack recomendado pendiente: ") + juce::String (recommendedLeft)
                                                          + u (" elementos, ") + u (library::formatBytes (recommendedBytes))
                                                    : u ("  ·  Pack recomendado instalado")),
                         juce::dontSendNotification);
        packButton.setEnabled (recommendedLeft > 0);
    }

    void ContentComponent::paint (juce::Graphics& g)
    {
        ui::drawPlate (g, getLocalBounds().reduced (16, 10).toFloat(), true, 10.0f);
        ui::drawRecess (g, viewport.getBounds().toFloat().expanded (4.0f), 8.0f);

        // Leyenda de licencias (la explicación completa está en cada insignia del catálogo)
        const std::pair<library::LicenseUse, const char*> legend[] = {
            { library::LicenseUse::free,        "publicar y vender sin más" },
            { library::LicenseUse::attribution, "publicar citando al autor" },
            { library::LicenseUse::conditions,  "lee sus condiciones" },
            { library::LicenseUse::unknown,     "añadido por ti: compruébala" },
        };
        auto area = legendArea;
        for (const auto& [use, hint] : legend)
        {
            auto cell = area.removeFromLeft (legendArea.getWidth() / 4).reduced (2, 0);
            auto badge = cell.removeFromTop (26);
            drawBadge (g, badge.withSizeKeepingCentre (std::min (badge.getWidth(), 170), 24).toFloat(), use);
            g.setColour (ui::Colours::textDim);
            g.setFont (ui::makeFont (12.0f));
            g.drawFittedText (u (hint), cell, juce::Justification::centred, 1, 0.8f);
        }
    }

    void ContentComponent::resized()
    {
        auto area = getLocalBounds().reduced (16, 10).reduced (18, 14);
        auto tabs = area.removeFromTop (34);
        catalogTab.setBounds (tabs.removeFromLeft (190).reduced (2, 0));
        onlineTab.setBounds (tabs.removeFromLeft (190).reduced (2, 0));
        tabs.removeFromLeft (12);
        if (onlineMode)
        {
            searchButton.setBounds (tabs.removeFromRight (120).reduced (2, 0));
            kindBox.setBounds (tabs.removeFromRight (170).reduced (2, 2));
        }
        else
        {
            packButton.setBounds (tabs.removeFromRight (std::min (280, tabs.getWidth() / 3)).reduced (2, 0));
            filter.setBounds (tabs.removeFromRight (150).reduced (2, 2));
        }
        searchBox.setBounds (tabs.reduced (2, 2));

        area.removeFromTop (6);
        auto info = area.removeFromTop (24);
        if (onlineMode)
            searchStatus.setBounds (info);
        else
        {
            changeFolderButton.setBounds (info.removeFromRight (190));
            info.removeFromRight (6);
            folderButton.setBounds (info.removeFromRight (150));
            summary.setBounds (info);
        }

        area.removeFromTop (6);
        intro.setBounds (area.removeFromTop (38));
        legendArea = area.removeFromTop (44);
        area.removeFromTop (10);
        viewport.setBounds (area.reduced (4));

        const int width = viewport.getWidth() - viewport.getScrollBarThickness();
        int y = 0;
        for (auto& r : rows)
        {
            r->setBounds (0, y, width, rowHeight);
            y += rowHeight;
        }
        list.setSize (width, std::max (y, 1));
    }
}
