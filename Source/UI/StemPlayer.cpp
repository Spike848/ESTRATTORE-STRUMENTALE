#include "StemPlayer.h"

namespace es
{

namespace
{
    constexpr int maxChunk = 8192, readAhead = 88200, numPeaks = 1400;

    juce::File fileFor (const StemFiles& f, int stem)
    {
        switch (stem)
        {
            case StemPlayer::original:       return f.original;
            case StemPlayer::vocals:         return f.vocals;
            case StemPlayer::instrumental:   return f.instrumental;
            case StemPlayer::vocalsWithEcho: return f.vocalsBeforeDeEcho;
            default:                         return {};
        }
    }

    /** Legge tutte le tracce insieme: due canali per traccia. */
    class AllStems : public juce::PositionableAudioSource
    {
    public:
        std::array<std::unique_ptr<juce::AudioFormatReader>, StemPlayer::numStems> readers;
        juce::int64 total = 0;

        void prepareToPlay (int, double) override {}
        void releaseResources() override {}
        void setNextReadPosition (juce::int64 p) override { pos = p; }
        juce::int64 getNextReadPosition() const override  { return pos; }
        juce::int64 getTotalLength() const override       { return total; }
        bool isLooping() const override                   { return false; }

        void getNextAudioBlock (const juce::AudioSourceChannelInfo& info) override
        {
            info.clearActiveBufferRegion();
            pair.setSize (2, info.numSamples, false, false, true);
            for (int s = 0; s < StemPlayer::numStems; ++s)
                if (auto& r = readers[(size_t) s]; r != nullptr && r->read (&pair, 0, info.numSamples, pos, true, true))
                    for (int c = 0; c < 2; ++c)
                        info.buffer->copyFrom (2 * s + c, info.startSample, pair, c, 0, info.numSamples);
            pos += info.numSamples;
        }

    private:
        juce::AudioBuffer<float> pair;
        juce::int64 pos = 0;
    };

    /** Dalle coppie di canali tiene la traccia attiva, con una dissolvenza di circa 10 ms al cambio. */
    class StemMixer : public juce::AudioSource
    {
    public:
        StemMixer (juce::BufferingAudioSource& in, const std::atomic<int>& stem) : input (in), active (stem) { settle(); }

        void settle() { for (int s = 0; s < StemPlayer::numStems; ++s) gains[(size_t) s] = s == active.load() ? 1.0f : 0.0f; }

        void prepareToPlay (int, double) override {}
        void releaseResources() override {}
        void getNextAudioBlock (const juce::AudioSourceChannelInfo& info) override
        {
            info.clearActiveBufferRegion();
            for (int done = 0; done < info.numSamples;)
            {
                const int n = juce::jmin (441, info.numSamples - done);
                input.getNextAudioBlock ({ &all, 0, n });
                const int on = active.load();
                for (int s = 0; s < StemPlayer::numStems; ++s)
                {
                    auto& gain = gains[(size_t) s];
                    const float target = s == on ? 1.0f : 0.0f, step = (float) n / 441.0f;
                    const float next = gain < target ? juce::jmin (target, gain + step) : juce::jmax (target, gain - step);
                    if (gain > 0.0f || next > 0.0f)
                        for (int c = 0; c < 2; ++c)
                            info.buffer->addFromWithRamp (c, info.startSample + done, all.getReadPointer (2 * s + c), n, gain, next);
                    gain = next;
                }
                done += n;
            }
        }

    private:
        juce::BufferingAudioSource& input;
        const std::atomic<int>& active;
        juce::AudioBuffer<float> all { 2 * StemPlayer::numStems, 441 };
        std::array<float, StemPlayer::numStems> gains {};
    };
}

struct StemPlayer::Track
{
    Track (std::unique_ptr<AllStems> s, double fileRate, juce::TimeSliceThread& thread, const std::atomic<int>& stem)
        : rate (fileRate), total (s->total)
    {
        for (int i = 0; i < numStems; ++i) has[(size_t) i] = s->readers[(size_t) i] != nullptr;
        buffering = std::make_unique<juce::BufferingAudioSource> (s.release(), thread, true, readAhead, 2 * numStems, false);
        buffering->prepareToPlay (512, rate);
        mixer = std::make_unique<StemMixer> (*buffering, stem);
        resampler = std::make_unique<juce::ResamplingAudioSource> (mixer.get(), false, 2);
    }

