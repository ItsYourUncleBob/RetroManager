#pragma once

#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

#include "Models/GDETableModel.h"
#include "Signals.h"

namespace GenericData
{
class DDProperty;
class GDDocument;
class GDObject;
class GDItem;
} // namespace GenericData

namespace RetroManager
{

class RetroGame;
class RetroSystem;

// The games of one system as a table, for RetroGamesTablePanel: the columns are chosen here (the library's data table shows every property
// of the class: about seventy for a game). Name, Included, Ranking (OurRanking), Rating, Dump (DumpStatus), Region, Source (the name of
// SourceForRom) and ROM (RomPath).
//
// The model reads the games at paint time and follows the document's signals, so every command, undo and redo keeps the rows in step. A sort
// is view state (the project's child order is not touched): a stable sort of the row list by one column, kept while games change (a game that
// changes does not move until the next sort). Games that are added or removed make the rows dirty and emit Reset once; they are collected
// again when the view next asks, so adding 5,000 games (an import) costs one rebuild and not 5,000.
class RetroGamesTableModel : public GenericData::GDETableModel
{
public:
    enum Column
    {
        NameColumn,
        IncludedColumn,
        RankingColumn,
        RatingColumn,
        DumpColumn,
        RegionColumn,
        SourceColumn,
        RomColumn,
        ColumnTotal
    };

    RetroGamesTableModel();
    ~RetroGamesTableModel() override;
    RetroGamesTableModel(const RetroGamesTableModel&) = delete;
    RetroGamesTableModel& operator=(const RetroGamesTableModel&) = delete;

    // Follows a document (null for none); the system is dropped.
    void SetDocument(GenericData::GDDocument* document);
    // Shows the games of a system (null for none); the sort is dropped.
    void SetSystem(RetroSystem* system);
    RetroSystem* System() const { return m_system; }
    // Shows only the games whose name contains `text` (case-insensitive); "" shows all.
    void SetSearchText(std::string text);
    const std::string& SearchText() const { return m_search; }

    // The game of a row, or null.
    RetroGame* GameAt(int row) const;
    // The row that shows a game, or -1.
    int RowOf(const GenericData::GDObject* object) const;
    // The games of the system, shown or not.
    std::size_t GameCount() const;
    int SortColumn() const { return m_sortColumn; }
    bool SortAscending() const { return m_sortAscending; }
    // True while the model emits Reset: listeners keep their selection quiet meanwhile.
    bool IsBusy() const { return m_busy > 0; }

    // The name of the system or the number of games changed (the panel's label).
    GenericData::Signal<> LabelChanged;

    // --- GDETableModel -----------------------------------------------------------------------------
    int RowCount() const override;
    int ColumnCount() const override { return ColumnTotal; }
    GenericData::GDETableColumn Column(int column) const override;
    std::string CellText(int row, int column) const override;
    std::string CellColorToken(int row, int column) const override;
    void RequestSort(int column, bool ascending) override;

private:
    void ConnectDocument();
    // Collects the rows when they are dirty.
    void Refresh() const;
    void Rebuild();
    void MarkDirty();
    void ApplySort();
    // Every row is painted again (a source's name shows in many rows).
    void RepaintRows();
    bool Passes(const RetroGame& game) const;
    // The name of the source the ROM came from; empty when there is none in the project.
    std::string SourceText(const RetroGame& game) const;

    void OnPropertyChanged(GenericData::GDObject& object, const GenericData::DDProperty& property);
    void OnObjectAdded(GenericData::GDObject& object);
    void OnObjectRemoving(GenericData::GDObject& object);
    void OnChildrenReordered(GenericData::GDItem& parent);

    GenericData::GDDocument* m_document = nullptr;
    RetroSystem* m_system = nullptr;
    std::string m_search;
    std::string m_searchLower;
    // The rows are rebuilt on demand: mutable because the const accessors collect them.
    mutable std::vector<RetroGame*> m_rows;
    mutable std::unordered_map<const GenericData::GDObject*, int> m_rowOf;
    mutable bool m_dirty = false;
    int m_sortColumn = -1;
    bool m_sortAscending = true;
    int m_busy = 0;
    std::vector<GenericData::Connection> m_connections;
};

} // namespace RetroManager
