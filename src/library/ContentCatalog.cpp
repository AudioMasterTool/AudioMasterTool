#include "library/ContentCatalog.h"

#include <algorithm>
#include <cstdio>

namespace amt::library
{
    const char* licenseUseLabel (LicenseUse use) noexcept
    {
        switch (use)
        {
            case LicenseUse::free:        return "Uso libre";
            case LicenseUse::attribution: return "Libre citando al autor";
            case LicenseUse::conditions:  return "Con condiciones";
            case LicenseUse::unknown:     return "Licencia desconocida";
        }
        return "";
    }

    const char* licenseUseExplanation (LicenseUse use) noexcept
    {
        switch (use)
        {
            case LicenseUse::free:
                return "Puedes publicar y vender la música que hagas con esto sin pedir permiso ni citar a nadie.";
            case LicenseUse::attribution:
                return "Puedes publicar y vender tu música, pero debes citar al autor de las muestras (usa \"Copiar atribución\").";
            case LicenseUse::conditions:
                return "Tiene condiciones concretas: léelas antes de publicar o compartir lo que hagas con esto.";
            case LicenseUse::unknown:
                return "Contenido añadido por ti: comprueba su licencia antes de publicar música hecha con él.";
        }
        return "";
    }

    namespace
    {
        constexpr std::uint64_t MB = 1024ull * 1024ull;
        constexpr std::uint64_t KB = 1024ull;

        const char* const cc0 = "CC0 1.0 (dominio público)";
        const char* const cc0Url = "https://creativecommons.org/publicdomain/zero/1.0/deed.es";
        const char* const ccBy3 = "CC BY 3.0";
        const char* const ccBy3Url = "https://creativecommons.org/licenses/by/3.0/deed.es";
        const char* const ccBy4 = "CC BY 4.0";
        const char* const ccBy4Url = "https://creativecommons.org/licenses/by/4.0/deed.es";
        const char* const gpl3 = "GPL 3.0";
        const char* const gpl3Url = "https://www.gnu.org/licenses/gpl-3.0.html";
        const char* const gplNote = "La GPL afecta al código del plugin, no a la música que hagas con él: el audio que generes es tuyo.";

        ContentItem repo (const char* id, const char* repository, const char* commit, const char* name,
                          const char* category, const char* description, std::uint64_t bytes,
                          const char* author, const char* license, const char* licenseUrl, LicenseUse use,
                          const char* notes = "", bool recommended = false)
        {
            ContentItem item;
            item.id = id;
            item.name = name;
            item.category = category;
            item.description = description;
            item.kind = ContentKind::sampleRepository;
            item.repository = std::string ("sfzinstruments/") + repository;
            item.url = codeloadZipUrl (item.repository, commit);
            item.homepage = std::string ("https://github.com/") + item.repository;
            item.commit = commit;
            item.approxBytes = bytes;
            item.author = author;
            item.license = license;
            item.licenseUrl = licenseUrl;
            item.use = use;
            item.licenseNotes = notes;
            item.recommended = recommended;
            return item;
        }

        /** Paquetes de instrumentos del proyecto y ajustes: archivos de una publicación aparte de las del programa. */
        const char* const packsUrl = "https://github.com/AudioMasterTool/AudioMasterTool/releases/download/biblioteca-1/";
        const char* const packsPage = "https://github.com/AudioMasterTool/AudioMasterTool/releases/tag/biblioteca-1";

        ContentItem pack (const char* id, const char* name, const char* category, const char* description,
                          std::uint64_t bytes, const char* sha256, const char* author, const char* license,
                          const char* licenseUrl, const char* notes)
        {
            ContentItem item;
            item.id = id;
            item.name = name;
            item.category = category;
            item.description = description;
            item.kind = ContentKind::sampleArchive;
            item.url = std::string (packsUrl) + id + ".zip";
            item.homepage = packsPage;
            item.sha256 = sha256;
            item.approxBytes = bytes;
            item.author = author;
            item.license = license;
            item.licenseUrl = licenseUrl;
            item.use = LicenseUse::free;
            item.licenseNotes = notes;
            return item;
        }

        /** Pone los ajustes del proyecto a un contenido de terceros. */
        ContentItem adjusted (ContentItem item, const char* sha256, std::vector<std::string> aliases = {})
        {
            item.adjustUrl = std::string (packsUrl) + "ajustes-" + item.id + ".zip";
            item.adjustSha256 = sha256;
            item.aliases = std::move (aliases);
            return item;
        }

