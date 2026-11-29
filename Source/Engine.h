#pragma once
#include <set>
#include <JuceHeader.h>
#include <atomic>
#include <vector>
#include <memory>
#include <cmath>
#include "PluginHost.h"
#include "Mp3Writer.h"

using namespace juce;

// ---------------------------------------------------------------------------
// Clip: un trozo de audio en la línea de tiempo (estéreo, ya remuestreado).
// ---------------------------------------------------------------------------
struct Track;
struct Clip
{
    ~Clip();
    std::unique_ptr<Track> fx;                 // efectos del propio clip (opcional); es una 'pista' interna que solo guarda plugins
    String name;
    File file;
    AudioBuffer<float> audio;                 // siempre 2 canales
    std::atomic<int64> startSample { 0 };
    std::atomic<int64> srcOffset { 0 };       // muestra del archivo original donde empieza este clip (recorte/división)
    std::atomic<int> fadeInSamples { 0 };     // duración del fade in (0 = sin fade)
    std::atomic<int> fadeOutSamples { 0 };    // duración del fade out (0 = sin fade)
    std::atomic<float> gain { 1.0f };         // volumen del clip (perilla del clip), 1.0 = 0 dB
    std::atomic<float> pitchSemitones { 0.0f };// cambio de tono en semitonos (-12 .. +12), 0 = original
    std::unique_ptr<AudioThumbnail> thumb;
};

// ---------------------------------------------------------------------------
// Automatización: una envolvente es una curva de puntos (valores normalizados 0..1)
// que controla volumen, pan, mute, un parámetro de un plugin o su bypass.
// ---------------------------------------------------------------------------
enum EnvTarget { envVolume = 0, envPan = 1, envMute = 2, envParam = 3, envBypass = 4 };

// Escala del volumen en las envolventes: -60 dB .. +6 dB (centro de la curva en -12 dB, como los faders)
inline NormalisableRange<double> volumeRange()
{
    NormalisableRange<double> r (-60.0, 6.0);
    r.setSkewForCentre (-12.0);
    return r;
}

inline float envToGain (float norm)
{
    return Decibels::decibelsToGain ((float) volumeRange().convertFrom0to1 ((double) norm), -60.0f);
}

struct EnvPoint
{
    int64 sample = 0;
    float value = 0.0f;
};

struct Envelope
{
    int target = envVolume;
    AudioPluginInstance* plugin = nullptr;        // solo para envParam / envBypass
    AudioProcessorParameter* param = nullptr;     // solo para envParam
    int paramIndex = -1;
    String name;

    std::atomic<bool> active { true };            // si está desactivada, se ignora (los puntos se conservan)
    bool visible = false;                         // solo interfaz: mostrar la franja bajo la pista
    int laneH = 72;                               // solo interfaz: alto del carril (lo elige el usuario)
    std::vector<EnvPoint> points;                 // ordenados por muestra
    float lastApplied = -1.0f;                    // solo hilo de audio: último valor enviado al plugin

    // Mute y bypass son de tipo escalón (encendido/apagado); el resto interpola en línea recta.
    bool isStep() const { return target == envMute || target == envBypass; }

    bool hasEffect() const { return active.load() && ! points.empty(); }

    float valueAt (int64 s) const
    {
        const size_t n = points.size();
        if (n == 0) return 0.0f;
        if (s <= points.front().sample) return points.front().value;
        if (s >= points.back().sample)  return points.back().value;

        size_t lo = 0, hi = n - 1;                    // lo: último punto con muestra <= s
        while (hi - lo > 1)
        {
            const size_t mid = (lo + hi) / 2;
            if (points[mid].sample <= s) lo = mid; else hi = mid;
        }

        const auto& a = points[lo];
        const auto& b = points[hi];
        if (isStep()) return a.value;

        const double t = (double) (s - a.sample) / (double) jmax<int64> (1, b.sample - a.sample);
        return (float) (a.value + (b.value - a.value) * t);
    }
};