    void moveTo (juce::int64 sample)   // con trackLock preso
    {
        buffering->setNextReadPosition (sample);
        resampler->flushBuffers();
        waiting = true;
        waitedBlocks = 0;
    }

    double rate;
    juce::int64 total;
    std::array<bool, numStems> has {};
    std::unique_ptr<juce::BufferingAudioSource> buffering;
    std::unique_ptr<StemMixer> mixer;
    std::unique_ptr<juce::ResamplingAudioSource> resampler;
    juce::AudioBuffer<float> probe { 2, 1 };
    bool waiting = true;      // dopo uno spostamento si parte solo quando la lettura e' pronta
    int waitedBlocks = 0;
};

//==============================================================================
StemPlayer::StemPlayer()
{
    formats.registerBasicFormats();
    reading.startThread (juce::Thread::Priority::high);
}

StemPlayer::~StemPlayer()
{
    onChange = nullptr;
    unload();
    devices.removeAudioCallback (this);
    devices.closeAudioDevice();
}

const char* StemPlayer::stemName (int s)
{
    static const char* const names[] = { "Originale", "Voce", "Strumentale", "Voce con eco" };
    return names[juce::jlimit (0, (int) numStems - 1, s)];
}

void StemPlayer::load (const juce::String& id, const StemFiles& files, bool startPlaying)
{
    unload();
    playWhenReady = startPlaying;
    entryId = id;
    current = State::loading;
    loadCancelled = std::make_shared<std::atomic<bool>> (false);
    for (int s = 0; s < numStems; ++s)
        if (fileFor (files, s) != juce::File())
        {
            peakData[(size_t) s] = std::make_shared<Peaks>();
            peakData[(size_t) s]->values.resize (numPeaks);
        }

    loader.addJob ([this, files, cancelled = loadCancelled, data = peakData, weak = std::weak_ptr<int> (alive), first = active.load()]
    {
        auto source = std::make_unique<AllStems>();
        double rate = 0.0;
        for (int s = 0; s < numStems && ! cancelled->load(); ++s)
        {
            const auto file = fileFor (files, s);
            if (file == juce::File()) continue;
            std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (file));
            if (r == nullptr || r->lengthInSamples <= 0 || r->sampleRate <= 0.0) continue;
            if (rate <= 0.0) rate = r->sampleRate;
            if (! juce::approximatelyEqual (r->sampleRate, rate)) continue;   // non si potrebbe alternare in sincrono
            source->total = juce::jmax (source->total, r->lengthInSamples);
            source->readers[(size_t) s] = std::move (r);
        }
        if (cancelled->load()) return;
        std::shared_ptr<Track> loaded;
        if (source->total > 0) loaded = std::make_shared<Track> (std::move (source), rate, reading, active);

        {
            // il brano resta nostro e non del messaggio: se l'app si chiude prima, viene distrutto qui e non dopo
            const juce::ScopedLock sl (trackLock);
            pending = std::move (loaded);
        }
        juce::MessageManager::callAsync ([this, weak, cancelled]
        {
            if (weak.expired() || cancelled->load()) return;
            std::shared_ptr<Track> next;
            {
                const juce::ScopedLock sl (trackLock);
                next.swap (pending);
            }
            install (next);
        });

        // forma d'onda: prima la traccia che si sta ascoltando
        juce::Array<int> order { first };
        for (int s : { (int) instrumental, (int) vocals, (int) original, (int) vocalsWithEcho }) order.addIfNotAlreadyThere (s);
        juce::AudioBuffer<float> block (2, 65536);
        for (int s : order)
        {
            auto out = data[(size_t) s];
            if (out == nullptr) continue;
            std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (fileFor (files, s)));
            if (r == nullptr || r->lengthInSamples <= 0) continue;
            int bin = 0;
            float top = 0.0f;
            for (juce::int64 pos = 0; pos < r->lengthInSamples; pos += block.getNumSamples())
            {
                if (cancelled->load()) return;
                const int n = (int) juce::jmin ((juce::int64) block.getNumSamples(), r->lengthInSamples - pos);
                r->read (&block, 0, n, pos, true, true);
                const float* l = block.getReadPointer (0);
                const float* rr = block.getReadPointer (1);
                for (int i = 0; i < n; ++i)
                {
                    const int b = (int) juce::jmin ((juce::int64) numPeaks - 1, (pos + i) * numPeaks / r->lengthInSamples);
                    while (bin < b) { out->values[(size_t) bin++] = top; top = 0.0f; }
                    top = juce::jmax (top, std::abs (l[i]), std::abs (rr[i]));
                }
                out->ready.store (bin, std::memory_order_release);
            }
            while (bin < numPeaks) { out->values[(size_t) bin++] = top; top = 0.0f; }
            out->ready.store (numPeaks, std::memory_order_release);
        }
    });
}

