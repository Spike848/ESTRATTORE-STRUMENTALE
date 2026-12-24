#include "Jobs.h"
#include "Win32.h"
#include <algorithm>

namespace es
{

static juce::File fileFrom (const juce::var& v)
{
    const auto path = v.toString();
    return juce::File::isAbsolutePath (path) ? juce::File (path) : juce::File();
}

static std::vector<juce::File> stems (const LibraryEntry& e)
{
    return { e.files.original, e.files.vocals, e.files.instrumental, e.files.vocalsBeforeDeEcho };
}

class Library : public ILibrary
{
public:
    Library (const juce::File& file, std::function<bool (const juce::File&)> trash)
        : list (load (file)), moveToTrash (std::move (trash)), disk (file) {}

    std::vector<LibraryEntry> entries() const override { return list; }

    std::optional<LibraryEntry> find (const juce::String& id) const override
    {
        for (const auto& e : list) if (e.id == id) return e;
        return std::nullopt;
    }

    juce::String add (LibraryEntry e) override
    {
        JUCE_ASSERT_MESSAGE_THREAD
        e.id = juce::Uuid().toString();
        if (e.created == juce::Time()) e.created = juce::Time::getCurrentTime();
        const auto id = e.id;
        list.insert (list.begin(), std::move (e));
        changed();
        return id;
    }

    void remove (const juce::String& id, bool filesToTrash) override
    {
        JUCE_ASSERT_MESSAGE_THREAD
        const auto it = std::find_if (list.begin(), list.end(), [&id] (const auto& e) { return e.id == id; });
        if (it == list.end()) return;
        const auto removed = *it;
        list.erase (it);
        std::vector<juce::File> files;
        if (filesToTrash)
            for (const auto& f : stems (removed))
                if (f != juce::File() && f.getFullPathName() != removed.source && ! isUsed (f)) files.push_back (f);
        changed();   // prima i listener, cosi' il lettore puo' chiudere i file
        if (files.empty()) return;
        disk.run ([files, trash = moveToTrash]
        {
            for (const auto& f : files)
            {
                for (int attempt = 0; attempt < 20 && f.existsAsFile() && ! trash (f); ++attempt) juce::Thread::sleep (100);
                const auto dir = f.getParentDirectory();
                if (dir.getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 0) dir.deleteFile();   // solo se vuota
            }
        });
    }

    void addListener (Listener* l) override    { listeners.add (l); }
    void removeListener (Listener* l) override { listeners.remove (l); }

private:
    /** Un altro brano usa il file come traccia o come sorgente. */
    bool isUsed (const juce::File& f) const
    {
        return std::any_of (list.begin(), list.end(), [&f] (const auto& e)
        {
            const auto s = stems (e);
            return e.source == f.getFullPathName() || std::find (s.begin(), s.end(), f) != s.end();
        });
    }

    void changed()
    {
        juce::Array<juce::var> items;
        for (const auto& e : list)
        {
            auto* object = new juce::DynamicObject();
            items.add (object);
            object->setProperty ("id", e.id);
            object->setProperty ("titolo", e.title);
            object->setProperty ("sorgente", e.source);
            object->setProperty ("creato", e.created.toMilliseconds());
            object->setProperty ("opzioni", toVar (e.options, true));
            object->setProperty ("dispositivoUsato", toString (e.deviceUsed));
            object->setProperty ("durata", e.durationSeconds);
            object->setProperty ("originale", e.files.original.getFullPathName());
            object->setProperty ("voce", e.files.vocals.getFullPathName());
            object->setProperty ("strumentale", e.files.instrumental.getFullPathName());
            object->setProperty ("vocePrimaDelDeEco", e.files.vocalsBeforeDeEcho.getFullPathName());
        }
        auto* object = new juce::DynamicObject();
        const juce::var document (object);
        object->setProperty ("versione", 1);
        object->setProperty ("brani", items);
        disk.save (document);
        listeners.call ([] (Listener& l) { l.libraryChanged(); });
    }

    static std::vector<LibraryEntry> load (const juce::File& file)
    {
        std::vector<LibraryEntry> result;
        const auto document = loadDocument (file);
        const auto* items = document["brani"].getArray();
        if (items == nullptr) return result;
        for (const auto& v : *items)
        {
            LibraryEntry e;
            e.id = v["id"].toString();
            e.title = v["titolo"].toString();
            e.source = v["sorgente"].toString();
            e.created = juce::Time ((juce::int64) v["creato"]);
            e.options = optionsFromVar (v["opzioni"], true);
            e.deviceUsed = deviceFromString (v["dispositivoUsato"].toString());
            e.durationSeconds = (double) v["durata"];
            e.files = { fileFrom (v["originale"]), fileFrom (v["voce"]), fileFrom (v["strumentale"]), fileFrom (v["vocePrimaDelDeEco"]) };
            const bool usable = e.id.isNotEmpty() && e.files.vocals != juce::File() && e.files.instrumental != juce::File();
            if (usable) result.push_back (std::move (e));
        }
        return result;
    }

    std::vector<LibraryEntry> list;   // dal piu' recente
    juce::ListenerList<Listener> listeners;
    const std::function<bool (const juce::File&)> moveToTrash;
    DiskWorker disk;
};

std::unique_ptr<ILibrary> createLibrary (const juce::File& file, std::function<bool (const juce::File&)> moveToTrash)
{
    return std::make_unique<Library> (file, std::move (moveToTrash));
}

bool moveToRecycleBin (const juce::File& f) { return win32::moveToRecycleBin (f.getFullPathName().toWideCharPointer()); }

std::unique_ptr<ILibrary> createLibrary()
{
    return createLibrary (AppPaths::userData().getChildFile ("libreria.json"), moveToRecycleBin);
}

} // namespace es
