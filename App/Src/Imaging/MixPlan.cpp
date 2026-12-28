#include "Imaging/MixPlan.h"

namespace RetroManager
{

std::string MixPlan::WhyNoLevel() const
{
    if (activeLevel >= 0)
        return {};
    std::string text = mixName.empty() ? "The mix" : "Mix " + mixName;
    if (!gameName.empty())
        text += " for " + gameName;
    if (levels.empty())
        return text + " has no layout";
    text += " has no complete layout";
    bool first = true;
    for (const MixLevelPlan& level : levels)
    {
        text += first ? ": " : "; ";
        first = false;
        text += level.name + " (";
        for (std::size_t i = 0; i < level.missing.size(); ++i)
            text += (i > 0 ? ", " : "") + level.missing[i];
        if (level.missing.empty())
            text += "nothing missing";
        text += ")";
    }
    return text;
}

} // namespace RetroManager
