#include "Jobs.h"
#include <cmath>

namespace es
{

class SettingsStore : public ISettingsStore
{
public:
    explicit SettingsStore (const juce::File& file) : current (load (file)), disk (file) {}

    Settings get() const override { return current; }

    void set (const Settings& s) override
    {
        JUCE_ASSERT_MESSAGE_THREAD
        current = s;
        current.options.startSeconds = 0.0;
        current.options.endSeconds.reset();
        if (current.outputDir == juce::File()) current.outputDir = AppPaths::defaultOutput();

        auto saved = current.options;
        // la scelta predefinita resta "automatica": passa da sola a una modalita' migliore installata dopo
        if (saved.modelId == defaultModelId()) saved.modelId.clear();
        auto* object = new juce::DynamicObject();
        const juce::var document (object);
        object->setProperty ("versione", 1);
        object->setProperty ("opzioni", toVar (saved, false));
        object->setProperty ("cartella", current.outputDir == AppPaths::defaultOutput() ? juce::String() : current.outputDir.getFullPathName());
        object->setProperty ("volume", current.volume);
        object->setProperty ("zoom", current.zoom);
        disk.save (document);
    }

private:
    static Settings load (const juce::File& file)
    {
        const auto document = loadDocument (file);
        Settings s;
        const auto number = [&document] (const char* name, double fallback, double low, double high)
        {
            const auto& v = document[name];
            const double d = v.isDouble() || v.isInt() || v.isInt64() ? (double) v : fallback;
            return std::isfinite (d) ? juce::jlimit (low, high, d) : fallback;
        };
        if (document["opzioni"].isObject())
        {
            const auto fallback = s.options.modelId;
            s.options = optionsFromVar (document["opzioni"], false);
            if (! isInstalled (s.options.modelId)) s.options.modelId = fallback;   // anche vuoto o sconosciuto
        }
        const auto path = document["cartella"].toString();
        s.outputDir = juce::File::isAbsolutePath (path) ? juce::File (path) : AppPaths::defaultOutput();
        s.volume = number ("volume", s.volume, 0.0, 1.0);
        s.zoom = number ("zoom", s.zoom, 0.25, 4.0);
        return s;
    }

    Settings current;
    DiskWorker disk;
};

std::unique_ptr<ISettingsStore> createSettingsStore (const juce::File& file) { return std::make_unique<SettingsStore> (file); }
std::unique_ptr<ISettingsStore> createSettingsStore() { return createSettingsStore (AppPaths::userData().getChildFile ("impostazioni.json")); }

} // namespace es
