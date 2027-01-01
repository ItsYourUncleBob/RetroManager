#include "Views/RetroGamesTableModel.h"

#include <algorithm>
#include <cstdint>
#include <format>

#include "DDProperty.h"
#include "Data/Games/RetroFilesSource.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "GDDocument.h"
#include "StringUtil.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

constexpr const char* DumpNames[] = {"NotChecked", "Known", "Unknown"};

std::string DumpText(DumpStatus status)
{
    const auto index = static_cast<std::size_t>(status);
    return index < std::size(DumpNames) ? DumpNames[index] : "";
}

// What a row is sorted by in one column.
struct SortKey
{
    std::string text;       // the lower-cased text for text columns
    double number = 0.0;    // the number for the number columns
    bool unranked = false;  // sorts after every ranked game
    const RetroGame* game = nullptr;
};

} // namespace

RetroGamesTableModel::RetroGamesTableModel() = default;

RetroGamesTableModel::~RetroGamesTableModel() = default;

void RetroGamesTableModel::SetDocument(GDDocument* document)
{
    if (document == m_document)
        return;
    for (Connection& connection : m_connections)
        connection.Disconnect();
    m_connections.clear();
    m_document = document;
    ConnectDocument();
    SetSystem(nullptr);
}

void RetroGamesTableModel::ConnectDocument()
{
    if (m_document == nullptr)
        return;
    m_connections.push_back(m_document->PropertyChanged.Connect(this, &RetroGamesTableModel::OnPropertyChanged));
    m_connections.push_back(m_document->ObjectAdded.Connect(this, &RetroGamesTableModel::OnObjectAdded));
    m_connections.push_back(m_document->ObjectRemoving.Connect(this, &RetroGamesTableModel::OnObjectRemoving));
    m_connections.push_back(m_document->ChildrenReordered.Connect(this, &RetroGamesTableModel::OnChildrenReordered));
}

void RetroGamesTableModel::SetSystem(RetroSystem* system)
{
    m_system = system;
    m_sortColumn = -1;
    m_sortAscending = true;
    Rebuild();
}

void RetroGamesTableModel::SetSearchText(std::string text)
{
    if (text == m_search)
        return;
    m_search = std::move(text);
    m_searchLower = StringUtil::ToLowerUnicode(m_search);
    Rebuild();
}

bool RetroGamesTableModel::Passes(const RetroGame& game) const
{
    return m_searchLower.empty() || StringUtil::ToLowerUnicode(game.Name()).find(m_searchLower) != std::string::npos;
}

void RetroGamesTableModel::Refresh() const
{
    if (!m_dirty)
        return;
    const_cast<RetroGamesTableModel*>(this)->Rebuild();
}

void RetroGamesTableModel::MarkDirty()
{
    if (m_dirty)
        return;
    m_dirty = true;
    ++m_busy;
    Reset.Emit();
    --m_busy;
    LabelChanged.Emit();
}

void RetroGamesTableModel::Rebuild()
{
    m_dirty = false;
    m_rows.clear();
    if (m_system != nullptr)
    {
        m_rows.reserve(m_system->Children().size());
        for (const auto& child : m_system->Children())
        {
            auto* game = dynamic_cast<RetroGame*>(child.get());
            if (game != nullptr && Passes(*game))
                m_rows.push_back(game);
        }
    }
    ApplySort();
    m_rowOf.clear();
    m_rowOf.reserve(m_rows.size());
    for (std::size_t i = 0; i < m_rows.size(); ++i)
        m_rowOf.emplace(m_rows[i], static_cast<int>(i));
    ++m_busy;
    Reset.Emit();
    --m_busy;
    LabelChanged.Emit();
}

