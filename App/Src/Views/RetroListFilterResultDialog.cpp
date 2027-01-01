#include "Views/RetroListFilterResultDialog.h"

#include <format>

#include "Layout/GDEBoxLayout.h"
#include "Widgets/GDELabel.h"
#include "Widgets/GDETableView.h"

namespace RetroManager
{

using namespace GenericData;

RetroListFilterResultDialog::RetroListFilterResultDialog(GDEWindow& parent, const ListFilterResult& result)
    : GDEDialog(parent, "Filter By List File", {680.0f, 600.0f})
{
    m_lines.push_back(std::format("{}: list '{}' ({} entries)", result.systemName, result.listFileName, result.listEntries));
    m_lines.push_back(std::format("{} of {} games included, {} excluded", result.included, result.gamesLooked, result.excluded));
    if (result.maxGamesToKeep != 0)
        m_lines.push_back(std::format("MaxGamesToKeep is {}: {} matched {} left out by the limit", result.maxGamesToKeep, result.cutByLimit,
                                      result.cutByLimit == 1 ? "game was" : "games were"));
    if (result.leftAlone != 0)
        m_lines.push_back(std::format("{} {} of sources with NewGamesNotIncluded {} left alone", result.leftAlone, result.leftAlone == 1 ? "game" : "games",
                                      result.leftAlone == 1 ? "was" : "were"));
    m_lines.push_back(std::format("{} entries matched a game ({} by LaunchBox id, {} by title), {} did not", result.matched, result.matchedByLaunchBox,
                                  result.matchedByTitle, result.unmatched.size()));
    if (!result.launchBoxNote.empty())
        m_lines.push_back("LaunchBox: " + result.launchBoxNote);
    m_lines.push_back("The filter has been applied. Edit > Undo reverts it.");

    m_unmatched = std::make_unique<RetroTextTableModel>(std::vector<GDETableColumn>{{"List entry", 560.0f, false}});
    for (const std::string& entry : result.unmatched)
        m_unmatched->AddRow({entry});
    m_low = std::make_unique<RetroTextTableModel>(
        std::vector<GDETableColumn>{{"List entry", 250.0f, false}, {"Matched game", 300.0f, false}, {"Score", 60.0f, false, GDEAlignment::Right | GDEAlignment::VCenter}});
    for (const ListFilterMatch& match : result.lowConfidence)
        m_low->AddRow({match.listTitle, match.gameName, std::format("{:.2f}", match.score)});

    auto body = std::make_unique<GDEWidget>("retroListFilterBody");
    auto bodyLayout = std::make_unique<GDEBoxLayout>(GDEOrientation::Vertical);
    GDEBoxLayout* column = bodyLayout.get();
    body->SetLayout(std::move(bodyLayout));
    for (std::size_t i = 0; i < m_lines.size(); ++i)
    {
        GDELabel* line = body->AddChild(std::make_unique<GDELabel>(m_lines[i]));
        if (i + 1 == m_lines.size())
            line->SetColorToken("@TextMuted");
        column->AddWidget(line, 0.0f);
    }
    GDELabel* unmatchedTitle = body->AddChild(std::make_unique<GDELabel>(std::format("Not matched ({})", result.unmatched.size())));
    column->AddWidget(unmatchedTitle, 0.0f);
    m_unmatchedTable = body->AddChild(std::make_unique<GDETableView>());
    m_unmatchedTable->SetModel(m_unmatched.get());
    m_unmatchedTable->SetSelectionMode(GDESelectionMode::Single);
    column->AddWidget(m_unmatchedTable, 1.0f);
    GDELabel* lowTitle = body->AddChild(
        std::make_unique<GDELabel>(std::format("Low confidence ({}): a title match scoring under {:.2f}", result.lowConfidence.size(), 0.90f)));
    column->AddWidget(lowTitle, 0.0f);
    m_lowTable = body->AddChild(std::make_unique<GDETableView>());
    m_lowTable->SetModel(m_low.get());
    m_lowTable->SetSelectionMode(GDESelectionMode::Single);
    column->AddWidget(m_lowTable, 1.0f);
    SetContent(std::move(body));
    AddButton("Close", GDEDialogResult::Close, true);
}

RetroListFilterResultDialog::~RetroListFilterResultDialog()
{
    // The tables belong to the dialog's widgets, which outlive these members: they stop showing the models first.
    m_unmatchedTable->SetModel(nullptr);
    m_lowTable->SetModel(nullptr);
}

} // namespace RetroManager
