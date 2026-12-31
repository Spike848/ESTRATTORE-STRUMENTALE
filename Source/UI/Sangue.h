#pragma once
#include <JuceHeader.h>
#include <intrin.h>
#include <array>
#include <vector>

// Sangue vivo: uno strato di liquido che cola dal bordo alto, gocce, e un cuore che batte piu' forte e piu' in fretta
// con l'audio. Il disegno e' in Blood (ThirdParty/blood/sangue): qui si decide quando muoverlo e dove metterlo.
// Lo stesso file sta in BACKQUALIZER, BACKSOUND ed ESTRATTORE STRUMENTALE.
extern "C"
{
    uint64_t sangue_stato (uint64_t width);
    uint32_t sangue_passo (float* state, size_t stateLen, uint64_t width, uint64_t height, float dt);
    uint32_t sangue_schizzo (float* state, size_t stateLen, uint64_t width, float x, float y, uint32_t many, float force);
    uint32_t sangue_dipingi (const float* state, size_t stateLen, uint64_t width, uint64_t height,
                             float* room, size_t roomLen, uint32_t* out, size_t outLen);
    __declspec (dllimport) int __stdcall SystemParametersInfoW (unsigned int, unsigned int, void*, unsigned int);   // senza windows.h
}

namespace Sangue
{
    // colori del sangue, dal fondo al riflesso
    const juce::Colour ground { 0xff0a0a0a }, clot { 0xff560f20 }, deep { 0xff94142b }, blood { 0xffdc1f3a },
                       kick { 0xfff4475f }, pale { 0xffff93ae }, bone { 0xfffff3ec };

    /** Quanto suona adesso, 0..1: lo scrive chi legge i meter, lo sentono tutti i cuori (solo dal message thread). */
    inline float& pulse() { static float p = 0.0f; return p; }
    /** Livello lineare di picco -> 0..1 sensato per l'occhio (-48 dB = fermo, 0 dB = massimo). */
    inline float fromPeak (float peak) { return peak > 0.004f ? juce::jlimit (0.0f, 1.0f, (20.0f * std::log10 (peak) + 48.0f) / 48.0f) : 0.0f; }

    /** Il codice Blood vuole un processore x86-64-v3 (dal 2013 in poi): senza, si disegna un cuore fermo. */
    inline bool able()
    {
        static const bool yes = []
        {
            int r[4];
            __cpuid (r, 0);                      if (r[0] < 7) return false;
            __cpuid (r, (int) 0x80000001);       if ((r[2] & (1 << 5)) == 0) return false;
            __cpuid (r, 1);
            constexpr int need = 1 << 12 | 1 << 22 | 1 << 27 | 1 << 28 | 1 << 29;
            if ((r[2] & need) != need || (_xgetbv (0) & 6) != 6) return false;
            __cpuidex (r, 7, 0);
            constexpr int more = 1 << 3 | 1 << 5 | 1 << 8;
            return (r[1] & more) == more;
        }();
        return yes;
    }

    /** Animazioni spente in Windows (Accessibilita' > Effetti visivi): il sangue resta fermo. */
    inline bool still()
    {
        int on = 1;
        SystemParametersInfoW (0x1042 /* SPI_GETCLIENTAREAANIMATION */, 0, &on, 0);
        return on == 0;
    }

    inline juce::Path heartPath (juce::Rectangle<float> r)
    {
        juce::Path p;
        const auto P = [&] (float x, float y) { return juce::Point<float> (r.getX() + x * r.getWidth(), r.getY() + y * r.getHeight()); };
        p.startNewSubPath (P (0.5f, 1.0f));
        p.cubicTo (P (0.1f, 0.68f), P (0.0f, 0.48f), P (0.0f, 0.28f));
        p.cubicTo (P (0.0f, -0.06f), P (0.42f, -0.08f), P (0.5f, 0.2f));
        p.cubicTo (P (0.58f, -0.08f), P (1.0f, -0.06f), P (1.0f, 0.28f));
        p.cubicTo (P (1.0f, 0.48f), P (0.9f, 0.68f), P (0.5f, 1.0f));
        p.closeSubPath();
        return p;
    }

    /** Un riquadro di sangue dentro un componente, che lo disegna nel proprio paint. Le misure sono in punti dal suo angolo.
        Si muove 25 volte al secondo con l'audio (15 se la finestra non e' davanti), 15 in silenzio; e' fermo se nascosto, in
        silenzio dietro altre finestre, o dopo 25 secondi senza suoni e senza mouse. */
    class Vita : private juce::Timer
    {
    public:
        struct Look
        {
            float film = 8.0f;          // spessore dello strato in alto (0 = niente)
            float drops = 1.0f;         // gocce al secondo a riposo
            juce::Point<float> heart;   // centro del cuore
            float size = 0.0f;          // larghezza del cuore (0 = niente)
            float floor = 0.0f;         // dove le gocce si rompono (0 = escono sotto)
            float cell = 2.0f;          // lato di un quadretto
            float beats = 62.0f;        // battiti al minuto a riposo
        };

