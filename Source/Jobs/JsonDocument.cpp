#include "Jobs.h"
#include "Win32.h"

namespace es
{

static std::wstring wide (const juce::File& f) { return f.getFullPathName().toWideCharPointer(); }
static juce::File backupOf (const juce::File& f) { return f.getSiblingFile (f.getFileName() + ".bak"); }

static bool readObject (const juce::File& file, juce::var& result)
{
    for (int attempt = 0; attempt < 10; ++attempt)   // un antivirus puo' tenerlo aperto per un attimo
    {
        juce::FileInputStream in (file);
        if (in.openedOk())
            return juce::JSON::parse (in.readEntireStreamAsString(), result).wasOk() && result.isObject();
        juce::Thread::sleep (50);
    }
    return false;
}

juce::var loadDocument (const juce::File& file)
{
    for (const auto& candidate : { file, backupOf (file) })
    {
        juce::var result;
        if (! candidate.existsAsFile()) continue;
        if (readObject (candidate, result)) return result;
        // da parte, cosi' il prossimo salvataggio non lo cancella
        const auto stamp = juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S");
        candidate.moveFileTo (file.getSiblingFile (candidate.getFileName() + ".rovinato-" + stamp).getNonexistentSibling());
    }
    return juce::var (new juce::DynamicObject());
}

bool saveDocument (const juce::File& file, const juce::String& json)
{
    if (file.getParentDirectory().createDirectory().failed()) return false;
    const auto temp = file.getSiblingFile (file.getFileName() + "." + juce::Uuid().toString() + ".tmp");
    bool ok = false;
    {
        juce::FileOutputStream out (temp);
        ok = out.openedOk() && out.writeText (json, false, false, nullptr);
        out.flush();   // fino al disco, prima della sostituzione
        ok = ok && out.getStatus().wasOk();
    }
    for (int attempt = 0; ok && attempt < 20; ++attempt)
    {
        if (win32::replaceFile (wide (file), wide (temp), wide (backupOf (file)))) return true;
        juce::Thread::sleep (50);
    }
    temp.deleteFile();
    return false;
}

//==============================================================================
DiskWorker::DiskWorker (juce::File document) : file (std::move (document)), thread ([this] { loop(); }) {}

DiskWorker::~DiskWorker()
{
    { const std::lock_guard lock (mutex); quit = true; }
    wake.notify_one();
    thread.join();
}

void DiskWorker::save (const juce::var& document)
{
    auto json = juce::JSON::toString (document);
    { const std::lock_guard lock (mutex); pending = std::move (json); }
    wake.notify_one();
}

void DiskWorker::run (std::function<void()> task)
{
    { const std::lock_guard lock (mutex); tasks.push_back (std::move (task)); }
    wake.notify_one();
}

void DiskWorker::loop()
{
    // temporanei rimasti da un arresto improvviso
    for (const auto& old : file.getParentDirectory().findChildFiles (juce::File::findFiles, false, file.getFileName() + ".*.tmp"))
        if (old.getLastModificationTime() < juce::Time::getCurrentTime() - juce::RelativeTime::minutes (10)) old.deleteFile();

    std::unique_lock lock (mutex);
    for (;;)
    {
        wake.wait (lock, [this] { return quit || pending || ! tasks.empty(); });
        if (! pending && tasks.empty()) return;
        const auto json = std::exchange (pending, std::nullopt);
        const auto work = std::exchange (tasks, {});
        lock.unlock();
        if (json && ! saveDocument (file, *json))
            juce::Logger::writeToLog ("Non riesco a salvare " + file.getFullPathName());
        for (const auto& task : work) task();
        lock.lock();
    }
}

//==============================================================================
juce::var toVar (const SeparationOptions& o, bool withRange)
{
    auto* object = new juce::DynamicObject();
    object->setProperty ("modello", o.modelId);
    object->setProperty ("deEco", o.deEcho);
    object->setProperty ("dispositivo", toString (o.device));
    object->setProperty ("formato", toString (o.format));
    if (withRange)
    {
        object->setProperty ("inizio", o.startSeconds);
        if (o.endSeconds) object->setProperty ("fine", *o.endSeconds);
    }
    return object;
}

SeparationOptions optionsFromVar (const juce::var& v, bool withRange)
{
    SeparationOptions o;
    o.modelId = v["modello"].toString();
    o.deEcho = (bool) v["deEco"];
    o.device = deviceFromString (v["dispositivo"].toString());
    o.format = outputFormatFromString (v["formato"].toString());
    if (withRange)
    {
        o.startSeconds = (double) v["inizio"];
        if (v.hasProperty ("fine")) o.endSeconds = (double) v["fine"];
        if (rangeError (o).isNotEmpty()) { o.startSeconds = 0.0; o.endSeconds.reset(); }
    }
    return o;
}

} // namespace es