        std::vector<ContentItem> buildCatalog()
        {
            std::vector<ContentItem> c;
            const auto F = LicenseUse::free;
            const auto A = LicenseUse::attribution;
            const auto C = LicenseUse::conditions;

            // ---- Instrumento general -------------------------------------------------------
            {
                ContentItem gm;
                gm.id = "generaluser-gs";
                gm.name = "GeneralUser GS 2.0.3";
                gm.category = "Instrumento general";
                gm.description = "SoundFont General MIDI completo: 261 instrumentos y 13 kits de batería en 31 MB. Ideal para empezar.";
                gm.kind = ContentKind::soundFontFile;
                gm.url = "https://raw.githubusercontent.com/mrbumpy409/GeneralUser-GS/684543d5e5efaef08d02be50dcda8d552478fa60/GeneralUser-GS.sf2";
                gm.homepage = "https://github.com/mrbumpy409/GeneralUser-GS";
                gm.fileName = "GeneralUser-GS.sf2";
                gm.approxBytes = 32319396ull;
                gm.sha256 = "9575028c7a1f589f5770fccc8cff2734566af40cd26ed836944e9a5152688cfe";
                gm.author = "S. Christian Collins";
                gm.license = "Licencia GeneralUser GS";
                gm.licenseUrl = "https://github.com/mrbumpy409/GeneralUser-GS/blob/main/documentation/LICENSE.txt";
                gm.use = F;
                gm.licenseNotes = "Permite crear música privada o comercial sin restricciones. El autor advierte que no puede garantizar al 100 % el origen de todas las muestras.";
                gm.recommended = true;
                c.push_back (std::move (gm));
            }

            // ---- Pianos ---------------------------------------------------------------------
            c.push_back (repo ("splendid-grand-piano", "SplendidGrandPiano", "1c595d827b7fd7f0be3134aaed0f90b3662a09cf",
                               "Splendid Grand Piano", "Pianos", "Piano de cola ligero (muestras FLAC).", 73 * MB,
                               "AKAI (muestras), sfzinstruments (SFZ)", "Dominio público", "https://github.com/sfzinstruments/SplendidGrandPiano",
                               F, "", true));
            c.push_back (adjusted (repo ("salamander-grand-piano", "SalamanderGrandPiano", "3382bf9496bba2486f5ab0de55a264d1dfc38404",
                               "Salamander Grand Piano", "Pianos", "Yamaha C5 muestreado con 16 capas de velocidad. Muy realista; ocupa bastante.",
                               713 * MB, "Alexander Holm", ccBy3, ccBy3Url, A),
                                         "55f25bdc1d7f0ab48fc4169523caae20a5681d47cbf09b94414e052f83504ab6"));
            c.push_back (repo ("headroom-piano", "BengtNilsson.HeadroomPiano", "2a7df3f7252227a3484202c1d61bc1bfe352a971",
                               "Headroom Piano", "Pianos", "Piano vertical con carácter.", 148 * MB,
                               "Bengt Nilsson", ccBy4, ccBy4Url, A));
            c.push_back (repo ("osiris-piano", "Osiris_Piano", "18c6afccb60cff458edbf7c394571783e074e1e9",
                               "Osiris Piano", "Pianos", "Piano de cola detallado.", 467 * MB,
                               "sfzinstruments", cc0, cc0Url, F));
            c.push_back (repo ("scary-piano", "karoryfer.scarypiano", "46305e8cb71239bfa861fbe8487dd12b8d8de40c",
                               "Scary Piano", "Pianos", "Piano desafinado y oscuro, para ambientes.", 559 * MB,
                               "Karoryfer Samples", cc0, cc0Url, F));

            // ---- Teclados -------------------------------------------------------------------
            c.push_back (repo ("jrhodes3c", "jlearman.jRhodes3c", "a61459a0cbf9c8f20d269b68693c656ff352de78",
                               "jRhodes3c", "Teclados", "Piano eléctrico Rhodes.", 18 * MB,
                               "Jeff Learman", "Libre para música; muestras CC BY", ccBy4Url, A,
                               "El instrumento es de uso libre para hacer música; las muestras requieren citar al autor.", true));
            c.push_back (repo ("greg-sullivan-epianos", "GregSullivan.E-Pianos", "8c3e581acda3594b553948ff0222d4f84a698376",
                               "E-Pianos", "Teclados", "Varios pianos eléctricos.", 20 * MB,
                               "Greg Sullivan", ccBy3, ccBy3Url, A));

            // ---- Guitarras ------------------------------------------------------------------
            c.push_back (repo ("black-and-green-guitars", "karoryfer.black-and-green-guitars", "b3b3249d37dc977a1a297bd2dc053e6d9b6b805c",
                               "Black and Green Guitars", "Guitarras", "Guitarras eléctricas con articulaciones.", 454174 * KB,
                               "Karoryfer Samples", cc0, cc0Url, F));
            c.push_back (adjusted (repo ("shiny-guitar", "karoryfer.shinyguitar", "57243cca85277dbcc120ce17c6178032f93c80f3",
                               "Shiny Guitar", "Guitarras", "Guitarra eléctrica limpia.", 359602 * KB,
                               "Karoryfer Samples", cc0, cc0Url, F),
                                         "7cc4c651e90c6f77428547ded684a9d23dba62905e126d07d9bea598bca1f17f", { "karoryfer-shinyguitar" }));
            c.push_back (repo ("emily-guitar", "karoryfer.emilyguitar", "b4920dc662fd9cad6dcaccdeecffdd91c8725d8c",
                               "Emily Guitar", "Guitarras", "Guitarra acústica.", 101022 * KB,
                               "Karoryfer Samples", cc0, cc0Url, F, "", true));

            // ---- Bajos ----------------------------------------------------------------------
            c.push_back (adjusted (repo ("black-and-blue-basses", "karoryfer.black-and-blue-basses", "6e7d674cdb41be7a54dbccb15472401ad01099b9",
                               "Black and Blue Basses", "Bajos", "Bajos eléctricos muy completos.", 984720 * KB,
                               "Karoryfer Samples", cc0, cc0Url, F),
                                         "73c1d2b4e72af2d4bc4fa83fd68eea52994574e1d87a4076929e5cd63d05e31e", { "karoryfer-black-and-blue-basses" }));
            c.push_back (repo ("meatbass", "karoryfer.meatbass", "ac9e859564bda286ab5ec672d00ff1aa2fef2895",
                               "Meatbass", "Bajos", "Bajo eléctrico con púa.", 249345 * KB,
                               "Karoryfer Samples", cc0, cc0Url, F));
            c.push_back (repo ("growlybass", "karoryfer.growlybass", "4f483268fc66b5a6d5781d421c0d11b8d08d3fc6",
                               "Growlybass", "Bajos", "Bajo eléctrico con gruñido.", 163486 * KB,
                               "Karoryfer Samples", cc0, cc0Url, F, "", true));
            c.push_back (repo ("swagbass", "karoryfer.swagbass", "9d10fcae71af1975988ddecd5af1c95d372c7355",
                               "Swagbass", "Bajos", "Bajo eléctrico.", 141152 * KB,
                               "Karoryfer Samples", cc0, cc0Url, F));
            c.push_back (repo ("sneakybass", "karoryfer.sneakybass", "cc1a67e5c913678b85eaad1a3b5cb180d3be3e2d",
                               "Sneakybass", "Bajos", "Bajo eléctrico.", 332382 * KB,
                               "Karoryfer Samples", cc0, cc0Url, F));
            c.push_back (adjusted (repo ("double-bass", "dsmolken.double-bass", "c2985eb647109d2a8f30a70071e3e163339d7396",
                               "Double Bass", "Bajos", "Contrabajo.", 258967 * KB,
                               "D. Smolken", cc0, cc0Url, F),
                                         "b3fa4bf3075c478e26e24a429715a5587a4558a701fd802622857bef092fca83"));
            c.push_back (repo ("rickenbacker-4001", "Project16Rickenbacker4001", "9049f4d88a8ce8b9e5d5a9a71f03e7bcfbf88f08",
                               "Rickenbacker 4001", "Bajos", "Bajo Rickenbacker 4001.", 347937 * KB,
                               "Project16", "CC BY-NC-SA 3.0 modificada", "https://github.com/sfzinstruments/Project16Rickenbacker4001",
                               C, "Se permite usarlo para producir música, también comercial, pero no redistribuir ni vender las muestras."));

            // ---- Baterías y percusión ------------------------------------------------------
            c.push_back (repo ("virtuosity-drums", "virtuosity_drums", "9f04cf9a734527edfbb0a4eee1f674e45bbf71bc",
                               "Virtuosity Drums", "Baterías y percusión", "Batería acústica muy completa. Ocupa mucho.", 1200 * MB,
                               "sfzinstruments", cc0, cc0Url, F));
            c.push_back (repo ("big-rusty-drums", "karoryfer.big-rusty-drums", "f07ce00df34a46b6b08375be56fe116cf15782bc",
                               "Big Rusty Drums", "Baterías y percusión", "Batería de rock con sonido gordo.", 603457 * KB,
                               "Karoryfer Samples", cc0, cc0Url, F));
            c.push_back (repo ("swirly-drums", "karoryfer.swirly-drums", "c40dafe0011cb2e54c0c220ff0fa308a11fc60f5",
                               "Swirly Drums", "Baterías y percusión", "Batería vintage.", 840413 * KB,
                               "Karoryfer Samples", cc0, cc0Url, F));
            c.push_back (repo ("unruly-drums", "karoryfer.unruly-drums", "9bf75c2a1392f190cd1c264645653629f0b3a097",
                               "Unruly Drums", "Baterías y percusión", "Batería acústica.", 659025 * KB,
                               "Karoryfer Samples", cc0, cc0Url, F));
            c.push_back (repo ("muldjord-kit", "DrumGizmo.MuldjordKit", "fc165714974aa843125ce88597f341b31376e1d5",
                               "Muldjord Kit", "Baterías y percusión", "Batería acústica de DrumGizmo.", 337045 * KB,
                               "Lars Muldjord / DrumGizmo", ccBy4, ccBy4Url, A, "", true));
            {
                auto naked = repo ("naked-drums", "WilkinsonAudio.NakedDrums", "407732a548606ac715ad8f3fbac63d9f4df77c0d",
                                   "Naked Drums", "Baterías y percusión", "Batería acústica sin procesar, con varios micrófonos y reparto General MIDI. Ocupa mucho.",
                                   1300 * MB, "Wilkinson Audio", ccBy4, ccBy4Url, A);
                c.push_back (std::move (naked));
            }
            c.push_back (repo ("sams-sonor", "SamsSonor", "ef3e32058924ed1c3335e86d03094d3f310a9104",
                               "Sam's Sonor", "Baterías y percusión", "Batería Sonor ligera.", 35347 * KB,
                               "sfzinstruments", "CC BY-SA 4.0", "https://creativecommons.org/licenses/by-sa/4.0/deed.es",
                               C, "Cita al autor y, si distribuyes algo derivado de las muestras, debe llevar la misma licencia."));
            c.push_back (repo ("frankensnare", "karoryfer.frankensnare", "9151c2d79fcbb73c65d63f78918d4ba7abc91a81",
                               "Frankensnare", "Baterías y percusión", "Colección de cajas.", 336486 * KB,
                               "Karoryfer Samples", cc0, cc0Url, F));
            c.push_back (repo ("steel-drum", "jlearman.SteelDrum", "dc15a36ad69a43b0d240fcbd0cc78fbc61b2b47e",
                               "Steel Drum", "Baterías y percusión", "Tambor metálico caribeño.", 38775 * KB,
                               "Jeff Learman", "Unlicense", "https://unlicense.org", F));
            c.push_back (repo ("body-percussion", "body_percussion", "4ac9d8966679c648b62fa10a188179e186b97f24",
                               "Body Percussion", "Baterías y percusión", "Palmas, chasquidos y percusión corporal.", 38159 * KB,
                               "sfzinstruments", cc0, cc0Url, F));

            // ---- Cuerdas --------------------------------------------------------------------
            c.push_back (repo ("cello", "karoryfer-bigcat.cello", "6fd75fbfc1dbb3109bf26220ba1adea46188a18b",
                               "Cello", "Cuerdas", "Violonchelo.", 129300 * KB,
                               "Karoryfer Samples / Big Cat", cc0, cc0Url, F, "", true));
            c.push_back (repo ("string-cyborgs", "karoryfer.string-cyborgs", "f2238b3e36ae64c6383356221dc89c9c476c7b11",
                               "String Cyborgs", "Cuerdas", "Cuerdas procesadas.", 62205 * KB,
                               "Karoryfer Samples", cc0, cc0Url, F));
            c.push_back (repo ("hungarian-zither", "hungarian_zither", "973d9445ba890661a4f4cd8e417d36134fb5f337",
                               "Hungarian Zither", "Cuerdas", "Cítara húngara.", 676619 * KB,
                               "sfzinstruments", cc0, cc0Url, F));
            c.push_back (repo ("cithara-barbarica", "cithara-barbarica", "a47c10dc4a26538a8a56d31d3436488138292ca2",
                               "Cithara Barbarica", "Cuerdas", "Instrumento de cuerda pulsada.", 172389 * KB,
                               "sfzinstruments", cc0, cc0Url, F));
            c.push_back (repo ("erhu", "aliexpress-erhu", "6615047b2fd06126877483e97b8bb4af9d00b080",
                               "Erhu", "Cuerdas", "Violín chino de dos cuerdas.", 79661 * KB,
                               "sfzinstruments", cc0, cc0Url, F));

            // ---- Vientos --------------------------------------------------------------------
            c.push_back (adjusted (repo ("solo-sax", "MTG.SoloSax", "b494d256549b3d088fdec176ce82867f8a1f58b2",
                               "Solo Sax", "Vientos", "Saxofón tenor.", 102397 * KB,
                               "Music Technology Group (UPF)", ccBy4, ccBy4Url, A),
                                         "bbb1639c977680085827762b16e3c5cd3433c4324b13c78f94933a945b232437"));
            c.push_back (repo ("weresax", "karoryfer.weresax", "a4d756b21d2a573aca0d840cce7e71ba5effd4c6",
                               "Weresax", "Vientos", "Saxofón.", 192900 * KB,
                               "Karoryfer Samples", cc0, cc0Url, F));
            c.push_back (repo ("bear-sax", "karoryfer.bear-sax", "7abb3c652525a15dfac80e1b5dfbba9964ee568f",
                               "Bear Sax", "Vientos", "Saxofón barítono.", 126903 * KB,
                               "Karoryfer Samples", cc0, cc0Url, F));
            c.push_back (repo ("war-tuba", "karoryfer.war-tuba", "5b62dd6ef6b00281bb734769e44a63f5e013018a",
                               "War Tuba", "Vientos", "Tuba.", 106346 * KB,
                               "Karoryfer Samples", cc0, cc0Url, F));
            c.push_back (repo ("flute", "Ixox.Flute", "0cc54468bb0d2d9b32921958585caad65ba8df21",
                               "Flute", "Vientos", "Flauta travesera.", 9287 * KB,
                               "Ixox", ccBy4, ccBy4Url, A, "", true));
            c.push_back (repo ("squidpipes", "karoryfer.squidpipes", "b258528c8f49d6389ec2b4ec04a8b10013169dd9",
                               "Squidpipes", "Vientos", "Gaita.", 43076 * KB,
                               "Karoryfer Samples", cc0, cc0Url, F));

            // ---- Otros ----------------------------------------------------------------------
            c.push_back (repo ("cowsynth", "karoryfer.cowsynth", "5a5b5afc2dabbe54cf9d75ab64711ce01862b42c",
                               "Cowsynth", "Otros", "Sintetizador hecho con mugidos.", 13735 * KB,
                               "Karoryfer Samples", cc0, cc0Url, F));
            c.push_back (repo ("caveman-cosmonaut", "karoryfer.caveman-cosmonaut", "9de9bcfcbc6d2b20bea5c1116cd07a310febc339",
                               "Caveman Cosmonaut", "Otros", "Sintetizador analógico muestreado.", 95209 * KB,
                               "Karoryfer Samples", cc0, cc0Url, F));

            // ---- Orquesta -------------------------------------------------------------------
            {
                auto vpo = repo ("vpo3", "Virtual_Playing_Orchestra_3", "b0afa0f570e0e33c83da9bc4e626a4a239714dff",
                                 "Virtual Playing Orchestra 3", "Orquesta", "Orquesta completa: secciones y solistas de cuerda, metal, madera, percusión y coros.",
                                 700 * MB, "Paul Battersby y los autores de cada muestra", "Mixta: CC BY-SA 3.0 y 4.0, CC Sampling Plus 1.0 y CC0",
                                 "https://virtualplaying.com/virtual-playing-orchestra/", C,
                                 "La música que hagas es tuya, también para venderla. La biblioteca no se puede vender, y si la compartes o la modificas hay que citar a sus autores (Documentation/license.htm).");
                vpo.repository = "open-soundfonts/Virtual_Playing_Orchestra_3";
                vpo.url = codeloadZipUrl (vpo.repository, vpo.commit);
                vpo.homepage = "https://github.com/" + vpo.repository;
                c.push_back (adjusted (std::move (vpo), "078c8b0fe09a8dad7981a98b02f3d9d28331f27afc320e092ffa610dac5f399d"));
            }
            c.push_back (pack ("vsco2-ce", "MC Metales, flauta y contrabajo", "Orquesta",
                               "Trompeta, trombón, flauta y contrabajo pizzicato con notas largas y cortas (de VSCO 2 Community Edition).",
                               173653173ull, "e2f9c73f4b58a4fec2d2e04d73c87617b9bc0661492dc7f443d604408ac9a0f4",
                               "Versilian Studios (muestras), AudioMasterTool (SFZ)", cc0, cc0Url, ""));

            // ---- Paquetes de AudioMasterTool ------------------------------------------------
            c.push_back (pack ("vcsl-latin", "MC Percusión latina", "Baterías y percusión",
                               "Congas, bongós, timbales, claves, güiro y más, con las notas General MIDI (de VCSL).",
                               17644966ull, "3b521be249fac00f10ca9df6f1c5bbed484a131169f4192ea580f6249d129a75",
                               "Versilian Studios (muestras), AudioMasterTool (SFZ)", cc0, cc0Url, ""));
            c.push_back (pack ("mc-afro", "MC Afro", "Paquetes de AudioMasterTool",
                               "Balafón y kalimba, tambores de Ghana y djembé, log drum y guitarra apagada, para afrobeats y amapiano.",
                               117397327ull, "0f093b24f7603ce72fe470727c249947c3b178c5e2d93556a6d48528e8dc823a",
                               "Versilian Studios, Karoryfer Samples, Infinita08 y AudioMasterTool", "CC0 1.0 y síntesis propia", cc0Url,
                               "De dónde sale cada sonido, en LICENCIAS.txt."));
            c.push_back (pack ("mc-club", "MC Club", "Paquetes de AudioMasterTool",
                               "Batería de club, bajo, lead, pad, pluck, tabla y voces sueltas.",
                               61547019ull, "dfb817db22190a32bdbfde22dd378a50e8dade74089e6c0d8e290112adbe1d98",
                               "Stargate Sample Pack, Oormi Creations y AudioMasterTool", "CC0 1.0, MIT y síntesis propia", packsPage,
                               "La tabla lleva licencia MIT: si compartes las muestras, incluye su aviso (licencias/MIT-Naad.txt). De dónde sale cada sonido, en LICENCIAS.txt."));
            c.push_back (pack ("mc-house", "MC House", "Paquetes de AudioMasterTool",
                               "Bajo profundo, batería house, órgano, pluck y supersaw, sintetizados para el programa.",
                               49032452ull, "cb817f370b3da2decaddfb6dc4c678e9e0304788ee5ee03be5276de3563735d1",
                               "AudioMasterTool", "Síntesis propia, uso libre", packsPage,
                               "Sin material de terceros. Puedes compartir el paquete tal cual."));
            c.push_back (pack ("mc-flamenco", "MC Flamenco", "Paquetes de AudioMasterTool",
                               "Guitarra española y compás flamenco: cajón, palmas y taconeo.",
                               38416718ull, "995df08d03ae6f8489cddfd3112f86102ec82a3ef425dffc3bb3173cbb5db410",
                               "FreePats, Karoryfer Samples, Versilian Studios y AudioMasterTool", cc0, cc0Url,
                               "De dónde sale cada sonido, en LICENCIAS.txt."));

            // ---- Plugins VST3 (Windows 64 bits) ----------------------------------------------
            {
                ContentItem p;
                p.id = "dexed";
                p.name = "Dexed 1.1.1";
                p.category = "Plugins";
                p.description = "Sintetizador FM que emula el Yamaha DX7 (pianos eléctricos, bajos y campanas de los 80).";
                p.kind = ContentKind::pluginArchive;
                p.url = "https://github.com/asb2m10/dexed/releases/download/v1.1.1/Dexed-1.1.1-win.zip";
                p.homepage = "https://asb2m10.github.io/dexed/";
                p.sha256 = "567eabcfd15674aaae51ca8cbe30b003c6562aeb18ee5bef1f86249cbb3e319c";
                p.extractPrefixes = { "*.vst3/" };
                p.approxBytes = 12355520ull;
                p.author = "Pascal Gauthier y colaboradores";
                p.license = gpl3;
                p.licenseUrl = gpl3Url;
                p.use = F;
                p.licenseNotes = gplNote;
                p.recommended = true;
                c.push_back (std::move (p));
            }
            {
                ContentItem p;
                p.id = "dragonfly-reverb";
                p.name = "Dragonfly Reverb 3.2.10";
                p.category = "Plugins";
                p.description = "Cuatro reverbs de calidad (sala, plato, habitación y primeras reflexiones). Se usan como efecto en las pistas.";
                p.kind = ContentKind::pluginArchive;
                p.url = "https://github.com/michaelwillis/dragonfly-reverb/releases/download/3.2.10/dragonfly-reverb-3.2.10-win64.zip";
                p.homepage = "https://michaelwillis.github.io/dragonfly-reverb/";
                p.sha256 = "ca5f35f9dcd9a33f06490d3c92f04061a1a798cb81257d5ca5851bdda0824c66";
                p.extractPrefixes = { "*.vst3/" };
                p.approxBytes = 22447365ull;
                p.author = "Michael Willis y Rob van den Berg";
                p.license = gpl3;
                p.licenseUrl = gpl3Url;
                p.use = F;
                p.licenseNotes = gplNote;
                p.recommended = true;
                c.push_back (std::move (p));
            }
            {
                ContentItem p;
                p.id = "surge-xt";
                p.name = "Surge XT 1.3.4";
                p.category = "Plugins";
                p.description = "Sintetizador híbrido muy completo con miles de sonidos.";
                p.kind = ContentKind::pluginArchive;
                p.url = "https://github.com/surge-synthesizer/releases-xt/releases/download/1.3.4/surge-xt-win64-1.3.4-portable-install.zip";
                p.homepage = "https://surge-synthesizer.github.io/";
                p.sha256 = "a5f2376702ad218c0382640ed0c7b9ebb222ba2410a210879899c0f726859d8e";
                p.extractPrefixes = { "" };
                p.approxBytes = 301759660ull;
                p.author = "Surge Synth Team";
                p.license = gpl3;
                p.licenseUrl = gpl3Url;
                p.use = F;
                p.licenseNotes = gplNote;
                c.push_back (std::move (p));
            }

            return c;
        }
    }

