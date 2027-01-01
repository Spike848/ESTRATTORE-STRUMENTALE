#pragma once
#include <JuceHeader.h>
#include <intrin.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <vector>

// Sangue vivo: uno strato di liquido che cola dal bordo alto, gocce, una pozza in fondo, e un cuore vero (ventricoli,
// atri, aorta, vene) che sanguina e batte piu' forte e piu' in fretta con l'audio. Il disegno e' in Blood (ThirdParty/blood/sangue): qui si decide quando muoverlo e dove metterlo.
// Lo stesso file sta in BACKQUALIZER, BACKSOUND ed ESTRATTORE STRUMENTALE.
extern "C"
{
    uint64_t sangue_stato (uint64_t width);
    uint32_t sangue_passo (float* state, size_t stateLen, uint64_t width, uint64_t height, float dt);
    uint32_t sangue_schizzo (float* state, size_t stateLen, uint64_t width, float x, float y, uint32_t many, float force);
    uint32_t sangue_dipingi (const float* state, size_t stateLen, uint64_t width, uint64_t height,
                             float* room, size_t roomLen, uint32_t* out, size_t outLen);
    uint32_t sangue_ridipingi (float* state, size_t stateLen, uint64_t width, uint64_t height, float* room, size_t roomLen,
                               uint32_t* out, size_t outLen, uint32_t* boxes, size_t boxesLen);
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

    /** Le parti grandi del cuore visto da davanti, come in sangue.blood: da un punto a un altro, raggio ai due capi, quanto sta
        avanti. In cuori, dal centro. Servono dove il cuore non lo dipinge Blood. */
    struct Tube { float x0, y0, x1, y1, r0, r1, z; };
    inline constexpr Tube tubes[] = {
        { -0.07f, 0.08f, 0.22f, 0.43f, 0.310f, 0.130f, 0.02f },  { 0.11f, 0.04f, 0.29f, 0.47f, 0.270f, 0.100f, 0.00f },      // ventricoli
        { -0.33f, -0.14f, -0.32f, 0.08f, 0.170f, 0.150f, 0.02f }, { 0.31f, -0.16f, 0.23f, -0.19f, 0.090f, 0.060f, 0.05f },    // atri
        { -0.08f, -0.10f, -0.13f, -0.40f, 0.115f, 0.115f, 0.02f }, { -0.13f, -0.40f, -0.04f, -0.53f, 0.115f, 0.110f, 0.01f }, // aorta
        { -0.04f, -0.53f, 0.18f, -0.48f, 0.110f, 0.095f, 0.00f }, { -0.13f, -0.52f, -0.19f, -0.80f, 0.056f, 0.050f, -0.03f },
        { 0.00f, -0.58f, -0.01f, -0.84f, 0.046f, 0.040f, -0.04f }, { 0.10f, -0.55f, 0.15f, -0.80f, 0.048f, 0.042f, -0.05f },
        { 0.02f, -0.04f, 0.15f, -0.33f, 0.125f, 0.105f, 0.10f },  { 0.17f, -0.33f, 0.42f, -0.43f, 0.085f, 0.070f, 0.02f },    // polmonare
        { -0.32f, -0.16f, -0.31f, -0.66f, 0.095f, 0.085f, -0.02f }, { -0.30f, 0.10f, -0.31f, 0.45f, 0.085f, 0.080f, -0.10f } };  // vene cave

    /** La sagoma del cuore, per i processori senza AVX2. */
    inline juce::Path heartPath (juce::Point<float> centre, float size)
    {
        juce::Path p;
        for (const auto& t : tubes)
            for (int i = 0; i <= 8; ++i)
            {
                const float u = (float) i / 8.0f, r = (t.r0 + (t.r1 - t.r0) * u) * size;
                p.addEllipse (juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (centre + juce::Point<float> (t.x0 + (t.x1 - t.x0) * u, t.y0 + (t.y1 - t.y0) * u) * size));
            }
        return p;
    }

    /** Un disegno che non cambia, tenuto pronto sulla scheda grafica: quello che sta sopra o sotto il sangue va rimesso a ogni
        fotogramma, e rifare testi e tracciati ogni volta costa piu' del sangue. */
    class Ready
    {
    public:
        void clear() { stale = true; }
        /** `make` disegna in coordinate del componente; si richiama solo se cambia `key`, la misura o la scala. */
        template <typename Make> void draw (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& key, Make&& make, float opacity = 1.0f)
        {
            const float px = g.getInternalContext().getPhysicalPixelScaleFactor();
            const int w = juce::roundToInt (std::ceil ((float) area.getWidth() * px)), h = juce::roundToInt (std::ceil ((float) area.getHeight() * px));
            if (w < 1 || h < 1) return;
            if (stale || key != made || px != scale || image.getWidth() != w || image.getHeight() != h || lost())
            {
                image = juce::Image (juce::Image::ARGB, w, h, true);
                image.setBackupEnabled (false);   // senza la copia in memoria, che JUCE rilegge dalla scheda a ogni disegno
                juce::Graphics ig (image);
                ig.addTransform (juce::AffineTransform::translation ((float) -area.getX(), (float) -area.getY()).scaled (px));
                make (ig);
                made = key; scale = px; stale = false;
            }
            juce::Graphics::ScopedSaveState ss (g);
            g.setOpacity (opacity);
            g.drawImageTransformed (image, juce::AffineTransform::scale (1.0f / px).translated (area.getPosition().toFloat()));
        }

    private:
        juce::Image image;
        juce::String made;
        float scale = 0.0f;
        bool stale = true;
        /** La scheda grafica si e' riavviata e l'immagine non c'e' piu'. */
        bool lost() const
        {
            if (auto p = image.getPixelData())
                if (auto* e = p->getBackupExtensions()) return e->needsBackup() && ! e->canBackup();
            return false;
        }
    };

    /** A scale come 125% un'immagine a mezzo pixel verrebbe sfocata: allora conviene disegnare come sempre. */
    inline bool onWholePixels (const juce::Graphics& g, const juce::Component& c)
    {
        // il punto nella finestra ha gia' dentro lo zoom del contenuto, che sta anche nella scala del disegno: va tolto una volta
        const float px = const_cast<juce::Graphics&> (g).getInternalContext().getPhysicalPixelScaleFactor() / juce::jmax (0.01f, juce::Component::getApproximateScaleFactorForComponent (&c));
        const auto at = c.getTopLevelComponent()->getLocalPoint (&c, juce::Point<float>()) * px;
        const auto whole = [] (float v) { return std::abs (v - std::round (v)) < 0.02f; };
        return whole (at.x) && whole (at.y);
    }

    /** Lo stesso per un pulsante intero, finche' non chiede lui di ridisegnarsi. */
    class ReadyButton : public juce::CachedComponentImage
    {
    public:
        explicit ReadyButton (juce::Component& c) : owner (c) {}
        void paint (juce::Graphics& g) override
        {
            if (onWholePixels (g, owner)) ready.draw (g, owner.getLocalBounds(), {}, [this] (juce::Graphics& ig) { owner.paintEntireComponent (ig, true); }, owner.getAlpha());
            else owner.paintEntireComponent (g, false);
        }
        bool invalidateAll() override                            { ready.clear(); return true; }
        bool invalidate (const juce::Rectangle<int>&) override   { ready.clear(); return true; }
        void releaseResources() override                         { ready = {}; }

    private:
        juce::Component& owner;
        Ready ready;
    };

    /** Un riquadro di sangue dentro un componente, che lo disegna nel proprio paint. Le misure sono in punti dal suo angolo.
        Si muove 25 volte al secondo con l'audio (15 se la finestra non e' davanti), 15 in silenzio, e ridisegna solo cio' che cambia; e' fermo se nascosto, in
        silenzio dietro altre finestre, o dopo 25 secondi senza suoni e senza mouse. */
    class Vita
    {
    public:
        struct Look
        {
            float film = 8.0f;          // spessore dello strato in alto (0 = niente)
            float drops = 1.0f;         // gocce al secondo a riposo
            juce::Point<float> heart;   // centro del cuore
            float size = 0.0f;          // larghezza del cuore (0 = niente): sale di 0.7 volte sopra il centro e scende di 0.5
            float pool = 0.0f;          // quanto e' alta la pozza in fondo (0 = niente)
            float floor = 0.0f;         // dove le gocce si rompono (0 = escono sotto)
            float cell = 2.0f;          // lato di un quadretto
            float beats = 62.0f;        // battiti al minuto a riposo
            float corner = 0.0f;        // angoli tondi del riquadro
        };

        explicit Vita (juce::Component& c) : owner (c) { clock().all.push_back (this); }
        ~Vita() { auto& a = clock().all; a.erase (std::remove (a.begin(), a.end(), this), a.end()); if (a.empty()) clock().stop(); }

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
            if (area.isEmpty()) return;
            if (! able()) return;
            const bool fresh = w != width || h != height || state.empty();
            if (fresh)
            {
                width = w; height = h;
                state.assign ((size_t) sangue_stato ((uint64_t) w), 0.0f);
                room.assign ((size_t) (2 * (w + 16) * (h + 2)), 0.0f);
                cells.assign ((size_t) (w * h), 0u);
                boxes.assign ((size_t) (4 * ((w + 63) / 64)), 0u);
                pieces.clear();
                for (int x = 0; x < w; x += pieceWidth) pieces.push_back ({ juce::Image (juce::Image::ARGB, juce::jmin (pieceWidth + 1, w - x), h, true), true });
            }
            const float k = 1.0f / look.cell;
            state[0] = 1.0f + (float) ((area.getWidth() * 31 + area.getHeight()) % 997);
            state[2] = look.heart.x * k; state[3] = look.heart.y * k; state[4] = look.size * k * 0.83f;
            state[5] = look.film * k;    state[6] = look.drops;       state[8] = -1.0f;
            state[9] = look.floor * k;   state[10] = look.beats;      state[11] = look.pool * k;
            for (auto& p : pieces) p.old = true;
            settled = false;
            if (fresh) for (int i = 0; i < 150; ++i) step (1.0f / 30.0f);   // gia' bagnato quando appare
            state[23] = 0.0f;   // cambiato qualcosa: si ridipinge tutto
            dirty = true;
            owner.repaint (area);
            clock().start();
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
                if (look.size > 0.0f) g.fillPath (heartPath (look.heart + area.getPosition().toFloat(), look.size * 0.83f));
                if (look.pool > 0.0f) g.fillRect (area.toFloat().removeFromBottom (look.pool));
                return;
            }
            if (dirty) draw();
            g.setOpacity (1.0f);
            g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
            for (size_t i = 0; i < pieces.size(); ++i)
            {
                auto& p = pieces[i];
                const int x = (int) i * pieceWidth;
                if (! g.clipRegionIntersects (onScreen (x, 0, x + p.image.getWidth(), height))) continue;
                if (p.old) refresh (p, x);
                g.drawImageTransformed (p.image, juce::AffineTransform::translation ((float) x, 0.0f).scaled (look.cell).translated (area.getPosition().toFloat()));
            }
        }

        /** Da chi ridisegna gia' a ogni fotogramma: il sangue va al suo passo (uno ogni due), senza ridisegni in piu'. */
        static void pace() { clock().pace(); }

        /** Avanza a mano (schermate e riprese, dove il tempo non e' quello vero). */
        void advance (float seconds) { for (float t = 0.0f; t < seconds && ! state.empty(); t += 1.0f / 30.0f) step (1.0f / 30.0f); dirty = true; }

    private:
        juce::Component& owner;
        juce::Rectangle<int> area;
        Look look;
        int width = 0, height = 0, waited = 0;
        float extra = 0.0f;
        bool dirty = true, settled = false;
        std::vector<float> state, room;
        std::vector<uint32_t> cells, boxes;   // il quadro, e dove e' cambiato all'ultimo passo (4 numeri per riquadro)
        /** Il quadro a pezzi che restano sulla scheda grafica: si rimandano solo quelli cambiati. Una colonna in comune col
            pezzo dopo, cosi' tra i due non si vede una riga quando un quadretto non e' un numero intero di pixel. */
        struct Piece { juce::Image image; bool old; };
        static constexpr int pieceWidth = 256;
        std::vector<Piece> pieces;

        /** Riquadro di quadretti, in punti del componente. */
        juce::Rectangle<int> onScreen (int x0, int y0, int x1, int y1) const
        {
            return (juce::Rectangle<float>::leftTopRightBottom ((float) x0, (float) y0, (float) x1, (float) y1) * look.cell).getSmallestIntegerContainer()
                   .translated (area.getX(), area.getY()).getIntersection (area);
        }

        void refresh (Piece& p, int x)
        {
            juce::Image::BitmapData px (p.image, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < height; ++y) std::memcpy (px.getLinePointer (y), cells.data() + y * width + x, (size_t) px.width * sizeof (uint32_t));
            if (const float r = look.corner / look.cell; r > 0.0f)   // si vuotano qui: ritagliare con un tracciato costa un livello in piu'
            {
                const float right = (float) area.getWidth() / look.cell, low = (float) area.getHeight() / look.cell;
                for (int y = 0; y < height; ++y)
                {
                    const float d = r - juce::jmin ((float) y + 0.5f, low - (float) y - 0.5f);
                    if (d <= 0.0f) continue;
                    const float in = r - std::sqrt (juce::jmax (0.0f, r * r - d * d));
                    auto* line = reinterpret_cast<uint32_t*> (px.getLinePointer (y));
                    for (int i = 0; i < px.width; ++i)
                        if ((float) (x + i) + 0.5f < in || (float) (x + i) + 0.5f > right - in) line[i] = 0;
                }
            }
            p.old = false;
        }

        void step (float dt)
        {
            state[1] = juce::jlimit (0.0f, 1.0f, juce::jmax (pulse(), extra));
            sangue_passo (state.data(), state.size(), (uint64_t) width, (uint64_t) height, dt);
        }

        /** Porta il quadro allo stato di adesso; dice quanti riquadri sono cambiati. */
        int draw()
        {
            const int n = (int) sangue_ridipingi (state.data(), state.size(), (uint64_t) width, (uint64_t) height, room.data(), room.size(),
                                                  cells.data(), cells.size(), boxes.data(), boxes.size());
            for (int i = 0; i < n; ++i)
                for (size_t k = 0; k < pieces.size(); ++k)
                {
                    const int x = (int) k * pieceWidth;
                    if ((int) boxes[(size_t) (4 * i)] < x + pieces[k].image.getWidth() && (int) boxes[(size_t) (4 * i + 2)] > x) pieces[k].old = true;
                }
            dirty = false;
            return n;
        }

        /** Un orologio per tutto il sangue del programma: ogni fotogramma costa quasi uguale, piccolo o grande, quindi le
            aree si muovono insieme e ognuna chiede un ridisegno solo quando si vedrebbe qualcosa. */
        struct Clock : private juce::Timer
        {
            std::vector<Vita*> all;
            void start() { if (! isTimerRunning()) startTimerHz (rate); }
            void stop() { stopTimer(); }
            void pace()
            {
                const double now = juce::Time::getMillisecondCounterHiRes();
                if (now - paced < 1000.0 / rate - 5.0 || all.empty()) return;
                paced = now;
                tick();
            }

        private:
            int rate = 30;
            float quiet = 0.0f;
            double last = 0.0, paced = 0.0;
            juce::Point<int> lastMouse;

            void timerCallback() override { if (juce::Time::getMillisecondCounterHiRes() - paced > 150.0) tick(); }
            void tick()
            {
                pulse() *= 0.95f;   // chi legge i meter lo riscrive di continuo; se smette, si spegne da solo
                const auto at = juce::Desktop::getMousePosition();
                if (at != lastMouse) quiet = 0.0f;
                lastMouse = at;
                const bool off = still();
                const double now = juce::Time::getMillisecondCounterHiRes();
                const float dt = last > 0.0 ? (float) juce::jlimit (0.0, 0.1, (now - last) * 0.001) : 1.0f / 30.0f;
                int wanted = 4;   // fermo: si guarda solo se e' ora di ripartire
                struct Spot { juce::Component* top; juce::Rectangle<int> area; };
                std::vector<Spot> spots;   // un riquadro per finestra: con piu' d'uno Direct2D passa da un livello, che costa
                for (auto* v : all)
                {
                    if (v->area.isEmpty() || v->state.empty()) continue;
                    const auto see = view() ? view() (v->owner) : plainView (v->owner);
                    if (see == Seen::no) continue;
                    if (v->onTick) v->onTick();
                    const bool front = see == Seen::front, loud = pulse() > 0.02f;
                    if (loud) quiet = 0.0f;   // nessuno guarda e niente suona: dopo un po' riposa
                    if (off || ! (loud || (front && (quiet < 25.0f || v->extra > 0.0f)))) continue;
                    wanted = juce::jmax (wanted, front && loud ? 25 : 15);
                    const auto r = v->move (dt);
                    if (r.isEmpty()) continue;
                    auto* top = v->owner.getTopLevelComponent();
                    const auto there = top->getLocalArea (&v->owner, r);
                    const auto s = std::find_if (spots.begin(), spots.end(), [top] (const Spot& x) { return x.top == top; });
                    if (s == spots.end()) spots.push_back ({ top, there });
                    else s->area = s->area.getUnion (there);
                }
                for (auto& s : spots) s.top->repaint (s.area);
                quiet += 1.0f / (float) rate;
                last = wanted > 4 ? now : 0.0;
                if (wanted != rate) { rate = wanted; startTimerHz (rate); }
            }
        };
        static Clock& clock() { static Clock c; return c; }

        /** Un passo; dice dove va ridisegnato il componente (niente se non si vedrebbe la differenza). */
        juce::Rectangle<int> move (float dt)
        {
            const auto m = owner.getMouseXYRelative().toFloat() - area.getPosition().toFloat();
            const bool over = owner.isMouseOver (true) && juce::Rectangle<float> ((float) area.getWidth(), (float) area.getHeight()).contains (m);
            state[7] = m.x / look.cell;
            state[8] = over ? m.y / look.cell : -1.0f;
            if (! settled)   // i pulsanti sopra il sangue, adesso che sono al loro posto
            {
                settled = true;
                for (auto* c : owner.getChildren())
                    if (c->getBounds().intersects (area) && c->getCachedComponentImage() == nullptr
                        && (dynamic_cast<juce::Button*> (c) != nullptr || dynamic_cast<juce::ComboBox*> (c) != nullptr))
                        c->setCachedComponentImage (new ReadyButton (*c));
            }
            step (dt);
            if (state[24] == 0.0f && ++waited < 4) return {};   // solo lo strato, che si muove di frazioni di quadretto
            waited = 0;
            juce::Rectangle<int> r;
            for (int i = 0, n = draw(); i < n; ++i)
            {
                const auto* b = boxes.data() + 4 * i;
                const auto one = onScreen ((int) b[0], (int) b[1], (int) b[2], (int) b[3]);
                r = r.isEmpty() ? one : r.getUnion (one);
            }
            return r;
        }
    };

    /** Un cuore solo, disegnato subito: beat 0..1 dentro il battito, level 0..1 quanto suona. */
    inline void heart (juce::Graphics& g, juce::Point<float> centre, float size, float beat, float level)
    {
        if (! able()) { g.setColour (blood); g.fillPath (heartPath (centre, size * 0.83f)); return; }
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

    /** Sangue fermo, gia' colato: una striscia dal bordo alto di r e una pozza sul fondo. Si dipinge una volta per misura e poi e'
        solo un'immagine, quindi si puo' mettere su ogni pannello. */
    inline void dried (juce::Graphics& g, juce::Rectangle<float> r, float film, float corner = 0.0f, float opacity = 0.85f, float pool = 0.0f)
    {
        const int w = juce::roundToInt (r.getWidth()), tall = juce::roundToInt (r.getHeight());
        if (w < 24 || tall < 8 || ! able()) return;
        const auto strip = [&] (bool top, float depth)
        {
            const int h = juce::jmin (tall, juce::roundToInt (depth * (top ? 6.5f : 2.0f)) + 2), n = (w + 7) / 8 * 8;
            if (! g.clipRegionIntersects ((top ? r.withHeight ((float) h) : r.withTop (r.getBottom() - (float) h)).getSmallestIntegerContainer())) return;
            // le ultime 48 strisce restano pronte: a ogni quadro si confrontano solo pochi numeri
            struct Strip { int w = 0, h = 0, seed = 0; bool top = false; float depth = 0.0f, corner = 0.0f; juce::Image img; };
            static std::array<Strip, 48> strips;   // solo message thread
            static size_t oldest = 0;
            const int seed = (w * 37 + tall * 53) % 991;   // pannelli larghi uguale non colano uguale
            const auto same = std::find_if (strips.begin(), strips.end(), [&] (const Strip& t) { return t.w == w && t.h == h && t.seed == seed && t.top == top && t.depth == depth && t.corner == corner; });
            juce::Image img = same != strips.end() ? same->img : juce::Image();
            if (! img.isValid())
            {
                static std::vector<float> state, room;   // solo message thread
                static std::vector<uint32_t> cells;
                state.assign ((size_t) sangue_stato ((uint64_t) n), 0.0f);
                room.assign ((size_t) (2 * (n + 16) * (h + 2)), 0.0f);
                cells.assign ((size_t) (n * h), 0u);
                state[0] = 1.0f + (float) seed;
                state[8] = -1.0f;
                state[28] = 9.0f;
                (top ? state[5] : state[11]) = depth;
                for (int i = 0; i < 60; ++i) sangue_passo (state.data(), state.size(), (uint64_t) n, (uint64_t) h, 0.1f);
                sangue_dipingi (state.data(), state.size(), (uint64_t) n, (uint64_t) h, room.data(), room.size(), cells.data(), cells.size());
                img = juce::Image (juce::Image::ARGB, w, h, true);
                {
                    juce::Image::BitmapData px (img, juce::Image::BitmapData::writeOnly);
                    for (int y = 0; y < h; ++y)
                    {
                        const float d = corner - ((float) (top ? y : h - 1 - y) + 0.5f), in = d > 0.0f ? corner - std::sqrt (juce::jmax (0.0f, corner * corner - d * d)) : 0.0f;
                        auto* line = reinterpret_cast<uint32_t*> (px.getLinePointer (y));
                        for (int x = 0; x < w; ++x) line[x] = (float) x + 0.5f < in || (float) x + 0.5f > (float) w - in ? 0u : cells[(size_t) (y * n + x)];
                    }
                }
                strips[oldest] = { w, h, seed, top, depth, corner, img };
                oldest = (oldest + 1) % strips.size();
            }
            juce::Graphics::ScopedSaveState ss (g);
            g.setOpacity (opacity);
            g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
            g.drawImageTransformed (img, juce::AffineTransform::translation (std::round (r.getX()), top ? std::round (r.getY()) : std::round (r.getBottom()) - (float) h));
        };
        if (film > 0.0f) strip (true, film);
        if (pool > 0.0f) strip (false, pool);
    }

    /** Schizzi e colature sul fondo: macchie sempre uguali per la stessa misura. */
    inline void splatter (juce::Graphics& g, float w, float h)
    {
        juce::Random rnd ((juce::int64) 31 + (juce::int64) w);
        for (int i = 0, n = juce::jlimit (4, 14, juce::roundToInt (w * h / 130000.0f)); i < n; ++i)
        {
            const juce::Point<float> c (rnd.nextFloat() * w, rnd.nextFloat() * h);
            const float r = 7.0f + 15.0f * rnd.nextFloat();
            juce::Path p;
            p.addEllipse (juce::Rectangle<float> (2.0f * r, 1.8f * r).withCentre (c));
            for (int k = 0; k < 22; ++k)
            {
                const float a = rnd.nextFloat() * juce::MathConstants<float>::twoPi, away = r * (0.8f + 2.2f * rnd.nextFloat() * rnd.nextFloat()), s = r * (0.36f - 0.10f * away / r) * (0.5f + rnd.nextFloat());
                if (s > 0.4f) p.addEllipse (juce::Rectangle<float> (2.0f * s, 2.0f * s).withCentre (c + juce::Point<float> (std::cos (a), std::sin (a)) * away));
            }
            for (int k = 0; k < 3; ++k)   // quello che cola
            {
                const float x = c.x + (rnd.nextFloat() - 0.5f) * r * 1.3f, len = r * (1.5f + 4.0f * rnd.nextFloat()), t = 1.4f + 1.6f * rnd.nextFloat();
                p.addRectangle (x - t * 0.5f, c.y, t, len);
                p.addEllipse (juce::Rectangle<float> (t * 1.9f, t * 2.6f).withCentre ({ x, c.y + len }));
            }
            g.setColour ((i % 3 == 0 ? deep : clot).withAlpha (0.55f));
            g.fillPath (p);
        }
    }

    /** Fondo delle finestre: nero, un alone rosso in alto, la grana a puntini che sale dal basso, e schizzi. Si calcola una volta sola. */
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
        splatter (g, w, h);
        g.setColour (blood.withAlpha (0.45f));
        g.drawRect (0.0f, 0.0f, w, h, 1.0f);
    }
}
