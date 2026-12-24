// Sposta un file nel Cestino come fa la libreria: RecycleBin <file>. Uscita 0 = nel Cestino, 1 = lasciato dov'era, 2 = sparito.
#include "../Source/Jobs/Jobs.h"
#include <cstdio>

int wmain (int argc, wchar_t** argv)
{
    if (argc < 2) return 3;
    const juce::File f { juce::String (argv[1]) };
    const bool moved = es::moveToRecycleBin (f);
    std::printf ("%s, il file %s\n", moved ? "nel Cestino" : "rifiutato", f.exists() ? "c'e' ancora" : "non c'e' piu'");
    return moved ? 0 : f.exists() ? 1 : 2;
}
