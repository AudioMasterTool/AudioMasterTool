#include "ui/Icons.h"
#include "ui/Drawing.h"

namespace amt::ui
{
    juce::Path iconPath (Icon icon)
    {
        juce::Path p;

        switch (icon)
        {
            case Icon::none:
                break;

            case Icon::home:
                p.startNewSubPath (3.0f, 11.5f);
                p.lineTo (12.0f, 3.5f);
                p.lineTo (21.0f, 11.5f);
                p.startNewSubPath (5.5f, 9.5f);
                p.lineTo (5.5f, 20.5f);
                p.lineTo (18.5f, 20.5f);
                p.lineTo (18.5f, 9.5f);
                p.startNewSubPath (10.0f, 20.5f);
                p.lineTo (10.0f, 14.5f);
                p.lineTo (14.0f, 14.5f);
                p.lineTo (14.0f, 20.5f);
                break;

            case Icon::metronome:
                p.startNewSubPath (9.0f, 3.0f);
                p.lineTo (15.0f, 3.0f);
                p.lineTo (19.5f, 21.0f);
                p.lineTo (4.5f, 21.0f);
                p.closeSubPath();
                p.startNewSubPath (6.0f, 16.5f);
                p.lineTo (18.0f, 16.5f);
                p.startNewSubPath (12.0f, 16.5f);
                p.lineTo (17.5f, 6.0f);
                p.addEllipse (14.2f, 8.2f, 3.0f, 3.0f);
                break;

            case Icon::tuner:
                p.startNewSubPath (8.5f, 3.0f);
                p.lineTo (8.5f, 10.0f);
                p.quadraticTo (8.5f, 14.0f, 12.0f, 14.0f);
                p.quadraticTo (15.5f, 14.0f, 15.5f, 10.0f);
                p.lineTo (15.5f, 3.0f);
                p.startNewSubPath (12.0f, 14.0f);
                p.lineTo (12.0f, 21.0f);
                p.startNewSubPath (4.0f, 6.0f);
                p.quadraticTo (2.5f, 8.5f, 4.0f, 11.0f);
                p.startNewSubPath (20.0f, 6.0f);
                p.quadraticTo (21.5f, 8.5f, 20.0f, 11.0f);
                break;

            case Icon::converter:
                p.startNewSubPath (4.0f, 8.0f);
                p.lineTo (18.0f, 8.0f);
                p.startNewSubPath (14.5f, 4.5f);
                p.lineTo (18.0f, 8.0f);
                p.lineTo (14.5f, 11.5f);
                p.startNewSubPath (20.0f, 16.0f);
                p.lineTo (6.0f, 16.0f);
                p.startNewSubPath (9.5f, 12.5f);
                p.lineTo (6.0f, 16.0f);
                p.lineTo (9.5f, 19.5f);
                break;

            case Icon::sliders:
                p.startNewSubPath (6.0f, 3.5f);  p.lineTo (6.0f, 20.5f);
                p.startNewSubPath (12.0f, 3.5f); p.lineTo (12.0f, 20.5f);
                p.startNewSubPath (18.0f, 3.5f); p.lineTo (18.0f, 20.5f);
                p.addRoundedRectangle (3.5f, 13.0f, 5.0f, 3.5f, 1.0f);
                p.addRoundedRectangle (9.5f, 6.5f, 5.0f, 3.5f, 1.0f);
                p.addRoundedRectangle (15.5f, 11.0f, 5.0f, 3.5f, 1.0f);
                break;

            case Icon::chevronLeft:
                p.startNewSubPath (15.0f, 5.0f);
                p.lineTo (8.0f, 12.0f);
                p.lineTo (15.0f, 19.0f);
                break;

            case Icon::chevronRight:
                p.startNewSubPath (9.0f, 5.0f);
                p.lineTo (16.0f, 12.0f);
                p.lineTo (9.0f, 19.0f);
                break;

            case Icon::plus:
                p.startNewSubPath (12.0f, 5.0f);
                p.lineTo (12.0f, 19.0f);
                p.startNewSubPath (5.0f, 12.0f);
                p.lineTo (19.0f, 12.0f);
                break;

            case Icon::folder:
                p.startNewSubPath (3.0f, 6.5f);
                p.lineTo (9.5f, 6.5f);
                p.lineTo (11.5f, 8.5f);
                p.lineTo (21.0f, 8.5f);
                p.lineTo (21.0f, 19.0f);
                p.lineTo (3.0f, 19.0f);
                p.closeSubPath();
                break;

            case Icon::remove:
                p.startNewSubPath (6.5f, 6.5f);
                p.lineTo (17.5f, 17.5f);
                p.startNewSubPath (17.5f, 6.5f);
                p.lineTo (6.5f, 17.5f);
                break;

            case Icon::trash:
                p.startNewSubPath (4.5f, 7.0f);
                p.lineTo (19.5f, 7.0f);
                p.startNewSubPath (9.5f, 7.0f);
                p.lineTo (9.5f, 4.0f);
                p.lineTo (14.5f, 4.0f);
                p.lineTo (14.5f, 7.0f);
                p.startNewSubPath (6.5f, 7.0f);
                p.lineTo (7.5f, 20.0f);
                p.lineTo (16.5f, 20.0f);
                p.lineTo (17.5f, 7.0f);
                break;

            case Icon::play:
                p.startNewSubPath (7.0f, 4.5f);
                p.lineTo (19.5f, 12.0f);
                p.lineTo (7.0f, 19.5f);
                p.closeSubPath();
                break;

            case Icon::stop:
                p.addRoundedRectangle (6.0f, 6.0f, 12.0f, 12.0f, 1.5f);
                break;

            case Icon::tap:
                p.addEllipse (9.5f, 9.5f, 5.0f, 5.0f);
                p.addCentredArc (12.0f, 12.0f, 6.5f, 6.5f, 0.0f, -2.2f, -0.9f, true);
                p.addCentredArc (12.0f, 12.0f, 6.5f, 6.5f, 0.0f, 0.9f, 2.2f, true);
                p.addCentredArc (12.0f, 12.0f, 9.5f, 9.5f, 0.0f, -2.3f, -0.8f, true);
                p.addCentredArc (12.0f, 12.0f, 9.5f, 9.5f, 0.0f, 0.8f, 2.3f, true);
                break;

            case Icon::gear:
                p = makeGearPath ({ 12.0f, 12.0f }, 9.5f, 8, 0.22f, 0.32f);
                break;

            case Icon::plug:   // conector USB / jack
                p.addRoundedRectangle (7.0f, 3.0f, 10.0f, 9.0f, 1.5f);
                p.startNewSubPath (9.5f, 3.0f);  p.lineTo (9.5f, 6.0f);
                p.startNewSubPath (14.5f, 3.0f); p.lineTo (14.5f, 6.0f);
                p.startNewSubPath (9.0f, 12.0f);
                p.lineTo (9.0f, 15.0f);
                p.quadraticTo (9.0f, 17.0f, 12.0f, 17.0f);
                p.quadraticTo (15.0f, 17.0f, 15.0f, 15.0f);
                p.lineTo (15.0f, 12.0f);
                p.startNewSubPath (12.0f, 17.0f);
                p.lineTo (12.0f, 21.0f);
                break;

            case Icon::piano:
                p.addRoundedRectangle (3.0f, 5.0f, 18.0f, 14.0f, 1.5f);
                p.startNewSubPath (7.5f, 19.0f);  p.lineTo (7.5f, 13.0f);
                p.startNewSubPath (12.0f, 19.0f); p.lineTo (12.0f, 13.0f);
                p.startNewSubPath (16.5f, 19.0f); p.lineTo (16.5f, 13.0f);
                p.addRectangle (6.3f, 5.0f, 2.4f, 8.0f);
                p.addRectangle (10.8f, 5.0f, 2.4f, 8.0f);
                p.addRectangle (15.3f, 5.0f, 2.4f, 8.0f);
                break;

            case Icon::star:
            case Icon::starFilled:
                p.addStar ({ 12.0f, 12.5f }, 5, 4.2f, 9.5f, 0.0f);
                break;

            case Icon::search:
                p.addEllipse (4.0f, 4.0f, 11.5f, 11.5f);
                p.startNewSubPath (14.0f, 14.0f);
                p.lineTo (20.0f, 20.0f);
                break;

            case Icon::refresh:
                p.addCentredArc (12.0f, 12.0f, 7.5f, 7.5f, 0.0f, 0.5f, 5.6f, true);
                p.startNewSubPath (16.5f, 3.5f);
                p.lineTo (17.4f, 7.9f);
                p.lineTo (13.0f, 8.6f);
                break;

            case Icon::window:
                p.addRoundedRectangle (3.5f, 4.5f, 17.0f, 15.0f, 1.5f);
                p.startNewSubPath (3.5f, 8.5f);
                p.lineTo (20.5f, 8.5f);
                p.startNewSubPath (11.0f, 12.0f);
                p.lineTo (16.0f, 12.0f);
                p.lineTo (16.0f, 17.0f);
                p.startNewSubPath (16.0f, 12.0f);
                p.lineTo (10.0f, 18.0f);
                break;

            case Icon::speaker:
                p.startNewSubPath (4.0f, 9.5f);
                p.lineTo (8.0f, 9.5f);
                p.lineTo (13.0f, 5.0f);
                p.lineTo (13.0f, 19.0f);
                p.lineTo (8.0f, 14.5f);
                p.lineTo (4.0f, 14.5f);
                p.closeSubPath();
                p.startNewSubPath (19.0f, 9.0f);
                p.lineTo (16.0f, 15.0f);
                p.startNewSubPath (16.0f, 9.0f);
                p.lineTo (19.0f, 15.0f);
                break;

            case Icon::sound:
                p.startNewSubPath (4.0f, 9.5f);
                p.lineTo (8.0f, 9.5f);
                p.lineTo (13.0f, 5.0f);
                p.lineTo (13.0f, 19.0f);
                p.lineTo (8.0f, 14.5f);
                p.lineTo (4.0f, 14.5f);
                p.closeSubPath();
                p.addCentredArc (13.0f, 12.0f, 4.0f, 4.0f, 0.0f, 0.6f, 2.5f, true);
                p.addCentredArc (13.0f, 12.0f, 7.5f, 7.5f, 0.0f, 0.6f, 2.5f, true);
                break;

            case Icon::record:
                p.addEllipse (5.5f, 5.5f, 13.0f, 13.0f);
                break;

            case Icon::studio:
                // Mesa de mezclas: tres faders
                for (float x : { 6.0f, 12.0f, 18.0f })
                {
                    p.startNewSubPath (x, 3.5f);
                    p.lineTo (x, 20.5f);
                }
                p.addRoundedRectangle (4.0f, 13.0f, 4.0f, 3.0f, 0.8f);
                p.addRoundedRectangle (10.0f, 6.5f, 4.0f, 3.0f, 0.8f);
                p.addRoundedRectangle (16.0f, 10.5f, 4.0f, 3.0f, 0.8f);
                break;

            case Icon::pedal:
                p.addRoundedRectangle (5.0f, 3.0f, 14.0f, 18.0f, 2.0f);
                p.addEllipse (9.0f, 6.0f, 6.0f, 6.0f);
                p.addEllipse (10.5f, 15.0f, 3.0f, 3.0f);
                break;

            case Icon::download:
                p.startNewSubPath (12.0f, 3.5f);
                p.lineTo (12.0f, 15.0f);
                p.startNewSubPath (7.0f, 10.5f);
                p.lineTo (12.0f, 15.5f);
                p.lineTo (17.0f, 10.5f);
                p.startNewSubPath (4.0f, 16.0f);
                p.lineTo (4.0f, 20.0f);
                p.lineTo (20.0f, 20.0f);
                p.lineTo (20.0f, 16.0f);
                break;

            case Icon::stems:
                // cuatro pistas de distinta longitud, como un separador de capas
                p.startNewSubPath (3.5f, 5.0f);   p.lineTo (20.5f, 5.0f);
                p.startNewSubPath (3.5f, 10.0f);  p.lineTo (15.0f, 10.0f);
                p.startNewSubPath (3.5f, 15.0f);  p.lineTo (18.0f, 15.0f);
                p.startNewSubPath (3.5f, 20.0f);  p.lineTo (11.5f, 20.0f);
                p.addEllipse (17.0f, 8.0f, 4.0f, 4.0f);
                p.addEllipse (14.5f, 18.0f, 4.0f, 4.0f);
                break;

            case Icon::mic:
                p.addRoundedRectangle (9.0f, 3.0f, 6.0f, 11.0f, 3.0f);
                p.startNewSubPath (6.0f, 11.0f);
                p.cubicTo (6.0f, 18.0f, 18.0f, 18.0f, 18.0f, 11.0f);
                p.startNewSubPath (12.0f, 17.0f); p.lineTo (12.0f, 21.0f);
                p.startNewSubPath (8.5f, 21.0f);  p.lineTo (15.5f, 21.0f);
                break;

            case Icon::undo:
                p.startNewSubPath (8.0f, 9.0f);
                p.cubicTo (12.0f, 5.0f, 20.0f, 6.0f, 20.0f, 13.0f);
                p.cubicTo (20.0f, 17.0f, 17.0f, 19.0f, 13.0f, 19.0f);
                p.startNewSubPath (8.0f, 4.0f);
                p.lineTo (8.0f, 9.0f);
                p.lineTo (13.0f, 9.0f);
                break;

            case Icon::redo:
                p.startNewSubPath (16.0f, 9.0f);
                p.cubicTo (12.0f, 5.0f, 4.0f, 6.0f, 4.0f, 13.0f);
                p.cubicTo (4.0f, 17.0f, 7.0f, 19.0f, 11.0f, 19.0f);
                p.startNewSubPath (16.0f, 4.0f);
                p.lineTo (16.0f, 9.0f);
                p.lineTo (11.0f, 9.0f);
                break;

            case Icon::loop:
                p.startNewSubPath (5.0f, 13.0f);
                p.lineTo (5.0f, 10.0f);
                p.cubicTo (5.0f, 8.0f, 6.5f, 7.0f, 8.5f, 7.0f);
                p.lineTo (18.0f, 7.0f);
                p.startNewSubPath (15.0f, 4.0f); p.lineTo (18.0f, 7.0f); p.lineTo (15.0f, 10.0f);
                p.startNewSubPath (19.0f, 11.0f);
                p.lineTo (19.0f, 14.0f);
                p.cubicTo (19.0f, 16.0f, 17.5f, 17.0f, 15.5f, 17.0f);
                p.lineTo (6.0f, 17.0f);
                p.startNewSubPath (9.0f, 14.0f); p.lineTo (6.0f, 17.0f); p.lineTo (9.0f, 20.0f);
                break;

            case Icon::master:
                p.startNewSubPath (5.0f, 4.0f);  p.lineTo (5.0f, 20.0f);
                p.startNewSubPath (12.0f, 4.0f); p.lineTo (12.0f, 20.0f);
                p.startNewSubPath (19.0f, 4.0f); p.lineTo (19.0f, 20.0f);
                p.addRoundedRectangle (3.0f, 13.0f, 4.0f, 3.0f, 1.0f);
                p.addRoundedRectangle (10.0f, 7.0f, 4.0f, 3.0f, 1.0f);
                p.addRoundedRectangle (17.0f, 11.0f, 4.0f, 3.0f, 1.0f);
                break;

            case Icon::mastering:
                // Medidor de aguja con su escala
                p.addCentredArc (12.0f, 17.0f, 9.0f, 9.0f, 0.0f, -1.2f, 1.2f, true);
                p.startNewSubPath (12.0f, 17.0f);
                p.lineTo (17.0f, 9.5f);
                p.startNewSubPath (4.5f, 20.0f);
                p.lineTo (19.5f, 20.0f);
                p.startNewSubPath (5.2f, 11.0f); p.lineTo (6.6f, 12.0f);
                p.startNewSubPath (12.0f, 7.0f); p.lineTo (12.0f, 8.8f);
                p.startNewSubPath (18.8f, 11.0f); p.lineTo (17.4f, 12.0f);
                break;

            case Icon::pause:
                p.addRoundedRectangle (6.0f, 5.0f, 4.0f, 14.0f, 1.0f);
                p.addRoundedRectangle (14.0f, 5.0f, 4.0f, 14.0f, 1.0f);
                break;

            case Icon::dj:
                // Dos platos y un crossfader
                p.addEllipse (1.5f, 4.0f, 9.0f, 9.0f);
                p.addEllipse (4.8f, 7.3f, 2.4f, 2.4f);
                p.addEllipse (13.5f, 4.0f, 9.0f, 9.0f);
                p.addEllipse (16.8f, 7.3f, 2.4f, 2.4f);
                p.startNewSubPath (4.0f, 18.5f);
                p.lineTo (20.0f, 18.5f);
                p.addRoundedRectangle (10.0f, 16.0f, 4.0f, 5.0f, 1.0f);
                break;

            case Icon::cursor:
                p.startNewSubPath (6.0f, 3.0f);
                p.lineTo (18.5f, 13.0f);
                p.lineTo (12.5f, 13.8f);
                p.lineTo (15.8f, 20.2f);
                p.lineTo (13.0f, 21.5f);
                p.lineTo (9.8f, 15.0f);
                p.lineTo (6.0f, 18.8f);
                p.closeSubPath();
                break;

            case Icon::ripple:
                // Un borde y dos tomas que se acercan a él
                p.startNewSubPath (4.0f, 5.0f);
                p.lineTo (4.0f, 19.0f);
                p.addRectangle (15.0f, 8.0f, 6.0f, 8.0f);
                p.startNewSubPath (13.0f, 12.0f);
                p.lineTo (7.0f, 12.0f);
                p.startNewSubPath (9.8f, 9.2f);
                p.lineTo (7.0f, 12.0f);
                p.lineTo (9.8f, 14.8f);
                break;

            case Icon::range:
                // El cursor de texto: selecciona tramos
                for (const float x : { 6.0f, 18.0f })
                {
                    p.startNewSubPath (x, 5.0f);
                    p.lineTo (x, 19.0f);
                    p.startNewSubPath (x - 2.5f, 5.0f);
                    p.lineTo (x + 2.5f, 5.0f);
                    p.startNewSubPath (x - 2.5f, 19.0f);
                    p.lineTo (x + 2.5f, 19.0f);
                }
                p.startNewSubPath (9.0f, 12.0f);
                p.lineTo (15.0f, 12.0f);
                break;

            case Icon::cut:
                p.addEllipse (3.0f, 15.0f, 5.5f, 5.5f);
                p.addEllipse (15.5f, 15.0f, 5.5f, 5.5f);
                p.startNewSubPath (7.3f, 15.6f);
                p.lineTo (16.5f, 3.0f);
                p.startNewSubPath (16.7f, 15.6f);
                p.lineTo (7.5f, 3.0f);
                break;

            case Icon::eraser:
                p.startNewSubPath (9.0f, 20.0f);
                p.lineTo (3.5f, 14.5f);
                p.lineTo (14.0f, 4.0f);
                p.lineTo (20.5f, 10.5f);
                p.lineTo (11.0f, 20.0f);
                p.closeSubPath();
                p.startNewSubPath (8.5f, 9.5f);
                p.lineTo (15.0f, 16.0f);
                p.startNewSubPath (11.0f, 20.0f);
                p.lineTo (21.0f, 20.0f);
                break;

            case Icon::pencil:
                p.startNewSubPath (4.0f, 20.0f);
                p.lineTo (5.2f, 15.0f);
                p.lineTo (16.5f, 3.7f);
                p.lineTo (20.3f, 7.5f);
                p.lineTo (9.0f, 18.8f);
                p.closeSubPath();
                p.startNewSubPath (13.8f, 6.4f);
                p.lineTo (17.6f, 10.2f);
                break;

            case Icon::magnet:
                p.startNewSubPath (5.0f, 4.0f);
                p.lineTo (5.0f, 12.5f);
                p.addCentredArc (12.0f, 12.5f, 7.0f, 7.0f, 0.0f, -juce::MathConstants<float>::halfPi, -juce::MathConstants<float>::pi * 1.5f);
                p.lineTo (19.0f, 4.0f);
                p.lineTo (15.0f, 4.0f);
                p.lineTo (15.0f, 12.5f);
                p.addCentredArc (12.0f, 12.5f, 3.0f, 3.0f, 0.0f, juce::MathConstants<float>::halfPi, juce::MathConstants<float>::pi * 1.5f);
                p.lineTo (9.0f, 4.0f);
                p.closeSubPath();
                p.startNewSubPath (5.0f, 8.0f);
                p.lineTo (9.0f, 8.0f);
                p.startNewSubPath (15.0f, 8.0f);
                p.lineTo (19.0f, 8.0f);
                break;

            case Icon::mixer:
                for (int i = 0; i < 3; ++i)
                {
                    const float x = 5.0f + 7.0f * static_cast<float> (i);
                    const float y = i == 0 ? 13.0f : i == 1 ? 7.0f : 10.0f;
                    p.startNewSubPath (x, 3.0f);
                    p.lineTo (x, y);
                    p.startNewSubPath (x, y + 4.0f);
                    p.lineTo (x, 21.0f);
                    p.addRoundedRectangle (x - 2.5f, y, 5.0f, 4.0f, 1.0f);
                }
                break;

            case Icon::sidePanel:
                p.addRoundedRectangle (3.0f, 4.0f, 18.0f, 16.0f, 2.0f);
                p.startNewSubPath (14.5f, 4.0f);
                p.lineTo (14.5f, 20.0f);
                p.startNewSubPath (16.8f, 8.0f);
                p.lineTo (18.8f, 8.0f);
                p.startNewSubPath (16.8f, 11.5f);
                p.lineTo (18.8f, 11.5f);
                break;

            case Icon::learn:
                // Birrete: el tablero, la copa y la borla
                p.startNewSubPath (12.0f, 4.0f);
                p.lineTo (22.0f, 9.0f);
                p.lineTo (12.0f, 14.0f);
                p.lineTo (2.0f, 9.0f);
                p.closeSubPath();
                p.startNewSubPath (6.0f, 11.0f);
                p.lineTo (6.0f, 16.5f);
                p.quadraticTo (12.0f, 20.5f, 18.0f, 16.5f);
                p.lineTo (18.0f, 11.0f);
                p.startNewSubPath (22.0f, 9.0f);
                p.lineTo (22.0f, 15.5f);
                break;

            case Icon::tag:
                // Etiqueta colgante con su agujero y una nota
                p.startNewSubPath (3.0f, 4.5f);
                p.lineTo (12.0f, 4.5f);
                p.lineTo (21.0f, 13.5f);
                p.lineTo (12.5f, 22.0f);
                p.lineTo (3.0f, 12.5f);
                p.closeSubPath();
                p.addEllipse (6.0f, 7.5f, 3.0f, 3.0f);
                p.addEllipse (10.5f, 15.0f, 3.0f, 2.4f);
                p.startNewSubPath (13.5f, 16.2f);
                p.lineTo (14.8f, 10.8f);
                p.lineTo (17.0f, 12.0f);
                break;

            case Icon::compose:
                // Corchea sobre un pentagrama corto y un lápiz
                for (int i = 0; i < 3; ++i)
                {
                    p.startNewSubPath (2.0f, 7.0f + 4.0f * static_cast<float> (i));
                    p.lineTo (13.0f, 7.0f + 4.0f * static_cast<float> (i));
                }
                p.addEllipse (5.0f, 14.0f, 4.5f, 3.5f);
                p.startNewSubPath (9.5f, 15.5f);
                p.lineTo (9.5f, 4.0f);
                p.quadraticTo (11.5f, 6.0f, 13.0f, 7.5f);
                p.startNewSubPath (15.0f, 21.0f);
                p.lineTo (21.0f, 9.0f);
                p.lineTo (22.5f, 10.0f);
                p.lineTo (16.5f, 22.0f);
                p.closeSubPath();
                break;

            case Icon::editor:
                // Onda con un tramo marcado entre dos corchetes
                p.startNewSubPath (2.0f, 12.0f);
                p.lineTo (4.0f, 12.0f);
                p.lineTo (5.5f, 7.0f);
                p.lineTo (7.0f, 17.0f);
                p.lineTo (8.5f, 9.0f);
                p.lineTo (10.0f, 15.0f);
                p.lineTo (11.5f, 10.0f);
                p.lineTo (13.0f, 14.0f);
                p.lineTo (14.5f, 8.0f);
                p.lineTo (16.0f, 16.0f);
                p.lineTo (17.5f, 11.0f);
                p.lineTo (19.0f, 12.0f);
                p.lineTo (22.0f, 12.0f);
                p.startNewSubPath (9.0f, 3.0f);  p.lineTo (7.5f, 3.0f);  p.lineTo (7.5f, 21.0f); p.lineTo (9.0f, 21.0f);
                p.startNewSubPath (15.0f, 3.0f); p.lineTo (16.5f, 3.0f); p.lineTo (16.5f, 21.0f); p.lineTo (15.0f, 21.0f);
                break;

            case Icon::analysis:
                // Onda con una lupa encima
                p.startNewSubPath (2.0f, 13.0f);
                p.lineTo (4.0f, 13.0f);
                p.lineTo (5.5f, 8.0f);
                p.lineTo (7.5f, 18.0f);
                p.lineTo (9.0f, 11.0f);
                p.lineTo (10.0f, 13.0f);
                p.addEllipse (10.0f, 4.0f, 10.0f, 10.0f);
                p.startNewSubPath (18.5f, 12.5f);
                p.lineTo (22.0f, 16.0f);
                p.startNewSubPath (13.0f, 9.0f);
                p.lineTo (14.0f, 7.0f);
                p.lineTo (15.0f, 11.0f);
                p.lineTo (16.5f, 8.5f);
                p.lineTo (17.0f, 9.0f);
                break;

            case Icon::help:
                p.addEllipse (3.0f, 3.0f, 18.0f, 18.0f);
                p.startNewSubPath (9.3f, 9.5f);
                p.cubicTo (9.3f, 6.2f, 14.7f, 6.2f, 14.7f, 9.5f);
                p.cubicTo (14.7f, 11.6f, 12.0f, 11.8f, 12.0f, 14.2f);
                p.addEllipse (11.2f, 16.3f, 1.6f, 1.6f);
                break;

            case Icon::globe:
                p.addEllipse (3.0f, 3.0f, 18.0f, 18.0f);
                p.addEllipse (8.0f, 3.0f, 8.0f, 18.0f);
                p.startNewSubPath (3.0f, 12.0f);  p.lineTo (21.0f, 12.0f);
                p.startNewSubPath (4.5f, 7.5f);   p.lineTo (19.5f, 7.5f);
                p.startNewSubPath (4.5f, 16.5f);  p.lineTo (19.5f, 16.5f);
                break;

            case Icon::upload:
                p.startNewSubPath (12.0f, 15.5f);
                p.lineTo (12.0f, 4.0f);
                p.startNewSubPath (7.0f, 9.0f);
                p.lineTo (12.0f, 4.0f);
                p.lineTo (17.0f, 9.0f);
                p.startNewSubPath (4.0f, 16.0f);
                p.lineTo (4.0f, 20.0f);
                p.lineTo (20.0f, 20.0f);
                p.lineTo (20.0f, 16.0f);
                break;

            case Icon::library:
                p.addRoundedRectangle (3.5f, 4.0f, 4.0f, 16.0f, 0.8f);
                p.addRoundedRectangle (9.0f, 4.0f, 4.0f, 16.0f, 0.8f);
                p.startNewSubPath (15.0f, 5.5f);
                p.lineTo (18.5f, 4.5f);
                p.lineTo (21.5f, 19.0f);
                p.lineTo (18.0f, 20.0f);
                p.closeSubPath();
                break;

            case Icon::save:
                p.startNewSubPath (4.0f, 4.0f);
                p.lineTo (16.5f, 4.0f);
                p.lineTo (20.0f, 7.5f);
                p.lineTo (20.0f, 20.0f);
                p.lineTo (4.0f, 20.0f);
                p.closeSubPath();
                p.addRectangle (8.0f, 4.0f, 7.0f, 5.0f);
                p.addRectangle (7.0f, 13.0f, 10.0f, 7.0f);
                break;

            case Icon::open:
                p.startNewSubPath (3.0f, 19.0f);
                p.lineTo (3.0f, 5.0f);
                p.lineTo (9.0f, 5.0f);
                p.lineTo (11.0f, 7.5f);
                p.lineTo (18.0f, 7.5f);
                p.lineTo (18.0f, 10.5f);
                p.startNewSubPath (3.0f, 19.0f);
                p.lineTo (6.5f, 10.5f);
                p.lineTo (21.5f, 10.5f);
                p.lineTo (18.0f, 19.0f);
                p.closeSubPath();
                break;

            case Icon::drum:
                p.addEllipse (4.0f, 8.0f, 16.0f, 5.0f);
                p.startNewSubPath (4.0f, 10.5f);
                p.lineTo (4.0f, 17.0f);
                p.quadraticTo (12.0f, 22.0f, 20.0f, 17.0f);
                p.lineTo (20.0f, 10.5f);
                p.startNewSubPath (9.0f, 2.5f);
                p.lineTo (12.5f, 9.0f);
                p.startNewSubPath (17.5f, 2.5f);
                p.lineTo (14.0f, 9.0f);
                break;

            case Icon::score:
                for (float y : { 6.0f, 9.5f, 13.0f, 16.5f, 20.0f })
                {
                    p.startNewSubPath (2.0f, y);
                    p.lineTo (22.0f, y);
                }
                p.addEllipse (6.0f, 15.0f, 5.5f, 4.0f);
                p.startNewSubPath (11.5f, 17.0f);
                p.lineTo (11.5f, 3.0f);
                p.quadraticTo (14.0f, 6.0f, 17.0f, 6.5f);
                break;

            case Icon::practice:
                // Onda con una flecha de repetición encima
                p.startNewSubPath (2.0f, 16.0f);
                p.lineTo (5.0f, 16.0f);
                p.lineTo (7.0f, 11.0f);
                p.lineTo (10.0f, 21.0f);
                p.lineTo (13.0f, 12.0f);
                p.lineTo (16.0f, 19.0f);
                p.lineTo (18.0f, 16.0f);
                p.lineTo (22.0f, 16.0f);
                p.startNewSubPath (5.0f, 7.0f);
                p.cubicTo (7.0f, 2.5f, 17.0f, 2.5f, 19.0f, 7.0f);
                p.startNewSubPath (19.0f, 7.0f);
                p.lineTo (19.5f, 3.5f);
                p.startNewSubPath (19.0f, 7.0f);
                p.lineTo (15.8f, 6.0f);
                break;

            case Icon::headphones:
                p.startNewSubPath (4.0f, 15.0f);
                p.lineTo (4.0f, 12.0f);
                p.cubicTo (4.0f, 2.0f, 20.0f, 2.0f, 20.0f, 12.0f);
                p.lineTo (20.0f, 15.0f);
                p.addRoundedRectangle (3.0f, 13.5f, 4.5f, 7.0f, 1.5f);
                p.addRoundedRectangle (16.5f, 13.5f, 4.5f, 7.0f, 1.5f);
                break;
        }

        return p;
    }

    bool isFilledIcon (Icon icon)
    {
        return icon == Icon::play || icon == Icon::stop || icon == Icon::pause || icon == Icon::starFilled || icon == Icon::record;
    }

    void drawIcon (juce::Graphics& g, Icon icon, juce::Rectangle<float> area, juce::Colour colour, float strokeWidth)
    {
        if (icon == Icon::none || area.isEmpty())
            return;

        auto path = iconPath (icon);
        const float scale = juce::jmin (area.getWidth(), area.getHeight()) / 24.0f;
        const auto box = juce::Rectangle<float> (24.0f * scale, 24.0f * scale).withCentre (area.getCentre());
        path.applyTransform (juce::AffineTransform::scale (scale).translated (box.getX(), box.getY()));

        g.setColour (colour);
        if (isFilledIcon (icon))
            g.fillPath (path);
        else
            g.strokePath (path, juce::PathStrokeType (strokeWidth * juce::jmax (0.75f, scale),
                                                      juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}