    const std::vector<ContentItem>& contentCatalog()
    {
        static const std::vector<ContentItem> catalog = buildCatalog();
        return catalog;
    }

    const ContentItem* findContent (std::string_view id)
    {
        for (const auto& item : contentCatalog())
            if (item.id == id)
                return &item;
        return nullptr;
    }

    const ContentItem* findContentForFolder (std::string_view folderName)
    {
        if (const auto* item = findContent (folderName))
            return item;
        for (const auto& item : contentCatalog())
            if (std::find (item.aliases.begin(), item.aliases.end(), folderName) != item.aliases.end())
                return &item;
        return nullptr;
    }

    std::vector<std::string> equivalentContentIds (std::string_view folderName)
    {
        std::vector<std::string> names { std::string (folderName) };
        if (const auto* item = findContentForFolder (folderName))
        {
            auto all = item->aliases;
            all.insert (all.begin(), item->id);
            for (auto& name : all)
                if (name != folderName)
                    names.push_back (std::move (name));
        }
        return names;
    }

    const ContentItem* findContentForPlugin (std::string_view pluginName)
    {
        // La primera palabra del nombre basta para los que hay ("Dexed", "Surge XT", "Dragonfly Hall Reverb")
        const auto first = [] (std::string_view text) { return text.substr (0, text.find (' ')); };
        const auto wanted = first (pluginName);
        if (wanted.empty())
            return nullptr;
        for (const auto& item : contentCatalog())
            if (item.kind == ContentKind::pluginArchive && first (item.name) == wanted)
                return &item;
        return nullptr;
    }

