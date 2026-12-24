#include "Types.h"

namespace es::AppPaths
{

static juce::File exeDir()
{
    return juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
}

juce::File models() { return exeDir().getChildFile ("models"); }
juce::File ffmpeg() { return exeDir().getChildFile ("tools").getChildFile ("ffmpeg.exe"); }

juce::File userData()
{
    auto dir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Estrattore Strumentale");
    dir.createDirectory();
    return dir;
}

juce::File defaultOutput()
{
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Estrattore Strumentale");
}

juce::File temp()
{
    return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Estrattore Strumentale");
}

} // namespace es::AppPaths
