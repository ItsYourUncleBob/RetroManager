#include "Imaging/MixGenerateTypes.h"

namespace RetroManager
{

namespace
{

void Lines(std::string& text, const std::vector<MixGenerateEntry>& entries)
{
    for (const MixGenerateEntry& entry : entries)
        text += "  " + entry.systemId + "/" + entry.outputTag + "/" + entry.gameName + ": " + entry.text + "\n";
}

} // namespace

std::string MixGenerateReport::Text() const
{
    std::string text = "Generated " + std::to_string(generated.size()) + " pictures, " + std::to_string(upToDate) + " up to date, " + std::to_string(removed.size()) +
                       " removed, " + std::to_string(cannotBuild.size()) + " cannot be built, " + std::to_string(failed.size()) + " failed";
    if (cancelled)
        text += ", cancelled with " + std::to_string(notProcessed) + " not looked at";
    text += "\n";
    Lines(text, failed);
    Lines(text, removed);
    Lines(text, cannotBuild);
    for (const std::string& note : notes)
        text += "  " + note + "\n";
    return text;
}

} // namespace RetroManager
