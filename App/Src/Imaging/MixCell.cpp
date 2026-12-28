#include "Imaging/MixCell.h"

namespace RetroManager
{

std::string MixCell::Label() const
{
    return configName + " (mix: " + mixName + ")";
}

std::string MixCell::StateLine() const
{
    switch (state)
    {
    case MixCellState::CannotBuild:
        if (!missingText.empty())
            return "Cannot be built: missing " + missingText;
        return problem.empty() ? "Cannot be built" : "Cannot be built: " + problem;
    case MixCellState::Feeds:
        return levelText.empty() ? "Feeds another mix" : "Feeds another mix - " + levelText;
    case MixCellState::Picture:
        break;
    }
    return levelText;
}

std::string MixCell::ToolTip() const
{
    std::string text = Label() + ": " + StateLine() + ".";
    if (state == MixCellState::CannotBuild && !whyNot.empty())
        text += "\n" + whyNot;
    if (state == MixCellState::Feeds)
        text += "\nNo output tag: the mix feeds another mix and is not exported by itself.";
    return text;
}

} // namespace RetroManager
