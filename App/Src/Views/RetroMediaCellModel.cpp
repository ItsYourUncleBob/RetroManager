#include "Views/RetroMediaCellModel.h"

#include <format>

#include "Application/GDEThumbnailCache.h"
#include "Data/Games/RetroGame.h"
#include "Rendering/GDEImageLoader.h"
#include "Scraper/Media/MediaCellBuilder.h"
#include "Views/RetroMediaCellPainter.h"
#include "Views/RetroMediaFileLook.h"
#include "Views/RetroMixThumbnailLoader.h"

namespace RetroManager
{

using namespace GenericData;

RetroMediaCellModel::RetroMediaCellModel(GDEThumbnailCache& thumbnails, MediaAvailability& availability)
    : m_thumbnails(thumbnails), m_availability(availability)
{
    m_thumbnails.Changed.Connect(this, &RetroMediaCellModel::OnThumbnailChanged);
}

RetroMediaCellModel::~RetroMediaCellModel() = default;

void RetroMediaCellModel::Take(ResolvedSlots resolved, std::vector<MixCell> mixCells)
{
    m_resolved = std::move(resolved);
    m_cells = MediaCellBuilder::Build(m_resolved);
    m_mixCells = std::move(mixCells);
    m_mixLoaders.clear();
    for (std::size_t i = 0; i < m_mixCells.size(); ++i)
    {
        const MixCell& mix = m_mixCells[i];
        MediaCell cell;
        cell.kind = MediaCell::Kind::Mix;
        cell.index = i;
        cell.slotId = mix.configId;
        cell.nodeId = mix.configId;
        cell.label = mix.Label();
        cell.sourceText = mix.StateLine();
        cell.resolved = mix.HasPicture();
        cell.isMix = true;
        cell.toolTip = mix.ToolTip();
        m_cells.push_back(std::move(cell));
        // The picture is composed from the plan on a worker; nothing is read from a file.
        m_mixLoaders.push_back(mix.HasPicture() ? std::make_shared<RetroMixThumbnailLoader>(mix.plan) : nullptr);
    }
    m_alternatives.assign(m_cells.size(), -1);
    m_sizes.assign(m_cells.size(), std::string());
    m_sizeKnown.assign(m_cells.size(), false);
    m_asked = 0;
    Reset.Emit();
}

void RetroMediaCellModel::SetGame(const RetroGame& game, ResolvedSlots resolved, std::vector<MixCell> mixCells)
{
    m_game = &game;
    Take(std::move(resolved), std::move(mixCells));
}

void RetroMediaCellModel::SetSystem(ResolvedSlots resolved)
{
    m_game = nullptr;
    Take(std::move(resolved), {});
}

void RetroMediaCellModel::Clear()
{
    m_game = nullptr;
    Take({}, {});
}

const MediaCell* RetroMediaCellModel::CellAt(int item) const
{
    return item >= 0 && item < ItemCount() ? &m_cells[static_cast<std::size_t>(item)] : nullptr;
}

const ResolvedSlot* RetroMediaCellModel::SlotOf(const MediaCell& cell) const
{
    const bool slot = cell.kind == MediaCell::Kind::GameSlot || cell.kind == MediaCell::Kind::SystemSlot;
    return slot && cell.index < m_resolved.slots.size() ? &m_resolved.slots[cell.index] : nullptr;
}

const ResolvedOrphan* RetroMediaCellModel::OrphanOf(const MediaCell& cell) const
{
    return cell.kind == MediaCell::Kind::Orphan && cell.index < m_resolved.orphans.size() ? &m_resolved.orphans[cell.index] : nullptr;
}

const MixCell* RetroMediaCellModel::MixOf(const MediaCell& cell) const
{
    return cell.kind == MediaCell::Kind::Mix && cell.index < m_mixCells.size() ? &m_mixCells[cell.index] : nullptr;
}

int RetroMediaCellModel::ItemOfSlot(const UniqueId& slotId) const
{
    if (slotId.IsNull())
        return -1;
    for (std::size_t i = 0; i < m_cells.size(); ++i)
        if (m_cells[i].kind != MediaCell::Kind::Orphan && m_cells[i].slotId == slotId)
            return static_cast<int>(i);
    return -1;
}

int RetroMediaCellModel::ItemOfNode(const UniqueId& nodeId) const
{
    if (nodeId.IsNull())
        return -1;
    for (std::size_t i = 0; i < m_cells.size(); ++i)
        if (m_cells[i].nodeId == nodeId)
            return static_cast<int>(i);
    return -1;
}

void RetroMediaCellModel::SetCellWidth(int width)
{
    if (width == m_cellWidth)
        return;
    m_cellWidth = width;
    Reset.Emit();
}

std::string RetroMediaCellModel::SizeText(int item) const
{
    const MediaCell* cell = CellAt(item);
    if (cell == nullptr || cell->file.empty() || cell->kind == MediaCell::Kind::Mix)
        return {};
    const std::size_t index = static_cast<std::size_t>(item);
    if (!m_sizeKnown[index])
    {
        m_sizeKnown[index] = true;
        if (cell->fileKind != MediaKind::Picture)
            m_sizes[index] = RetroMediaFileLook::Detail(cell->file); // "MP4, 12.3 MB": a video or manual is never decoded
        else
        {
            const GDESize size = GDEImageLoader::NaturalSize(cell->file);
            if (size.width > 0.0f && size.height > 0.0f)
                m_sizes[index] = std::format("{} x {}", static_cast<int>(size.width), static_cast<int>(size.height));
        }
    }
    return m_sizes[index];
}

bool RetroMediaCellModel::HasAlternatives(int item) const
{
    const MediaCell* cell = CellAt(item);
    if (cell == nullptr || cell->kind == MediaCell::Kind::Orphan || cell->kind == MediaCell::Kind::Mix)
        return false;
    const std::size_t index = static_cast<std::size_t>(item);
    if (m_alternatives[index] < 0)
    {
        ++m_asked;
        const ResolvedSlot* slot = SlotOf(*cell);
        bool any = false;
        if (slot != nullptr)
            any = cell->kind == MediaCell::Kind::SystemSlot ? m_availability.ForSystemSlot(m_resolved, *slot).any
                  : m_game != nullptr                       ? m_availability.ForGameSlot(*m_game, m_resolved, *slot).any
                                                            : false;
        m_alternatives[index] = any ? 1 : 0;
    }
    return m_alternatives[index] == 1;
}

RetroMediaCellLook RetroMediaCellModel::Look(int item) const
{
    RetroMediaCellLook look;
    const MediaCell* cell = CellAt(item);
    if (cell == nullptr)
        return look;
    if (const MixCell* mix = MixOf(*cell))
    {
        // The picture is asked for by its tag: the loader composes it on a worker.
        if (mix->HasPicture())
        {
            look.file = RetroMixThumbnailLoader::KeyOf(mix->tag);
            look.loader = m_mixLoaders[cell->index];
        }
        else
            look.placeholder = "Cannot be built";
        look.line1 = cell->label;
        look.line2 = cell->sourceText;
        look.line2Warning = mix->state == MixCellState::CannotBuild;
        look.line3 = mix->outputTag.empty() ? std::string() : "Output: " + mix->outputTag;
        return look;
    }
    look.file = cell->file.empty() ? std::string() : cell->file.generic_string();
    if (cell->fileKind != MediaKind::Picture)
        RetroMediaFileLook::Apply(look, cell->fileKind, cell->file);
    look.line1 = cell->label;
    look.line2 = cell->sourceText;
    look.line2Warning = cell->IsMissing();
    look.line3 = cell->IsMissing() ? cell->priorityText : SizeText(item);
    look.locked = cell->locked;
    look.configMismatch = !cell->fitsConfig;
    look.alternatives = HasAlternatives(item);
    return look;
}

std::string RetroMediaCellModel::ToolTipOfItem(int item) const
{
    const MediaCell* cell = CellAt(item);
    return cell != nullptr ? cell->toolTip : std::string();
}

std::string RetroMediaCellModel::ItemText(int item) const
{
    const MediaCell* cell = CellAt(item);
    return cell != nullptr ? cell->label : std::string();
}

GDESize RetroMediaCellModel::CellSize() const
{
    return RetroMediaCellPainter::CellSize(static_cast<float>(m_cellWidth));
}

void RetroMediaCellModel::PaintItem(GDEPaintContext& context, int item, const GDERect& rect, GDEWidgetState state) const
{
    RetroMediaCellPainter::Paint(context, rect, state, m_thumbnails, Look(item));
}

void RetroMediaCellModel::OnThumbnailChanged(const std::string& key)
{
    (void)key;
    if (!m_cells.empty())
        ItemsChanged.Emit(0, ItemCount());
}

} // namespace RetroManager
