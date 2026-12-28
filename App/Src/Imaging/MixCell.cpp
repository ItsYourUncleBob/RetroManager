#include "Imaging/MixCell.h"

namespace RetroManager
{

std::string MixCell::Label() const
{
    return configName + " (mix: " + mixName + ")";
}

std::string MixCell::StateLine() const
{
    std::string text;
    switch (state)
    {
    case MixCellState::Generated:
        text = "Generated";
        break;
    case MixCellState::Stale:
        text = "Stale";
        break;
    case MixCellState::NotGenerated:
        text = "Not generated";
        break;
    case MixCellState::Feeds:
        text = "Feeds another mix";
        break;
    case MixCellState::CannotBuild:
        if (!missingText.empty())
            return "Cannot be built: missing " + missingText;
        return problem.empty() ? "Cannot be built" : "Cannot be built: " + problem;
    }
    if (!levelText.empty())
        text += " - " + levelText;
    return text;
}

std::string MixCell::ToolTip() const
{
    std::string text = Label() + ": " + StateLine() + ".";
    if (state == MixCellState::CannotBuild && !whyNot.empty())
        text += "\n" + whyNot;
    if (!problem.empty() && state != MixCellState::CannotBuild)
        text += "\n" + problem;
    if (!outputRelative.empty())
        text += "\nOutput: " + outputRelative;
    else if (state == MixCellState::Feeds)
        text += "\nNo output tag: no file is made, the mix feeds another mix.";
    if (notScraped)
        text += "\nThe game has not been scraped, so no picture is generated for it yet.";
    return text;
}

} // namespace RetroManager