void RetroGamesTableModel::ApplySort()
{
    if (m_sortColumn < 0 || m_sortColumn >= ColumnTotal || m_rows.empty())
        return;
    std::vector<SortKey> keys(m_rows.size());
    std::vector<std::size_t> order(m_rows.size());
    for (std::size_t i = 0; i < m_rows.size(); ++i)
    {
        const RetroGame& game = *m_rows[i];
        order[i] = i;
        SortKey& key = keys[i];
        key.game = &game;
        switch (m_sortColumn)
        {
        case NameColumn:
            key.text = StringUtil::ToLowerUnicode(game.Name());
            break;
        case IncludedColumn:
            key.number = game.IsIncluded() ? 1.0 : 0.0;
            break;
        case RankingColumn:
            key.number = game.OurRanking();
            key.unranked = game.OurRanking() < 0;
            break;
        case RatingColumn:
            key.number = game.Rating();
            break;
        case DumpColumn:
            key.number = static_cast<double>(game.DumpStatus());
            break;
        case RegionColumn:
            key.text = StringUtil::ToLowerUnicode(game.Region());
            break;
        case SourceColumn:
            key.text = StringUtil::ToLowerUnicode(SourceText(game));
            break;
        case RomColumn:
            key.text = StringUtil::ToLowerUnicode(game.RomPath());
            break;
        default:
            break;
        }
    }
    const bool ascending = m_sortAscending;
    struct Less
    {
        const std::vector<SortKey>* keys;
        bool ascending;
        bool operator()(std::size_t a, std::size_t b) const
        {
            const SortKey& x = (*keys)[a];
            const SortKey& y = (*keys)[b];
            // Unranked games are the "largest": last when ascending.
            int result = 0;
            if (x.unranked != y.unranked)
                result = x.unranked ? 1 : -1;
            else if (x.number != y.number)
                result = x.number < y.number ? -1 : 1;
            else if (x.text != y.text)
                result = x.text < y.text ? -1 : 1;
            return ascending ? result < 0 : result > 0;
        }
    };
    std::ranges::stable_sort(order, Less{&keys, ascending});
    std::vector<RetroGame*> sorted;
    sorted.reserve(m_rows.size());
    for (const std::size_t index : order)
        sorted.push_back(m_rows[index]);
    m_rows = std::move(sorted);
}

// Looked up by id: a source that was removed from the project is still alive in the undo stack, and the reference still points to it.
std::string RetroGamesTableModel::SourceText(const RetroGame& game) const
{
    const auto* source = m_document != nullptr ? dynamic_cast<const RetroFilesSource*>(m_document->Find(game.SourceForRomRef().id)) : nullptr;
    return source != nullptr ? source->Name() : std::string();
}

RetroGame* RetroGamesTableModel::GameAt(int row) const
{
    Refresh();
    return row >= 0 && row < static_cast<int>(m_rows.size()) ? m_rows[static_cast<std::size_t>(row)] : nullptr;
}

int RetroGamesTableModel::RowOf(const GDObject* object) const
{
    Refresh();
    const auto found = m_rowOf.find(object);
    return found != m_rowOf.end() ? found->second : -1;
}

std::size_t RetroGamesTableModel::GameCount() const
{
    if (m_system == nullptr)
        return 0;
    std::size_t count = 0;
    for (const auto& child : m_system->Children())
        count += dynamic_cast<const RetroGame*>(child.get()) != nullptr ? 1 : 0;
    return count;
}

int RetroGamesTableModel::RowCount() const
{
    Refresh();
    return static_cast<int>(m_rows.size());
}

GDETableColumn RetroGamesTableModel::Column(int column) const
{
    GDETableColumn info;
    switch (column)
    {
    case NameColumn:
        info.title = "Name";
        info.preferredWidth = 260.0f;
        break;
    case IncludedColumn:
        info.title = "Included";
        info.preferredWidth = 70.0f;
        break;
    case RankingColumn:
        info.title = "Ranking";
        info.preferredWidth = 70.0f;
        info.alignment = GDEAlignment::Right | GDEAlignment::VCenter;
        break;
    case RatingColumn:
        info.title = "Rating";
        info.preferredWidth = 64.0f;
        info.alignment = GDEAlignment::Right | GDEAlignment::VCenter;
        break;
    case DumpColumn:
        info.title = "Dump";
        info.preferredWidth = 90.0f;
        break;
    case RegionColumn:
        info.title = "Region";
        info.preferredWidth = 70.0f;
        break;
    case SourceColumn:
        info.title = "Source";
        info.preferredWidth = 120.0f;
        break;
    case RomColumn:
        info.title = "ROM";
        info.preferredWidth = 260.0f;
        break;
    default:
        break;
    }
    return info;
}