        explicit Vita (juce::Component& c) : owner (c) {}

        /** Come si vede la finestra: chi sa anche quando e' coperta da altre (BACKQUALIZER) mette qui la sua risposta. */
        enum class Seen { no, behind, front };
        static std::function<Seen (juce::Component&)>& view() { static std::function<Seen (juce::Component&)> f; return f; }
        static Seen plainView (juce::Component& c)
        {
            const auto* peer = c.getPeer();
            if (peer == nullptr || ! c.isShowing() || peer->isMinimised()) return Seen::no;
            return juce::Process::isForegroundProcess() ? Seen::front : Seen::behind;
        }

        void set (juce::Rectangle<int> newArea, Look newLook)
        {
            look = newLook;
            const int w = juce::jmax (8, (juce::roundToInt ((float) newArea.getWidth() / look.cell) + 8) / 8 * 8),
                      h = juce::jmax (1, (int) std::ceil ((float) newArea.getHeight() / look.cell));
            area = newArea;
            if (area.isEmpty()) { stopTimer(); return; }
            if (! able()) return;
            const bool fresh = w != width || h != height || state.empty();
            if (fresh)
            {
                width = w; height = h;
                state.assign ((size_t) sangue_stato ((uint64_t) w), 0.0f);
                room.assign ((size_t) (2 * (w + 16) * (h + 2)), 0.0f);
                image = juce::Image (juce::Image::ARGB, w, h, true, juce::SoftwareImageType());
            }
            const float k = 1.0f / look.cell;
            state[0] = 1.0f + (float) ((area.getWidth() * 31 + area.getHeight()) % 997);
            state[2] = look.heart.x * k; state[3] = look.heart.y * k; state[4] = look.size * k * 0.83f;
            state[5] = look.film * k;    state[6] = look.drops;       state[8] = -1.0f;
            state[9] = look.floor * k;   state[10] = look.beats;
            if (fresh) for (int i = 0; i < 150; ++i) step (1.0f / 30.0f);   // gia' bagnato quando appare
            dirty = true;
            startTimerHz (rate = 30);
        }

        std::function<void()> onTick;   // prima di ogni passo: chi non ha gia' un suo giro aggiorna qui pulse()

        /** Quanto reagisce, oltre a pulse(): per esempio l'avanzamento di un lavoro o il mouse sopra. */
        void excite (float amount) { extra = amount; }

        void splash (juce::Point<float> p, int many = 10, float force = 90.0f)
        {
            if (state.empty() || still()) return;
            sangue_schizzo (state.data(), state.size(), (uint64_t) width, p.x / look.cell, p.y / look.cell, (uint32_t) many, force / look.cell);
        }

        void paint (juce::Graphics& g)
        {
            if (area.isEmpty() || ! g.clipRegionIntersects (area)) return;
            juce::Graphics::ScopedSaveState ss (g);
            g.reduceClipRegion (area);
            if (! able())
            {
                g.setColour (blood);
                if (look.film > 0.0f) g.fillRect (area.toFloat().withHeight (look.film * 0.5f));
                if (look.size > 0.0f) g.fillPath (heartPath (juce::Rectangle<float> (look.size, look.size * 0.92f).withCentre (look.heart + area.getPosition().toFloat())));
                return;
            }
            if (dirty) draw();
            g.setOpacity (1.0f);
            g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
            g.drawImageTransformed (image, juce::AffineTransform::scale (look.cell).translated (area.getPosition().toFloat()));
        }

        /** Da chi ridisegna gia' a ogni fotogramma: il sangue va al suo passo (uno ogni due), senza ridisegni in piu'. */
        void pace()
        {
            const double now = juce::Time::getMillisecondCounterHiRes();
            if (now - paced < 1000.0 / rate - 5.0 || area.isEmpty()) return;
            paced = now;
            tick();
        }

        /** Avanza a mano (schermate e riprese, dove il tempo non e' quello vero). */
        void advance (float seconds) { for (float t = 0.0f; t < seconds && ! state.empty(); t += 1.0f / 30.0f) step (1.0f / 30.0f); }

    private:
        juce::Component& owner;
        juce::Rectangle<int> area;
        Look look;
        int width = 0, height = 0, rate = 30;
        float extra = 0.0f, quiet = 0.0f;
        juce::Point<int> lastMouse;
        bool dirty = true;
        double last = 0.0, paced = 0.0;
        std::vector<float> state, room;
        juce::Image image;

        void step (float dt)
        {
            state[1] = juce::jlimit (0.0f, 1.0f, juce::jmax (pulse(), extra));
            sangue_passo (state.data(), state.size(), (uint64_t) width, (uint64_t) height, dt);
            dirty = true;
        }

        void draw()
        {
            juce::Image::BitmapData px (image, juce::Image::BitmapData::writeOnly);
            jassert (px.lineStride == width * 4);
            sangue_dipingi (state.data(), state.size(), (uint64_t) width, (uint64_t) height, room.data(), room.size(),
                            reinterpret_cast<uint32_t*> (px.data), (size_t) (width * height));
            dirty = false;
        }