    std::string codeloadZipUrl (std::string_view repository, std::string_view commit)
    {
        return std::string ("https://codeload.github.com/") + std::string (repository) + "/zip/" + std::string (commit);
    }

    bool isAllowedDownloadUrl (std::string_view url)
    {
        if (url.rfind ("https://", 0) == 0)
            return url.size() > 8;
        for (std::string_view host : { std::string_view ("http://127.0.0.1"), std::string_view ("http://localhost") })
        {
            if (url.rfind (host, 0) != 0 || url.size() == host.size())
                continue;
            auto rest = url.substr (host.size());
            if (rest.front() == ':')
            {
                // Puerto: solo cifras (evita "http://localhost:80@otro-sitio/")
                std::size_t digits = 1;
                while (digits < rest.size() && rest[digits] >= '0' && rest[digits] <= '9')
                    ++digits;
                if (digits == 1 || digits > 6)
                    continue;
                rest = rest.substr (digits);
            }
            if (rest.empty() || rest.front() == '/')
                return true;
        }
        return false;
    }

    bool isValidRepositoryName (std::string_view fullName)
    {
        const auto slash = fullName.find ('/');
        if (slash == std::string_view::npos || slash == 0 || slash + 1 >= fullName.size()
            || fullName.find ('/', slash + 1) != std::string_view::npos || fullName.size() > 140)
            return false;
        for (char ch : fullName)
        {
            const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')
                         || ch == '-' || ch == '_' || ch == '.' || ch == '/';
            if (! ok)
                return false;
        }
        const auto owner = fullName.substr (0, slash);
        const auto repo = fullName.substr (slash + 1);
        return owner != "." && owner != ".." && repo != "." && repo != ".." && fullName.find ("..") == std::string_view::npos;
    }

