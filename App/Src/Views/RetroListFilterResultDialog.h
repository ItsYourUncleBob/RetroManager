#pragma once

#include <memory>

#include "Curation/ListFilterTypes.h"
#include "Dialogs/GDEDialog.h"
#include "Views/RetroTextTableModel.h"

namespace GenericData
{
class GDELabel;
class GDETableView;
} // namespace GenericData

namespace RetroManager
{

// What Filter By List File did, shown after it did it: the counts (games included and excluded, entries matched and not, the
// MaxGamesToKeep limit), the list entries that no game matched, and the matches by title that scored low (list title, game, score).
// Informational: the filter is applied already; the only button is Close, and the text says that Undo reverts it. Asynchronous like every
// dialog of the library: add it with GDEApplication::AddWindow and Open().
class RetroListFilterResultDialog : public GenericData::GDEDialog
{
public:
    RetroListFilterResultDialog(GenericData::GDEWindow& parent, const ListFilterResult& result);
    ~RetroListFilterResultDialog() override;

    // The counts as lines of text, as shown above the tables.
    const std::vector<std::string>& SummaryLines() const { return m_lines; }
    // The two tables and their models.
    GenericData::GDETableView* UnmatchedTable() const { return m_unmatchedTable; }
    GenericData::GDETableView* LowConfidenceTable() const { return m_lowTable; }
    const RetroTextTableModel& UnmatchedModel() const { return *m_unmatched; }
    const RetroTextTableModel& LowConfidenceModel() const { return *m_low; }

private:
    std::vector<std::string> m_lines;
    std::unique_ptr<RetroTextTableModel> m_unmatched;
    std::unique_ptr<RetroTextTableModel> m_low;
    GenericData::GDETableView* m_unmatchedTable = nullptr;
    GenericData::GDETableView* m_lowTable = nullptr;
};

} // namespace RetroManager
