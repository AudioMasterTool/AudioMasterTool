#include "TestFramework.h"

#include "support/ReportText.h"

#include <string>

using namespace amt::support;

namespace
{
    bool contains (const std::string& text, const std::string& what) { return text.find (what) != std::string::npos; }

    /** Deshace %XX para comprobar lo que llega al programa de correo. */
    std::string percentDecode (const std::string& text)
    {
        std::string out;
        for (std::size_t i = 0; i < text.size(); ++i)
        {
            if (text[i] == '%' && i + 2 < text.size())
            {
                out += static_cast<char> (std::stoi (text.substr (i + 1, 2), nullptr, 16));
                i += 2;
            }
            else
                out += text[i];
        }
        return out;
    }

    bool validUtf8 (const std::string& s)
    {
        for (std::size_t i = 0; i < s.size();)
        {
            const auto c = static_cast<unsigned char> (s[i]);
            std::size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
            if (n == 0 || i + n > s.size())
                return false;
            for (std::size_t k = 1; k < n; ++k)
                if ((static_cast<unsigned char> (s[i + k]) & 0xC0) != 0x80)
                    return false;
            i += n;
        }
        return true;
    }
}

TEST_CASE ("Informe: anonimizar rutas, usuario y equipo")
{
    const std::string log = "Abriendo C:\\Users\\Carlos\\Music\\canción.wav\n"
                            "Guardado en c:/users/carlos/Documents/AudioMasterTool/Proyectos/Demo\n"
                            "Equipo PORTATIL-CARLOS, usuario Carlos, CarlosB no es él\n"
                            "/home/carlos/AudioMasterTool/x.settings";
    const auto out = anonymize (log, { "C:\\Users\\Carlos", "/home/carlos/" }, "Carlos", "PORTATIL-CARLOS");
    CHECK (contains (out, "~\\Music\\canción.wav"));
    CHECK (contains (out, "~/Documents/AudioMasterTool/Proyectos/Demo"));
    CHECK (contains (out, "Equipo <equipo>, usuario <usuario>"));
    CHECK (contains (out, "CarlosB"));                       // solo palabras completas
    CHECK (contains (out, "~/AudioMasterTool/x.settings"));
    CHECK (! contains (out, "Users\\Carlos"));
    CHECK (! contains (out, "users/carlos"));
    CHECK (! contains (out, "PORTATIL"));
    // Nombres demasiado cortos no se tocan (estropearían el texto)
    CHECK (anonymize ("al abrir", {}, "al", "") == "al abrir");
}

TEST_CASE ("Informe: el equipo solo va si se marca")
{
    ReportInput in;
    in.version = "0.25.2";
    in.system = "Windows 11 (64 bits)";
    in.language = "es";
    in.description = "  Se cerró al exportar  ";
    in.log = "10:00:01 Inicio\n10:00:05 Página: estudio\n";
    in.hardware.cpu = "Intel Core i5";
    in.hardware.logicalCores = 8;
    in.hardware.physicalCores = 4;
    in.hardware.memoryMb = 16384;
    in.hardware.audioType = "ASIO";
    in.hardware.audioDevice = "Focusrite USB ASIO";
    in.hardware.sampleRate = 48000.0;
    in.hardware.bufferSize = 256;
    in.hardware.inputChannels = 2;
    in.hardware.outputChannels = 4;

    const auto without = buildReport (in);
    CHECK (contains (without, "Versión: 0.25.2"));
    CHECK (contains (without, "Se cerró al exportar\n"));
    CHECK (contains (without, "Página: estudio"));
    CHECK (! contains (without, "Intel"));
    CHECK (! contains (without, "Focusrite"));
    CHECK (! contains (without, "cerró de forma inesperada"));

    in.includeHardware = true;
    in.unexpectedClose = true;
    in.closeTime = "20-12-2026 15:01";
    in.crashDetails = "Excepción: std::bad_alloc";
    const auto with = buildReport (in);
    CHECK (contains (with, "Procesador: Intel Core i5 (8 núcleos, 4 físicos)"));
    CHECK (contains (with, "Memoria: 16.0 GB"));
    CHECK (contains (with, "Audio: ASIO · Focusrite USB ASIO, 48 kHz, 256 muestras, 2 entradas / 4 salidas"));
    CHECK (contains (with, "El programa se cerró de forma inesperada"));
    CHECK (contains (with, "std::bad_alloc"));

    ReportInput empty;
    CHECK (contains (buildReport (empty), "(sin descripción)"));
    CHECK (contains (buildReport (empty), "(vacío)"));
}

TEST_CASE ("Informe: direcciones de correo y de GitHub recortadas sin romper el texto")
{
    CHECK (percentEncode ("a b&c=ñ?") == "a%20b%26c%3D%C3%B1%3F");

    std::string body = "Informe de errores\n\nQué ha pasado: se cerró\n\n## Registro\n";
    for (int i = 0; i < 400; ++i)
        body += "10:00:" + std::to_string (i) + " línea de registro con acentos áéíóú\n";
    body += "ÚLTIMA LÍNEA";

    const auto mail = mailtoUrl ("sondela.soporte@gmail.com", "Informe de errores · 0.25.2", body, 1900);
    CHECK (mail.size() <= 1900);
    CHECK (mail.rfind ("mailto:sondela.soporte@gmail.com?subject=", 0) == 0);
    const auto mailBody = percentDecode (mail.substr (mail.find ("&body=") + 6));
    CHECK (validUtf8 (mailBody));
    CHECK (contains (mailBody, "Informe de errores"));       // principio
    CHECK (contains (mailBody, "ÚLTIMA LÍNEA"));             // y final
    CHECK (contains (mailBody, "[...]"));

    const auto issue = githubIssueUrl ("AudioMasterTool/AudioMasterTool", "Error: se cerró", body, 7000);
    CHECK (issue.size() <= 7000);
    CHECK (issue.rfind ("https://github.com/AudioMasterTool/AudioMasterTool/issues/new?title=", 0) == 0);
    CHECK (validUtf8 (percentDecode (issue.substr (issue.find ("&body=") + 6))));

    // Lo que cabe no se toca
    CHECK (fitEncoded ("corto", 100, "[...]") == "corto");
    const auto small = mailtoUrl ("a@b.c", "x", "hola", 1900);
    CHECK (percentDecode (small.substr (small.find ("&body=") + 6)) == "hola");
}

TEST_CASE ("Informe: final del registro")
{
    const std::string log = "uno\ndos\ntres\ncuatro\n\n";
    CHECK (tailOf (log, 2, 1000) == "tres\ncuatro");
    CHECK (tailOf (log, 10, 1000) == "uno\ndos\ntres\ncuatro");
    CHECK (tailOf (log, 0, 1000).empty());
    CHECK (tailOf ("áéíóú", 5, 5).size() <= 5);
    CHECK (validUtf8 (tailOf ("áéíóú", 5, 5)));
    CHECK (tailOf ("", 5, 5).empty());
}