void StemPlayer::install (std::shared_ptr<Track> loaded)
{
    if (loaded == nullptr)
    {
        current = State::failed;
        errorText = utf8 ("Non riesco ad aprire le tracce di questo brano: i file sono stati spostati, cancellati o sono rovinati.");
    }
    else
    {
        if (deviceRate > 0.0) prepareTrack (*loaded);
        {
            const juce::ScopedLock sl (trackLock);
            track = loaded;
        }
        current = State::ready;
        if (! hasStem (active))
            for (int s : { (int) instrumental, (int) vocals, (int) original })
                if (hasStem (s)) { setStem (s); break; }
        {
            const juce::ScopedLock sl (trackLock);
            track->mixer->settle();
        }
        if (playWhenReady) play();
    }
    if (onChange) onChange();
}

void StemPlayer::unload()
{
    playing = playWhenReady = false;
    if (loadCancelled != nullptr) loadCancelled->store (true);
    loader.removeAllJobs (false, 10000);   // il lavoro controlla l'annullamento a ogni blocco
    std::shared_ptr<Track> old, notInstalled;
    {
        const juce::ScopedLock sl (trackLock);
        old.swap (track);
        notInstalled.swap (pending);
    }
    old.reset();
    notInstalled.reset();
    for (auto& p : peakData) p.reset();
    entryId.clear();
    errorText.clear();
    current = State::empty;
}

void StemPlayer::prepareTrack (Track& t)
{
    t.resampler->setResamplingRatio (t.rate / deviceRate);
    t.resampler->prepareToPlay (deviceBlock, deviceRate);
}

bool StemPlayer::play()
{
    if (current == State::loading) return playWhenReady = true;
    if (track == nullptr) return false;
    auto* device = devices.getCurrentAudioDevice();
    if (device == nullptr || ! device->isPlaying())
    {
        const auto problem = devices.initialiseWithDefaultDevices (0, 2);
        device = devices.getCurrentAudioDevice();
        if (problem.isNotEmpty() || device == nullptr)
        {
            errorText = utf8 ("Non riesco ad aprire l'uscita audio di Windows. Controlla che le casse o le cuffie siano collegate.");
            return false;
        }
        if (! deviceOpened) { devices.addAudioCallback (this); deviceOpened = true; }
    }
    errorText.clear();
    playing = true;
    return true;
}

void StemPlayer::seek (double seconds)
{
    if (track == nullptr) return;
    const juce::ScopedLock sl (trackLock);
    track->moveTo (juce::jlimit ((juce::int64) 0, juce::jmax ((juce::int64) 0, track->total - 1), (juce::int64) (seconds * track->rate)));
}

double StemPlayer::position() const { return track == nullptr ? 0.0 : juce::jmin (length(), (double) track->buffering->getNextReadPosition() / track->rate); }
double StemPlayer::length() const   { return track == nullptr ? 0.0 : (double) track->total / track->rate; }

