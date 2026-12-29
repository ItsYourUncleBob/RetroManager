#include "Views/RetroAlternativesModel.h"

#include <format>

#include "Application/GDEThumbnailCache.h"
#include "Rendering/GDEImageLoader.h"
#include "Scraper/Media/MediaTypeNames.h"
#include "Views/RetroMediaCellPainter.h"
#include "Views/RetroMediaFileLook.h"

namespace RetroManager
{

using namespace GenericData;

RetroAlternativesModel::RetroAlternativesModel(GDEThumbnailCache& thumbnails) : m_thumbnails(thumbnails)
{
    m_thumbnails.Changed.Connect(this, &RetroAlternativesModel::OnThumbnailChanged);
}

RetroAlternativesModel::~RetroAlternativesModel() = default;

void RetroAlternativesModel::SetEntries(std::vector<AlternativeEntry> entries)
{
    m_entries = std::move(entries);
    Reset.Emit();
}

bool RetroAlternativesModel::Append(AlternativeEntry entry)
{
    for (const AlternativeEntry& known : m_entries)
        if (AlternativesCollector::SamePicture(known.record, entry.record))
            return false;
    m_entries.push_back(std::move(entry));
    Reset.Emit();
    return true;
}

const AlternativeEntry* RetroAlternativesModel::EntryAt(int item) const
{
    return item >= 0 && item < ItemCount() ? &m_entries[static_cast<std::size_t>(item)] : nullptr;
}

int RetroAlternativesModel::CurrentItem() const
{
    for (std::size_t i = 0; i < m_entries.size(); ++i)
        if (m_entries[i].isCurrent)
            return static_cast<int>(i);
    return -1;
}

void RetroAlternativesModel::SetCellWidth(int width)
{
    m_cellWidth = width;
    Reset.Emit();
}

RetroMediaCellLook RetroAlternativesModel::Look(int item) const
{
    RetroMediaCellLook look;
    const AlternativeEntry* entry = EntryAt(item);
    if (entry == nullptr)
        return look;
    const MediaRecord& record = entry->record;
    look.file = entry->file.generic_string();
    const MediaKind kind = record.isSystemMedia ? MediaKind::Picture : MediaKinds::Of(record.MediaType());
    if (kind != MediaKind::Picture)
        RetroMediaFileLook::Apply(look, kind, entry->file);
    look.line1 = MediaTypeNames::SourceAndRegion(record.Source(), record.region.text);
    if (m_showType)
        look.line2 = record.isSystemMedia ? MediaTypeNames::Display(record.SystemMediaType()) : MediaTypeNames::Display(record.MediaType());
    if (kind != MediaKind::Picture)
        look.line3 = RetroMediaFileLook::Detail(entry->file);
    else if (record.imageWidth > 0 && record.imageHeight > 0)
        look.line3 = std::format("{} x {}", record.imageWidth, record.imageHeight);
    else
    {
        const GDESize size = GDEImageLoader::NaturalSize(entry->file);
        if (size.width > 0.0f && size.height > 0.0f)
            look.line3 = std::format("{} x {}", static_cast<int>(size.width), static_cast<int>(size.height));
    }
    look.current = entry->isCurrent;
    look.preferred = entry->isPreferred;
    return look;
}

std::string RetroAlternativesModel::ItemText(int item) const
{
    const AlternativeEntry* entry = EntryAt(item);
    return entry != nullptr ? entry->label : std::string();
}

GDESize RetroAlternativesModel::CellSize() const
{
    return RetroMediaCellPainter::CellSize(static_cast<float>(m_cellWidth));
}

void RetroAlternativesModel::PaintItem(GDEPaintContext& context, int item, const GDERect& rect, GDEWidgetState state) const
{
    RetroMediaCellPainter::Paint(context, rect, state, m_thumbnails, Look(item));
}

void RetroAlternativesModel::OnThumbnailChanged(const std::string& key)
{
    (void)key;
    if (!m_entries.empty())
        ItemsChanged.Emit(0, ItemCount());
}

} // namespace RetroManager