    bool isCommitHash (std::string_view text)
    {
        if (text.size() != 40)
            return false;
        return std::all_of (text.begin(), text.end(), [] (char ch)
        {
            return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f');
        });
    }

    std::string makeContentId (std::string_view text)
    {
        std::string id;
        for (char ch : text)
        {
            if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9'))
                id += ch;
            else if (ch >= 'A' && ch <= 'Z')
                id += static_cast<char> (ch - 'A' + 'a');
            else if (! id.empty() && id.back() != '-')
                id += '-';
            if (id.size() >= 60)
                break;
        }
        while (! id.empty() && id.back() == '-')
            id.pop_back();
        return id.empty() ? std::string ("contenido") : id;
    }

    LicenseUse licenseUseForSpdx (std::string_view spdx)
    {
        std::string s (spdx);
        std::transform (s.begin(), s.end(), s.begin(), [] (char ch) { return static_cast<char> (ch >= 'a' && ch <= 'z' ? ch - 'a' + 'A' : ch); });

        static const char* freeLicenses[] = { "CC0-1.0", "UNLICENSE", "MIT", "MIT-0", "0BSD", "BSD-2-CLAUSE", "BSD-3-CLAUSE",
                                              "ISC", "APACHE-2.0", "ZLIB", "WTFPL", "PDDL-1.0", "CC-PDDC" };
        for (const char* f : freeLicenses)
            if (s == f)
                return LicenseUse::free;

        if (s.rfind ("CC-BY-SA", 0) == 0 || s.rfind ("CC-BY-NC", 0) == 0 || s.rfind ("CC-BY-ND", 0) == 0)
            return LicenseUse::conditions;
        if (s.rfind ("CC-BY-", 0) == 0)
            return LicenseUse::attribution;
        if (s.find ("GPL") != std::string::npos || s.rfind ("MPL", 0) == 0 || s.rfind ("EPL", 0) == 0 || s.rfind ("CC-", 0) == 0)
            return LicenseUse::conditions;
        return LicenseUse::unknown;
    }