using PluginList = std::vector<std::unique_ptr<AudioPluginInstance>>;
using EnvList = std::vector<std::unique_ptr<Envelope>>;

// ---------------------------------------------------------------------------
// Track: pista con clips, cadena de plugins, volumen, pan, mute/solo/armado.
// ---------------------------------------------------------------------------
struct Track
{
    String name { "Pista" };
    std::vector<std::unique_ptr<Clip>> clips;
    std::vector<std::unique_ptr<AudioPluginInstance>> plugins;
    std::vector<AudioPluginInstance*> fxOff;           // plugins apagados (bypass); solo se cambia con el lock del Engine
    EnvList envs;                                      // automatización de la pista y de sus plugins
    float lastGL = -1.0f, lastGR = -1.0f;              // solo hilo de audio: ganancias del bloque anterior (rampa)

    std::atomic<float> gain { 1.0f }, pan { 0.0f }, peakL { 0.0f }, peakR { 0.0f };
    std::atomic<bool> mute { false }, solo { false }, armed { false };
    std::atomic<int> inputChannel { 0 };
    std::atomic<uint32> color { 0 };                   // color de la pista (ARGB); 0 = el color por defecto
    std::atomic<int> uiHeight { 96 };                  // alto de la pista en pantalla (lo elige el usuario)

    // Input FX: efectos que se aplican a la entrada de la tarjeta ANTES de grabar (la grabación sale con ellos)
    std::vector<std::unique_ptr<AudioPluginInstance>> inputPlugins;
    std::atomic<bool> monitor { false };               // escuchar la entrada (con Input FX) mientras la pista está armada
    AudioBuffer<float> inBuf;                          // 8 canales de trabajo para la entrada

    // Buses y envíos
    std::atomic<bool> isBus { false };                 // true = pista de bus (recibe audio de otras pistas)
    std::atomic<Track*> outputBus { nullptr };         // a qué bus va la salida (nullptr = Master)

    // Envíos post-fader: una pista o un bus puede enviar a cualquier número de buses (un envío por bus destino).
    // La lista solo se cambia con el lock del Engine tomado; el nivel es atómico (se mueve sin lock).
    struct Send
    {
        std::atomic<Track*> target { nullptr };
        std::atomic<float> level { 1.0f };             // volumen del envío (ganancia lineal)
        std::atomic<float> pan { 0.0f };               // paneo del envío (-1 izquierda .. +1 derecha)
        std::atomic<bool> mute { false };              // silenciar solo este envío
    };
    std::vector<std::unique_ptr<Send>> sends;
    int busRank = -1;                                  // orden de proceso del bus (solo con el lock): un bus solo envía a rangos mayores

    AudioBuffer<float> buf;                   // 8 canales de trabajo
    std::unique_ptr<AudioFormatWriter::ThreadedWriter> writer;
    File recFile;
};

inline Clip::~Clip() = default;

// ---------------------------------------------------------------------------
// Engine: dispositivo de audio (WASAPI / DirectSound / ASIO), transporte,
// mezcla, grabación, plugins y proyecto.
// ---------------------------------------------------------------------------
class Engine : public AudioIODeviceCallback, public AudioPlayHead
{
public:
    Engine() : thumbCache (32), writerThread ("La Pauta Writer")
    {
        formats.registerBasicFormats();   // WAV, AIFF, FLAC, OGG, MP3 (lectura) ...
        writerThread.startThread();
        mix.setSize (8, maxBlock);   // 2 canales de salida + canales extra que algunos plugins piden
        clipFxBuf.setSize (8, maxBlock);
    }

    ~Engine() override
    {
        deviceManager.removeAudioCallback (this);
        writerThread.stopThread (2000);
    }

    // Devuelve "" si todo bien, o el error del dispositivo.
    String start()
    {
        auto err = deviceManager.initialiseWithDefaultDevices (8, 2);
        deviceManager.addAudioCallback (this);
        return err;
    }

