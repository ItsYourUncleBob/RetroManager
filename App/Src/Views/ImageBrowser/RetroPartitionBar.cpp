#include "Views/ImageBrowser/RetroPartitionBar.h"

#include <cfloat>
#include <format>

#include "Browser/BrowserFormat.h"
#include "Browser/PartitionBarLayout.h"
#include "Rendering/GDEPaintContext.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{
constexpr float BarHeight = 46.0f;
constexpr float TextPadding = 6.0f;
constexpr float LineHeight = 18.0f;
} // namespace

RetroPartitionBar::RetroPartitionBar() : GDEWidget("partitionBar") {}

void RetroPartitionBar::SetPartitions(std::vector<GptPartition> partitions, int shareSlot)
{
    m_partitions = std::move(partitions);
    m_shareSlot = shareSlot;
    Update();
}

void RetroPartitionBar::Clear()
{
    m_partitions.clear();
    m_shareSlot = -1;
    Update();
}

std::vector<PartitionSegment> RetroPartitionBar::Segments() const
{
    return PartitionBarLayout::Compute(m_partitions, LocalRect().width, MinimumSegmentWidth, SegmentGap);
}

std::string RetroPartitionBar::NameOf(std::size_t index) const
{
    if (index >= m_partitions.size())
        return {};
    const GptPartition& partition = m_partitions[index];
    return partition.name.empty() ? std::format("Partition {}", partition.slot + 1) : partition.name;
}

std::string RetroPartitionBar::DetailOf(std::size_t index) const
{
    if (index >= m_partitions.size())
        return {};
    const GptPartition& partition = m_partitions[index];
    return std::format("{}, {}", BrowserFormat::PartitionType(partition), BrowserFormat::Size(partition.ByteLength()));
}

bool RetroPartitionBar::IsShare(std::size_t index) const
{
    return index < m_partitions.size() && static_cast<int>(m_partitions[index].slot) == m_shareSlot;
}

GDESizeHint RetroPartitionBar::SizeHint() const
{
    GDESizeHint hint;
    hint.minimum = {MinimumSegmentWidth, BarHeight};
    hint.preferred = {400.0f, BarHeight};
    hint.maximum = {FLT_MAX, BarHeight};
    return hint;
}

void RetroPartitionBar::OnPaint(GDEPaintContext& context)
{
    const Color muted = context.ResolveColor("@TextMuted");
    const Color text = context.ResolveColor("@Text");
    if (m_partitions.empty())
    {
        context.DrawText("No partition table", LocalRect(), "ui", muted, GDEAlignment::LeftVCenter);
        return;
    }
    const float radius = context.Metric("radius");
    for (const PartitionSegment& segment : Segments())
    {
        const bool share = IsShare(segment.index);
        GDEBoxStyle style;
        style.fill = context.ResolveColor(share ? "@AccentFaint" : "@Surface2");
        style.border = context.ResolveColor(share ? "@Accent" : "@Outline");
        style.borderWidth = share ? 2.0f : 1.0f;
        style.radii = GDECornerRadii::Uniform(radius);
        const GDERect box{segment.x, 0.0f, segment.width, BarHeight};
        context.DrawBox(box, style);
        const float inner = segment.width - TextPadding * 2.0f;
        if (inner <= 4.0f)
            continue;
        context.DrawText(NameOf(segment.index), GDERect{box.x + TextPadding, 4.0f, inner, LineHeight}, "ui", text, GDEAlignment::LeftVCenter);
        context.DrawText(DetailOf(segment.index), GDERect{box.x + TextPadding, 4.0f + LineHeight, inner, LineHeight}, "ui", muted, GDEAlignment::LeftVCenter);
    }
}

std::string RetroPartitionBar::ToolTipAt(GDEPoint local, GDERect& region) const
{
    for (const PartitionSegment& segment : Segments())
    {
        const GDERect box{segment.x, 0.0f, segment.width, BarHeight};
        if (!box.Contains(local))
            continue;
        region = box;
        const GptPartition& partition = m_partitions[segment.index];
        return std::format("{}\n{}\nStart sector {}, end sector {}\nType GUID {}\nPartition GUID {}{}", NameOf(segment.index), DetailOf(segment.index), partition.startLba,
                           partition.endLba, partition.typeGuid.ToString(), partition.partitionGuid.ToString(), IsShare(segment.index) ? "\nShown in the browser" : "");
    }
    return {};
}

} // namespace RetroManager
