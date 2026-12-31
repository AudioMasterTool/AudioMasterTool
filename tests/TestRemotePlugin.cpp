// Plugins en un proceso aparte, con un VST3 de verdad (tests/plugin). Este mismo programa hace de los dos procesos.
#include "TestFramework.h"
#include "plugins/PluginWorker.h"
#include "plugins/PluginLayout.h"
#include "plugins/RemotePlugin.h"
#include "plugins/SongPlayHead.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using amt::plugins::RemotePlugin;

namespace
{
    bool waitUntil (const std::function<bool()>& ready, int milliseconds)
    {
        const auto end = juce::Time::getMillisecondCounter() + static_cast<juce::uint32> (milliseconds);
        while (! ready() && juce::Time::getMillisecondCounter() < end)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
        return ready();
    }

    juce::PluginDescription describe()
    {
        juce::VST3PluginFormat format;
        juce::OwnedArray<juce::PluginDescription> found;
        format.findAllTypesForFile (found, juce::File (juce::String::fromUTF8 (AMT_TEST_PLUGIN)).getFullPathName());
        return found.isEmpty() ? juce::PluginDescription() : *found[0];
    }

    std::unique_ptr<RemotePlugin> open (int block = 256)
    {
        std::unique_ptr<juce::AudioPluginInstance> made;
        juce::String error;
        bool done = false;
        RemotePlugin::create (describe(), 48000.0, block, [&] (std::unique_ptr<juce::AudioPluginInstance> p, const juce::String& e)
        {
            made = std::move (p);
            error = e;
            done = true;
        });
        waitUntil ([&] { return done; }, 60000);
        if (error.isNotEmpty())
            std::cout << error << "\n";
        if (made != nullptr)
            made->prepareToPlay (48000.0, block);
        return std::unique_ptr<RemotePlugin> (dynamic_cast<RemotePlugin*> (made.release()));
    }

    juce::AudioProcessorParameter* param (RemotePlugin& p, const juce::String& name)
    {
        for (auto* x : p.getParameters())
            if (x->getName (50) == name)
                return x;
        return nullptr;
    }

    /** Un bloque a 0,8; devuelve el valor que sale (−1 si no es el mismo en todo el bloque). */
    float pass (RemotePlugin& p, int samples = 256)
    {
        juce::AudioBuffer<float> audio (2, samples);
        for (int c = 0; c < 2; ++c)
            juce::FloatVectorOperations::fill (audio.getWritePointer (c), 0.8f, samples);
        juce::MidiBuffer midi;
        p.processBlock (audio, midi);
        const auto range = juce::FloatVectorOperations::findMinAndMax (audio.getReadPointer (1), samples);
        return range.getLength() < 1.0e-6f ? range.getStart() : -1.0f;
    }

    bool near (float a, float b) { return std::abs (a - b) < 1.0e-4f; }

    /** Lo que haría la tarjeta de sonido: otro hilo, que no espera. */
    void onAudioThread (const std::function<void()>& work)
    {
        std::thread ([&] { RemotePlugin::markAudioThread(); work(); }).join();
    }

    struct Troubles
    {
        juce::StringArray list;
        Troubles()  { RemotePlugin::setTroubleHandler ([this] (const juce::String& name, const juce::String& what) { list.add (name + ": " + what); }); }
        ~Troubles() { RemotePlugin::setTroubleHandler ({}); }
    };
}