std::string RetroGamesTableModel::CellText(int row, int column) const
{
    const RetroGame* game = GameAt(row);
    if (game == nullptr)
        return {};
    switch (column)
    {
    case NameColumn:
        return game->Name();
    case IncludedColumn:
        return game->IsIncluded() ? "Yes" : "No";
    case RankingColumn:
        return game->OurRanking() < 0 ? std::string() : std::to_string(game->OurRanking());
    case RatingColumn:
        return game->Rating() <= 0.0f ? std::string() : std::format("{:.2f}", game->Rating());
    case DumpColumn:
        return DumpText(game->DumpStatus());
    case RegionColumn:
        return game->Region();
    case SourceColumn:
        return SourceText(*game);
    case RomColumn:
        return game->RomPath();
    default:
        return {};
    }
}

std::string RetroGamesTableModel::CellColorToken(int row, int column) const
{
    const RetroGame* game = GameAt(row);
    if (game == nullptr)
        return {};
    // The rows of games that are not included are muted, as in the project tree.
    if (!game->IsIncluded())
        return "@TextMuted";
    (void)column;
    return {};
}

void RetroGamesTableModel::RequestSort(int column, bool ascending)
{
    if (column < 0 || column >= ColumnTotal)
        return;
    m_sortColumn = column;
    m_sortAscending = ascending;
    Rebuild();
}

void RetroGamesTableModel::OnPropertyChanged(GDObject& object, const DDProperty& property)
{
    if (m_dirty)
        return;
    if (&object == m_system)
    {
        if (property.Name() == "Name")
            LabelChanged.Emit();
        return;
    }
    const auto found = m_rowOf.find(&object);
    if (found == m_rowOf.end())
    {
        if (property.Name() == "Name" && dynamic_cast<const RetroFilesSource*>(&object) != nullptr)
            RepaintRows();
        return;
    }
    if (property.Name() == "Name" && !m_searchLower.empty() && !Passes(*m_rows[static_cast<std::size_t>(found->second)]))
    {
        MarkDirty();
        return;
    }
    if (property.Name() == "ChildOrderVal")
        return; // the place among the siblings: ChildrenReordered says it
    RowsChanged.Emit(found->second, 1);
}

void RetroGamesTableModel::OnObjectAdded(GDObject& object)
{
    if (m_system != nullptr && object.Owner() == m_system)
        MarkDirty();
    else if (dynamic_cast<const RetroFilesSource*>(&object) != nullptr)
        RepaintRows(); // an undone removal: its name shows again
}

void RetroGamesTableModel::OnObjectRemoving(GDObject& object)
{
    if (m_system == nullptr)
        return;
    for (const GDObject* walk = m_system; walk != nullptr; walk = walk->Owner())
    {
        if (walk == &object)
        {
            // The system (or a container above it) goes: nothing to show.
            SetSystem(nullptr);
            return;
        }
    }
    if (dynamic_cast<const RetroFilesSource*>(&object) != nullptr)
    {
        RepaintRows(); // painted after it is gone: the cells are read then
        return;
    }
    // A game goes: its row goes now (the pointer would dangle), the others keep their places and the rest of the rows is not collected again.
    const auto found = m_rowOf.find(&object);
    if (found == m_rowOf.end())
        return;
    const int row = found->second;
    m_rows.erase(m_rows.begin() + row);
    m_rowOf.erase(found);
    for (std::size_t i = static_cast<std::size_t>(row); i < m_rows.size(); ++i)
        m_rowOf[m_rows[i]] = static_cast<int>(i);
    ++m_busy;
    RowsRemoved.Emit(row, 1);
    --m_busy;
    LabelChanged.Emit();
}

void RetroGamesTableModel::RepaintRows()
{
    if (!m_dirty && !m_rows.empty())
        RowsChanged.Emit(0, static_cast<int>(m_rows.size()));
}

void RetroGamesTableModel::OnChildrenReordered(GDItem& parent)
{
    // Unsorted rows are in the order of the children; a sorted view keeps its sort.
    if (&parent == m_system)
        MarkDirty();
}

} // namespace RetroManager