    // ------------------------------ Pistas ---------------------------------
    Track* addTrack (const String& name, bool bus = false)
    {
        auto t = std::make_unique<Track>();
        t->name = name;
        t->isBus = bus;
        t->buf.setSize (8, maxBlock);
        t->inBuf.setSize (8, maxBlock);
        auto* raw = t.get();
        const SpinLock::ScopedLockType sl (lock);
        tracks.push_back (std::move (t));
        rebuildBusOrder();
        return raw;
    }

    void removeTrack (Track* t)
    {
        clearUndo();      // los pasos guardados apuntan a clips y automatizaciones de esta pista
        std::unique_ptr<Track> dead;
        {
            const SpinLock::ScopedLockType sl (lock);
            for (size_t i = 0; i < tracks.size(); ++i)
                if (tracks[i].get() == t)
                {
                    // quitar cualquier ruta o envío que apunte a la pista eliminada
                    for (auto& o : tracks)
                    {
                        if (o->outputBus.load() == t) o->outputBus = nullptr;
                        for (size_t k = o->sends.size(); k-- > 0;)
                            if (o->sends[k]->target.load() == t)
                                o->sends.erase (o->sends.begin() + (long) k);
                    }
                    dead = std::move (tracks[i]);
                    tracks.erase (tracks.begin() + (long) i);
                    rebuildBusOrder();
                    break;
                }
        }
        // 'dead' se destruye aquí, fuera del hilo de audio y fuera del lock.
    }

    bool hasTrack (Track* t) const
    {
        for (auto& x : tracks)
        {
            if (x.get() == t) return true;
            for (auto& c : x->clips)
                if (c->fx != nullptr && c->fx.get() == t) return true;    // la cadena de FX de un clip también cuenta
        }
        return false;
    }

    // ¿Es la cadena interna de FX de un clip (y no una pista de verdad)?
    bool isClipChain (Track* t) const
    {
        if (t == nullptr) return false;
        for (auto& x : tracks)
            for (auto& c : x->clips)
                if (c->fx != nullptr && c->fx.get() == t) return true;
        return false;
    }

    // Cadena de efectos de un clip (se crea al primer uso). Solo desde el hilo principal.
    Track& clipFx (Clip& c)
    {
        if (c.fx == nullptr)
        {
            auto h = std::make_unique<Track>();
            h->name = c.name;
            const SpinLock::ScopedLockType sl (lock);
            c.fx = std::move (h);
        }
        return *c.fx;
    }

    // ¿existe todavía este plugin en alguna parte del proyecto?
    bool pluginAlive (const AudioPluginInstance* p) const
    {
        for (auto& x : masterPlugins) if (x.get() == p) return true;
        for (auto& t : tracks)
        {
            for (auto& x : t->plugins) if (x.get() == p) return true;
            for (auto& x : t->inputPlugins) if (x.get() == p) return true;
            for (auto& c : t->clips)
                if (c->fx != nullptr)
                    for (auto& x : c->fx->plugins) if (x.get() == p) return true;
        }
        return false;
    }

    // Quita el audio de un clip que queda debajo de otro (al soltar un audio encima para reemplazarlo)
    void removeClipsUnder (Track& t, Clip* keep)
    {
        const int64 a = keep->startSample.load(), b = a + keep->audio.getNumSamples();
        std::vector<Clip*> victims;
        for (auto& c : t.clips)
            if (c.get() != keep)
            {
                const int64 s = c->startSample.load(), en = s + c->audio.getNumSamples();
                if (jmin (b, en) - jmax (a, s) > (en - s) / 2) victims.push_back (c.get());   // cubierto en más de la mitad
            }
        for (auto* v : victims)
        {
            std::unique_ptr<Clip> dead;
            {
                const SpinLock::ScopedLockType sl (lock);
                for (size_t i = 0; i < t.clips.size(); ++i)
                    if (t.clips[i].get() == v) { dead = std::move (t.clips[i]); t.clips.erase (t.clips.begin() + (long) i); break; }
            }
            retire (std::move (dead));
        }
    }

