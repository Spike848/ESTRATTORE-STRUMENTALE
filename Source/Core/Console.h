#pragma once
#include <JuceHeader.h>

void esConsoleWrite (const char* utf8, bool toStderr);   // Console.cpp

namespace es
{
    /** Scrive una riga su stdout (o stderr) in UTF-8, anche se l'exe e' un programma a finestre. */
    inline void consoleLine (const juce::String& text, bool toStderr = false) { esConsoleWrite (text.toRawUTF8(), toStderr); }
}