TEST_CASE ("Plugin aparte: suena igual que uno de dentro")
{
    auto p = open();
    CHECK (p != nullptr);
    if (p == nullptr) return;
    CHECK (p->getName() == "AMT Test");
    CHECK (p->isAlive());
    CHECK (p->getLatencySamples() == 64);
    CHECK (p->hasEditor());
    CHECK (param (*p, "Gain") != nullptr);
    CHECK (near (pass (*p), 0.4f));
    for (int size : { 1, 64, 255, 256 })
        CHECK (near (pass (*p, size), 0.4f));
    param (*p, "Gain")->setValue (0.25f);
    CHECK (near (pass (*p), 0.2f));

    // Las notas, en su muestra
    juce::AudioBuffer<float> audio (2, 256);
    audio.clear();
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 100);
    midi.addEvent (juce::MidiMessage::noteOff (1, 60), 200);
    p->processBlock (audio, midi);
    CHECK (near (audio.getSample (0, 99), 0.0f));
    CHECK (near (audio.getSample (0, 100), 0.25f));
    CHECK (near (audio.getSample (1, 199), 0.25f));
    CHECK (near (audio.getSample (0, 200), 0.0f));

    // Cuánto cuesta ir y volver
    std::vector<double> times;
    onAudioThread ([&]
    {
        for (int i = 0; i < 2000; ++i)
        {
            const double start = juce::Time::getMillisecondCounterHiRes();
            pass (*p);
            times.push_back (juce::Time::getMillisecondCounterHiRes() - start);
        }
    });
    std::sort (times.begin(), times.end());
    std::cout << "ida y vuelta: mediana " << times[1000] << " ms, 99 % " << times[1980] << " ms, peor " << times.back() << " ms\n";
    CHECK (times[1000] < 2.0);
}

TEST_CASE ("Plugin aparte: sabe el tempo y por dónde va la canción, y le llega el sidechain")
{
    auto p = open();
    if (p == nullptr) { CHECK (false); return; }
    const auto key = amt::plugins::keyChannelsOf (*p);
    CHECK (key.count == 2 && key.first == 2 && p->getTotalNumInputChannels() == 4 && p->getTotalNumOutputChannels() == 2);
    juce::AudioBuffer<float> audio (4, 256);
    juce::MidiBuffer midi;
    const auto run = [&]
    {
        for (int c = 0; c < 4; ++c)
            juce::FloatVectorOperations::fill (audio.getWritePointer (c), c < 2 ? 0.8f : 0.1f * static_cast<float> (c), 256);
        p->processBlock (audio, midi);
    };
    param (*p, "Gain")->setValue (0.5f);
    run();
    CHECK (near (audio.getSample (0, 10), 0.4f + 0.1f) && near (audio.getSample (1, 10), 0.4f + 0.15f));

    param (*p, "Tell")->setValue (1.0f);
    run();
    CHECK (near (audio.getSample (0, 0), 0.0f));                    // nadie se lo ha dicho
    const amt::studio::TempoMap map (90.0, 3);
    amt::studio::SongPlace place;
    place.bpm = 90.0;
    place.beat = 3.0;
    place.map = &map;
    place.position = 96000;
    place.sampleRate = 48000.0;
    place.playing = true;
    amt::plugins::SongPlayHead head;
    p->setPlayHead (&head);
    head.set (place, 0);
    run();
    CHECK (near (audio.getSample (0, 0), 90.0f) && near (audio.getSample (1, 0), 3.0f));
    head.set (place, 32000);
    run();
    CHECK (near (audio.getSample (1, 0), 4.0f));
    place.playing = false;
    head.set (place, 32000);
    run();
    CHECK (near (audio.getSample (0, 0), 90.0f) && near (audio.getSample (1, 0), -1.0f));
    p->setPlayHead (nullptr);
}

TEST_CASE ("Plugin aparte: guarda y recupera sus ajustes")
{
    auto p = open();
    if (p == nullptr) { CHECK (false); return; }
    param (*p, "Gain")->setValue (0.75f);
    pass (*p);
    juce::MemoryBlock state;
    p->getStateInformation (state);
    CHECK (state.getSize() > 0);

    auto q = open();
    if (q == nullptr) { CHECK (false); return; }
    q->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    CHECK (near (pass (*q), 0.6f));
    CHECK (near (param (*q, "Gain")->getValue(), 0.75f));      // y el mando lo refleja
}

TEST_CASE ("Plugin aparte: si se cierra, el programa sigue y el plugin vuelve")
{
    Troubles troubles;
    auto p = open();
    if (p == nullptr) { CHECK (false); return; }
    param (*p, "Gain")->setValue (0.25f);
    CHECK (near (pass (*p), 0.2f));
    juce::MemoryBlock state;
    p->getStateInformation (state);

    param (*p, "Crash")->setValue (1.0f);
    onAudioThread ([&] { CHECK (near (pass (*p), 0.8f)); });         // pasa sin él
    CHECK (waitUntil ([&] { return troubles.list.size() == 1; }, 20000));
    CHECK (near (pass (*p), 0.8f));
    p->getStateInformation (state);
    CHECK (state.getSize() > 0);                                    // guardar ahora no pierde sus ajustes
    CHECK (waitUntil ([&] { return p->isAlive(); }, 60000));
    CHECK (p->getRestarts() == 1);
    CHECK (near (pass (*p), 0.2f));                                 // ha vuelto como estaba

    param (*p, "Crash")->setValue (1.0f);
    pass (*p);
    CHECK (waitUntil ([&] { return troubles.list.size() == 2; }, 20000));
    waitUntil ([] { return false; }, 1500);
    CHECK (! p->isAlive());                                         // a la segunda seguida se queda apagado
    CHECK (near (pass (*p), 0.8f));
}