    std::optional<std::string> zipCommentFromTail (const std::uint8_t* tail, std::size_t size)
    {
        // Registro de fin de directorio central: firma PK\5\6, 22 bytes + comentario.
        if (tail == nullptr || size < 22)
            return std::nullopt;

        for (std::size_t i = size - 22 + 1; i-- > 0;)
        {
            if (tail[i] != 0x50 || tail[i + 1] != 0x4b || tail[i + 2] != 0x05 || tail[i + 3] != 0x06)
                continue;

            const std::size_t commentLength = static_cast<std::size_t> (tail[i + 20]) | (static_cast<std::size_t> (tail[i + 21]) << 8);
            if (i + 22 + commentLength != size)
                continue;   // firma dentro de los datos: no es el registro final

            return std::string (reinterpret_cast<const char*> (tail + i + 22), commentLength);
        }
        return std::nullopt;
    }

    std::string safeRelativePath (std::string_view entryName, bool stripTopFolder)
    {
        std::string path (entryName);
        std::replace (path.begin(), path.end(), '\\', '/');

        if (path.empty() || path.front() == '/' || path.find (':') != std::string::npos)
            return {};

        if (stripTopFolder)
        {
            const auto slash = path.find ('/');
            if (slash == std::string::npos)
                return {};
            path = path.substr (slash + 1);
        }

        // Comprobar cada componente
        std::string result;
        std::size_t start = 0;
        while (start <= path.size())
        {
            const auto end = std::min (path.find ('/', start), path.size());
            const auto part = path.substr (start, end - start);
            if (part == "..")
                return {};
            if (! part.empty() && part != ".")
            {
                if (! result.empty())
                    result += '/';
                result += part;
            }
            if (end == path.size())
                break;
            start = end + 1;
        }
        return result;
    }