    // Clips de la pista que quedarían cubiertos (más de la mitad) por 'c'
    int countCoveredBy (Track& t, Clip* c) const
    {
        const int64 a = c->startSample.load(), b = a + c->audio.getNumSamples();
        int n = 0;
        for (auto& o : t.clips)
            if (o.get() != c)
            {
                const int64 s = o->startSample.load(), en = s + o->audio.getNumSamples();
                if (jmin (b, en) - jmax (a, s) > (en - s) / 2) ++n;
            }
        return n;
    }

    int indexOf (Track* t) const
    {
        for (size_t i = 0; i < tracks.size(); ++i)
            if (tracks[i].get() == t) return (int) i;
        return -1;
    }

    std::vector<Track*> busList() const
    {
        std::vector<Track*> v;
        for (auto& t : tracks) if (t->isBus.load()) v.push_back (t.get());
        return v;
    }

    // ------------------------ Envíos entre pistas y buses -------------------
    bool canSend (const Track* from, const Track* to) const
    {
        if (from == nullptr || to == nullptr || from == to || ! to->isBus.load()) return false;
        return ! reaches (to, from);
    }

    float getSendLevel (const Track* from, const Track* to) const
    {
        for (auto& s : from->sends)
            if (s->target.load() == to) return s->level.load();
        return 0.0f;
    }

    Track::Send* getSend (const Track* from, const Track* to) const
    {
        for (auto& sd : from->sends)
            if (sd->target.load() == to) return sd.get();
        return nullptr;
    }

    bool setSendLevel (Track* from, Track* to, float level)
    {
        if (auto* sd = getSend (from, to)) { sd->level = jmax (0.0f, level); return true; }
        if (! canSend (from, to)) return false;

        auto ns = std::make_unique<Track::Send>();
        ns->target = to;
        ns->level = jmax (0.0f, level);
        const SpinLock::ScopedLockType sl (lock);
        from->sends.push_back (std::move (ns));
        rebuildBusOrder();
        return true;
    }

    bool setOutput (Track* from, Track* to)
    {
        if (from == nullptr) return false;
        if (to != nullptr)
        {
            if (to == from || ! to->isBus.load()) return false;
            if (from->isBus.load() && reaches (to, from)) return false;
        }
        const SpinLock::ScopedLockType sl (lock);
        from->outputBus = to;
        rebuildBusOrder();
        return true;
    }

    void moveTrack (int from, int to)
    {
        const int n = (int) tracks.size();
        if (! isPositiveAndBelow (from, n) || ! isPositiveAndBelow (to, n) || from == to) return;

        clearUndo();
        const SpinLock::ScopedLockType sl (lock);
        auto t = std::move (tracks[(size_t) from]);
        tracks.erase (tracks.begin() + from);
        tracks.insert (tracks.begin() + to, std::move (t));
        rebuildBusOrder();
    }

    void removeSend (Track* from, Track* to)
    {
        const SpinLock::ScopedLockType sl (lock);
        for (size_t k = from->sends.size(); k-- > 0;)
            if (from->sends[k]->target.load() == to)
                from->sends.erase (from->sends.begin() + (long) k);
        rebuildBusOrder();
    }

    int sendAllTracksTo (Track* bus)
    {
        int n = 0;
        for (auto& t : tracks)
            if (! t->isBus.load() && t->outputBus.load() != bus && getSend (t.get(), bus) == nullptr)
                if (setSendLevel (t.get(), bus, 1.0f)) ++n;
        return n;
    }

    bool reaches (const Track* a, const Track* b, int depth = 0) const
    {
        if (a == b) return true;
        if (depth > 64) return true;
        for (auto& s : a->sends)
            if (auto* nx = s->target.load())
                if (reaches (nx, b, depth + 1)) return true;
        if (a->isBus.load())
            if (auto* nx = a->outputBus.load())
                if (nx != a && reaches (nx, b, depth + 1)) return true;
        return false;
    }