bool StemPlayer::hasStem (int s) const { return track != nullptr && juce::isPositiveAndBelow (s, (int) numStems) && track->has[(size_t) s]; }
void StemPlayer::setStem (int s)       { if (hasStem (s)) active = s; }

std::shared_ptr<const StemPlayer::Peaks> StemPlayer::peaks (int s) const
{
    return juce::isPositiveAndBelow (s, (int) numStems) ? peakData[(size_t) s] : nullptr;
}

juce::String StemPlayer::outputName() const
{
    auto* d = devices.getCurrentAudioDevice();
    return d != nullptr && d->isOpen() ? d->getName() : juce::String();
}

//==============================================================================
void StemPlayer::audioDeviceAboutToStart (juce::AudioIODevice* d)
{
    const juce::ScopedLock sl (trackLock);
    deviceRate = d->getCurrentSampleRate();
    deviceBlock = juce::jmax (64, d->getCurrentBufferSizeSamples());
    scratch.setSize (2, maxChunk);
    gate = 0.0f;
    if (track != nullptr) prepareTrack (*track);
}

void StemPlayer::audioDeviceStopped() { playing = false; }   // cuffie staccate, scheda spenta: ci si ferma dove si era

void StemPlayer::audioDeviceIOCallbackWithContext (const float* const*, int, float* const* out, int channels, int n, const juce::AudioIODeviceCallbackContext&)
{
    for (int c = 0; c < channels; ++c)
        if (out[c] != nullptr) juce::FloatVectorOperations::clear (out[c], n);
    const juce::ScopedTryLock sl (trackLock);
    if (sl.isLocked() && track != nullptr) render (out, channels, n);
}

void StemPlayer::render (float* const* out, int channels, int numSamples)
{
    for (int done = 0; done < numSamples;)
    {
        const bool want = playing.load();
        if (! want && gate <= 0.0f) return;
        const int n = juce::jmin (maxChunk, numSamples - done);
        if (track->waiting)
        {
            const int needed = juce::jmin (readAhead / 2, (int) (n * track->rate / deviceRate) + 16);
            if (! track->buffering->waitForNextAudioBlockReady ({ &track->probe, 0, needed }, 0) && ++track->waitedBlocks < 400) return;
            track->waiting = false;
            gate = 0.0f;
        }
        track->resampler->getNextAudioBlock ({ &scratch, 0, n });
        const float target = want ? 1.0f : 0.0f, vol = volume.load();
        scratch.applyGainRamp (0, n, gate * lastVolume, target * vol);
        gate = target;
        lastVolume = vol;
        levelL = juce::jmax (levelL.load(), scratch.getMagnitude (0, 0, n));
        levelR = juce::jmax (levelR.load(), scratch.getMagnitude (1, 0, n));
        if (channels == 1)
        {
            if (out[0] != nullptr)
                for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::addWithMultiply (out[0] + done, scratch.getReadPointer (c), 0.5f, n);
        }
        else
            for (int c = 0; c < juce::jmin (2, channels); ++c)
                if (out[c] != nullptr) juce::FloatVectorOperations::copy (out[c] + done, scratch.getReadPointer (c), n);
        done += n;

        if (track->buffering->getNextReadPosition() >= track->total)   // fine del brano: si torna all'inizio, fermi
        {
            playing = false;
            gate = 0.0f;
            track->moveTo (0);
            return;
        }
    }
}

void StemPlayer::renderOffline (juce::AudioBuffer<float>& b, double sampleRate)
{
    const juce::ScopedLock sl (trackLock);
    if (! juce::approximatelyEqual (deviceRate, sampleRate) || scratch.getNumSamples() < maxChunk)
    {
        deviceRate = sampleRate;
        deviceBlock = b.getNumSamples();
        scratch.setSize (2, maxChunk);
        if (track != nullptr) prepareTrack (*track);
    }
    b.clear();
    if (track != nullptr) render (b.getArrayOfWritePointers(), b.getNumChannels(), b.getNumSamples());
}

} // namespace es