TEST_CASE ("Plugin aparte: uno colgado no para el sonido")
{
    Troubles troubles;
    auto p = open();
    if (p == nullptr) { CHECK (false); return; }
    param (*p, "Hang")->setValue (1.0f);
    double worst = 0.0;
    onAudioThread ([&]
    {
        for (int i = 0; i < 50; ++i)
        {
            const double start = juce::Time::getMillisecondCounterHiRes();
            CHECK (near (pass (*p), 0.8f));
            worst = std::max (worst, juce::Time::getMillisecondCounterHiRes() - start);
            juce::Thread::sleep (2);
        }
    });
    CHECK (worst < 60.0);
    CHECK (waitUntil ([&] { return troubles.list.size() == 1; }, 20000));
    CHECK (waitUntil ([&] { return p->isAlive(); }, 60000));
    CHECK (near (pass (*p), 0.4f));
}

TEST_CASE ("Plugin aparte: al lento solo se le espera al exportar")
{
    auto p = open();
    if (p == nullptr) { CHECK (false); return; }
    param (*p, "Slow")->setValue (1.0f);
    for (int i = 0; i < 5; ++i)
        CHECK (near (pass (*p), 0.4f));             // fuera del hilo de audio no se pierde nada
    onAudioThread ([&] { CHECK (near (pass (*p), 0.8f)); });
}

TEST_CASE ("Plugin aparte: la búsqueda aparta al que se cierra")
{
    juce::KnownPluginList list;
    juce::VST3PluginFormat format;
    const auto file = juce::File (juce::String::fromUTF8 (AMT_TEST_PLUGIN)).getFullPathName();
    const auto scan = [&]
    {
        juce::OwnedArray<juce::PluginDescription> found;
        const auto scanner = amt::plugins::createRemoteScanner();
        bool fine = false;
        std::thread worker ([&] { fine = scanner->findPluginTypesFor (format, found, file); });     // como el programa: en otro hilo
        worker.join();
        return std::pair<bool, int> (fine, found.size());
    };
    CHECK ((scan() == std::pair<bool, int> (true, 1)));
   #if JUCE_WINDOWS
    _putenv_s ("AMT_TEST_PLUGIN_CRASHES", "1");
   #else
    setenv ("AMT_TEST_PLUGIN_CRASHES", "1", 1);
   #endif
    CHECK ((scan() == std::pair<bool, int> (false, 0)));
   #if JUCE_WINDOWS
    _putenv_s ("AMT_TEST_PLUGIN_CRASHES", "");
   #else
    unsetenv ("AMT_TEST_PLUGIN_CRASHES");
   #endif
    CHECK ((scan() == std::pair<bool, int> (true, 1)));
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceReady;
    juce::StringArray args;
    for (int i = 1; i < argc; ++i)
        args.add (juce::String::fromUTF8 (argv[i]));
    if (const auto line = args.joinIntoString (" "); amt::plugins::isWorkerCommand (line))
    {
        if (amt::plugins::startWorker (line))
            juce::MessageManager::getInstance()->runDispatchLoop();
        return 0;
    }
    int failed = 0;
    for (const auto& test : amt::test::registry())
    {
        const int before = amt::test::failureCount();
        std::cout << "[ RUN  ] " << test.name << std::endl;
        test.body();
        const bool ok = amt::test::failureCount() == before;
        failed += ok ? 0 : 1;
        std::cout << (ok ? "[  OK  ] " : "[FALLO ] ") << test.name << std::endl;
    }
    std::cout << "\n" << amt::test::registry().size() << " tests, " << failed << " fallidos\n";
    return failed == 0 ? 0 : 1;
}