    std::string formatBytes (std::uint64_t bytes)
    {
        char text[32];
        const double mb = static_cast<double> (bytes) / static_cast<double> (MB);
        if (mb >= 1000.0)
        {
            std::snprintf (text, sizeof (text), "%.1f GB", mb / 1024.0);
            for (auto* p = text; *p != 0; ++p)
                if (*p == '.')
                    *p = ',';
        }
        else
        {
            std::snprintf (text, sizeof (text), "%.0f MB", std::max (1.0, mb));
        }
        return text;
    }

    std::string attributionText (const ContentItem& item)
    {
        return item.name + " por " + item.author + " (" + item.license + ") - " + item.homepage;
    }
}

namespace amt::library
{
    std::string archiveTargetPath (const ContentItem& item, std::string_view entryName)
    {
        if (item.kind == ContentKind::sampleRepository)
            return safeRelativePath (entryName, true);
        if (item.kind == ContentKind::sampleArchive)
            return safeRelativePath (entryName, false);

        if (item.kind != ContentKind::pluginArchive)
            return {};

        const auto path = safeRelativePath (entryName, false);
        if (path.empty())
            return {};

        for (const auto& prefix : item.extractPrefixes)
        {
            if (prefix.empty())
                return path;

            if (prefix == "*.vst3/")
            {
                // Desde la carpeta .vst3 (paquete del plugin) en adelante
                std::size_t start = 0;
                while (start < path.size())
                {
                    const auto end = std::min (path.find ('/', start), path.size());
                    const auto part = std::string_view (path).substr (start, end - start);
                    if (part.size() > 5 && part.substr (part.size() - 5) == ".vst3")
                        return path.substr (start);
                    start = end + 1;
                }
                continue;
            }

            if (path.rfind (prefix, 0) == 0)
                return path;
        }
        return {};
    }
}