    void rebuildBusOrder()
    {
        std::vector<Track*> pending, order;
        for (auto& t : tracks)
        {
            t->busRank = -1;
            if (t->isBus.load()) pending.push_back (t.get());
        }

        while (! pending.empty())
        {
            bool progressed = false;
            for (size_t i = 0; i < pending.size();)
            {
                Track* cand = pending[i];
                bool fed = false;
                for (auto* o : pending)
                    if (o != cand)
                    {
                        for (auto& s : o->sends)
                            if (s->target.load() == cand) fed = true;
                        if (o->outputBus.load() == cand) fed = true;
                    }

                if (! fed)
                {
                    order.push_back (cand);
                    pending.erase (pending.begin() + (long) i);
                    progressed = true;
                }
                else ++i;
            }
            if (! progressed) { for (auto* p : pending) order.push_back (p); break; }
        }

        for (size_t i = 0; i < order.size(); ++i) order[i]->busRank = (int) i;
        busOrder = std::move (order);
    }

    // ------------------------------ Clips ----------------------------------
    std::unique_ptr<Clip> makeClip (const String& name, const File& f, AudioBuffer<float> data, int64 start)
    {
        auto c = std::make_unique<Clip>();
        c->name = name;
        c->file = f;
        c->audio = std::move (data);
        c->startSample = start;
        c->thumb = std::make_unique<AudioThumbnail> (256, formats, thumbCache);
        auto hash = (int64) reinterpret_cast<std::uintptr_t> (c.get());
        c->thumb->setSource (&c->audio, sampleRate, hash);
        return c;
    }

    std::unique_ptr<Clip> loadClip (const File& f)
    {
        std::unique_ptr<AudioFormatReader> r (formats.createReaderFor (f));
        if (r == nullptr || r->lengthInSamples <= 0) return nullptr;
        if (r->lengthInSamples * 8 > (int64) 400 * 1024 * 1024) return nullptr;

        const int n = (int) r->lengthInSamples;
        AudioBuffer<float> src (2, n);
        r->read (&src, 0, n, 0, true, true);
        if (r->numChannels == 1)
            src.copyFrom (1, 0, src, 0, 0, n);

        AudioBuffer<float> out;
        if (std::abs (r->sampleRate - sampleRate) > 0.5)
        {
            const double ratio = r->sampleRate / sampleRate;
            const int m = jmax (1, (int) (n / ratio));
            out.setSize (2, m);
            for (int ch = 0; ch < 2; ++ch)
            {
                LagrangeInterpolator li;
                li.process (ratio, src.getReadPointer (ch), out.getWritePointer (ch), m);
            }
        }
        else
        {
            out = std::move (src);
        }
        return makeClip (f.getFileNameWithoutExtension(), f, std::move (out), 0);
    }

    std::unique_ptr<Clip> makeSub (const Clip& src, int64 origin, int64 f0, int64 f1, int64 start)
    {
        const int n = (int) (f1 - f0);
        AudioBuffer<float> b (2, n);
        for (int ch = 0; ch < 2; ++ch)
            b.copyFrom (ch, 0, src.audio, ch, (int) (f0 - origin), n);
        auto c = makeClip (src.name, src.file, std::move (b), start);
        c->srcOffset = f0;
        c->pitchSemitones = src.pitchSemitones.load();
        return c;
    }

    Clip* trimClip (Track& t, Clip* c, int64 newStart, int64 newEnd)
    {
        const int64 s = c->startSample.load();
        const int total = c->audio.getNumSamples();
        const int64 off = c->srcOffset.load();

        int64 f0 = jmax<int64> (0, off + (newStart - s));
        int64 f1 = off + (newEnd - s);

        std::unique_ptr<Clip> full;
        const Clip* srcClip = c;
        int64 origin = off;
        if ((f0 < off || f1 > off + total) && c->file.existsAsFile())
        {
            full = loadClip (c->file);
            if (full != nullptr) { srcClip = full.get(); origin = 0; }
        }

        f0 = jmax (f0, origin);
        f1 = jm
