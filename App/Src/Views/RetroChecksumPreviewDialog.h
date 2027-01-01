#pragma once

#include <memory>
#include <set>
#include <string>
#include <vector>

#include "Dialogs/GDEDialog.h"
#include "Hashing/ChecksumPlan.h"

namespace GenericData
{
class GDEButton;
class GDECheckBox;
} // namespace GenericData

namespace RetroManager
{

// What Write Missing Checksums would do, shown before any file is read or written: one row per system with something to fill (a check
// box with the system, the games in its list, how many are to fill and how many are left out), the totals with the reasons, the
// problems, and that a backup is kept and Undo does not reverse the writing. Cancel is the default button.
class RetroChecksumPreviewDialog : public GenericData::GDEDialog
{
public:
    struct Row
    {
        std::string folderName;
        std::size_t games = 0;
        std::size_t toFill = 0;
        std::size_t leftOut = 0;
        GenericData::GDECheckBox* box = nullptr;
    };

    RetroChecksumPreviewDialog(GenericData::GDEWindow& parent, std::shared_ptr<const ChecksumPlan> plan);

    const std::shared_ptr<const ChecksumPlan>& Plan() const { return m_plan; }
    const std::vector<Row>& Rows() const { return m_rows; }
    // The lines under the table.
    const std::vector<std::string>& Lines() const { return m_lines; }
    // The folder names of the ticked rows.
    [[nodiscard]] std::set<std::string> SelectedSystems() const;
    GenericData::GDEButton* WriteButton() const { return m_write; }
    GenericData::GDEButton* CancelButton() const { return m_cancel; }

private:
    void OnToggled(bool checked);

    std::shared_ptr<const ChecksumPlan> m_plan;
    std::vector<Row> m_rows;
    std::vector<std::string> m_lines;
    GenericData::GDEButton* m_write = nullptr;
    GenericData::GDEButton* m_cancel = nullptr;
};

} // namespace RetroManager
