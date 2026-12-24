#include "Jobs.h"
#include <cmath>
#include <filesystem>

namespace es
{

static int utf16Length (const juce::String& s)
{
    return (int) (juce::CharPointer_UTF16::getBytesRequiredFor (s.getCharPointer()) / sizeof (juce::CharPointer_UTF16::CharType));
}

static juce::String trimEnds (juce::String s)
{
    s = s.trim();
    while (s.endsWithChar ('.') || s.endsWithChar (' ')) s = s.dropLastCharacters (1);   // Windows li toglie da solo
    return s;
}

juce::String safeFileName (const juce::String& text, int maxUnits)
{
    juce::String clean;
    for (auto p = text.getCharPointer(); ! p.isEmpty();)
    {
        const auto c = p.getAndAdvance();
        const bool invisible = c < 32 || (c >= 127 && c < 160) || (c >= 0x200b && c <= 0x200f)
                            || (c >= 0x2028 && c <= 0x202e) || (c >= 0x2060 && c <= 0x206f) || c == 0xfeff;
        if (invisible)                                                    clean << ' ';
        else if (juce::String ("<>:\"/\\|?*").containsChar (c))           clean << '-';
        else                                                              clean << juce::String::charToString (c);
    }
    clean = trimEnds (juce::StringArray::fromTokens (clean, " ", {}).joinIntoString (" "));
    while (clean.contains ("  ")) clean = clean.replace ("  ", " ");
    while (utf16Length (clean) > juce::jmax (1, maxUnits)) clean = clean.dropLastCharacters (1);
    clean = trimEnds (clean);

    // nomi di dispositivo riservati, anche con un'estensione
    const auto stem = clean.upToFirstOccurrenceOf (".", false, false).trimEnd().toUpperCase();
    const bool numbered = stem.length() == 4 && (stem.startsWith ("COM") || stem.startsWith ("LPT"))
                       && juce::String (juce::CharPointer_UTF8 ("0123456789\xc2\xb9\xc2\xb2\xc2\xb3")).containsChar (stem[3]);
    if (numbered || juce::StringArray { "CON", "PRN", "AUX", "NUL", "CONIN$", "CONOUT$" }.contains (stem)) clean = "_" + clean;
    return clean.isEmpty() ? juce::String ("Brano") : clean;
}

juce::File createNewFolder (const juce::File& parent, const juce::String& name)
{
    if (parent == juce::File() || parent.createDirectory().failed()) return {};
    for (int i = 1; i < 10000; ++i)
    {
        const auto dir = parent.getChildFile (i == 1 ? name : name + " (" + juce::String (i) + ")");
        std::error_code error;
        // vera solo se la cartella e' stata creata adesso: nessuna corsa tra controllo e creazione
        if (std::filesystem::create_directory (dir.getFullPathName().toWideCharPointer(), error)) return dir;
        if (! dir.exists()) return {};
    }
    return {};
}

bool deleteTempFolder (const juce::File& dir)
{
    for (int attempt = 0; attempt < 40; ++attempt)
    {
        if (! dir.exists() || dir.deleteRecursively()) return true;
        juce::Thread::sleep (50);
    }
    return false;
}

juce::String rangeError (const SeparationOptions& o)
{
    if (! std::isfinite (o.startSeconds) || o.startSeconds < 0.0 || (o.endSeconds && ! std::isfinite (*o.endSeconds)))
        return "Intervallo non valido: controlla inizio e fine.";
    if (o.endSeconds && *o.endSeconds <= o.startSeconds)
        return "Intervallo non valido: la fine deve venire dopo l'inizio.";
    return {};
}

juce::String rangeSuffix (const SeparationOptions& o)
{
    const auto time = [] (double seconds)
    {
        const auto s = (juce::int64) std::llround (seconds);
        return juce::String (s / 60) + "." + juce::String (s % 60).paddedLeft ('0', 2);   // i due punti non sono ammessi nei nomi
    };
    if (! o.endSeconds) return o.startSeconds > 0.0 ? " (da " + time (o.startSeconds) + ")" : juce::String();
    const bool sample = std::abs (*o.endSeconds - o.startSeconds - 30.0) < 0.001;
    return (sample ? " (prova " : " (") + time (o.startSeconds) + "-" + time (*o.endSeconds) + ")";
}

} // namespace es