        void timerCallback() override { if (juce::Time::getMillisecondCounterHiRes() - paced > 150.0) tick(); }

        void tick()
        {
            const auto see = view() ? view() (owner) : plainView (owner);
            pulse() *= 0.95f;   // chi legge i meter lo riscrive di continuo; se smette, si spegne da solo
            if (see != Seen::no && onTick) onTick();
            const bool front = see == Seen::front, loud = pulse() > 0.02f;
            const auto at = juce::Desktop::getMousePosition();
            quiet = loud || at != lastMouse ? 0.0f : quiet + 1.0f / (float) rate;   // nessuno guarda e niente suona: dopo un po' riposa
            lastMouse = at;
            const bool moving = see != Seen::no && (loud || (front && (quiet < 25.0f || extra > 0.0f))) && ! still();
            const int wanted = ! moving ? 4 : ! front ? 15 : loud ? 25 : 15;        // fermo: si guarda solo se e' ora di ripartire
            if (wanted != rate) { rate = wanted; startTimerHz (rate); }
            if (! moving) { last = 0.0; return; }
            const double now = juce::Time::getMillisecondCounterHiRes();
            const float dt = last > 0.0 ? (float) juce::jlimit (0.0, 0.1, (now - last) * 0.001) : 1.0f / 30.0f;
            last = now;
            const auto m = owner.getMouseXYRelative().toFloat() - area.getPosition().toFloat();
            const bool over = owner.isMouseOver (true) && juce::Rectangle<float> ((float) area.getWidth(), (float) area.getHeight()).contains (m);
            state[7] = m.x / look.cell;
            state[8] = over ? m.y / look.cell : -1.0f;
            step (dt);
            owner.repaint (area);
        }
    };

    /** Un cuore solo, disegnato subito: beat 0..1 dentro il battito, level 0..1 quanto suona. */
    inline void heart (juce::Graphics& g, juce::Point<float> centre, float size, float beat, float level)
    {
        if (! able()) { g.setColour (blood); g.fillPath (heartPath (juce::Rectangle<float> (size, size * 0.92f).withCentre (centre))); return; }
        const float cell = juce::jmax (1.0f, size / 72.0f);
        const int n = ((int) (size * 1.5f / cell) + 7) / 8 * 8;
        static std::vector<float> state, room;   // solo message thread
        state.assign ((size_t) sangue_stato ((uint64_t) n), 0.0f);
        room.resize ((size_t) (2 * (n + 16) * (n + 2)));
        const auto bump = [] (float x) { const float a = 1.0f - x * x; return a > 0.0f ? a * a : 0.0f; };
        state[2] = state[3] = (float) n * 0.5f;
        state[4] = size / cell * 0.83f;
        state[18] = bump ((beat - 0.10f) / 0.10f) + 0.55f * bump ((beat - 0.32f) / 0.11f);
        state[19] = juce::jlimit (0.0f, 1.0f, level);
        juce::Image img (juce::Image::ARGB, n, n, true, juce::SoftwareImageType());
        {
            juce::Image::BitmapData px (img, juce::Image::BitmapData::writeOnly);
            sangue_dipingi (state.data(), state.size(), (uint64_t) n, (uint64_t) n, room.data(), room.size(), reinterpret_cast<uint32_t*> (px.data), (size_t) (n * n));
        }
        juce::Graphics::ScopedSaveState ss (g);
        g.setOpacity (1.0f);
        g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
        g.drawImageTransformed (img, juce::AffineTransform::scale (cell).translated (centre - juce::Point<float> ((float) n, (float) n) * (cell * 0.5f)));
    }

    /** Fondo delle finestre: nero, un alone rosso in alto e la grana a puntini che sale dal basso. Si calcola una volta sola. */
    inline void backdrop (juce::Graphics& g, float w, float h)
    {
        using namespace juce;
        g.fillAll (ground);
        g.setGradientFill (ColourGradient (deep.withAlpha (0.30f), w * 0.5f, -h * 0.05f, deep.withAlpha (0.0f), w * 0.5f, h * 0.62f, true));
        g.fillAll();
        static const float order[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
        RectangleList<float> dots;
        const float from = h * 0.60f;
        int row = 0;
        for (float y = from; y < h; y += 5.0f, ++row)
        {
            int col = 0;
            for (float x = 0.0f; x < w; x += 5.0f, ++col)
            {
                const float wave = 0.5f + 0.5f * std::sin (x * 0.0061f + 1.3f) * std::sin (x * 0.0027f + 0.4f);
                if ((y - from) / (h - from) * (0.35f + 0.55f * wave) > (order[row % 4][col % 4] + 0.5f) / 16.0f) dots.addWithoutMerging ({ x, y, 2.0f, 2.0f });
            }
        }
        g.setColour (clot.withAlpha (0.75f));
        g.fillRectList (dots);
        g.setColour (blood.withAlpha (0.45f));
        g.drawRect (0.0f, 0.0f, w, h, 1.0f);
    }
}
