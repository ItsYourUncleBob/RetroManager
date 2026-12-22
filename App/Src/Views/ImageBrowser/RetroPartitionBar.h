#pragma once

#include <string>
#include <vector>

#include "Browser/PartitionSegment.h"
#include "Sources/GptPartition.h"
#include "Widgets/GDEWidget.h"

namespace RetroManager
{

// The partitions of a disk image drawn side by side (from the old DriveBar): each box is as wide as the partition is large, but at least
// a minimum so that a small one stays visible, and shows the partition's name, its type and its size. The partition that holds the
// share (the one the browser shows) is highlighted. Draws only; the table is given with SetPartitions.
class RetroPartitionBar : public GenericData::GDEWidget
{
public:
    static constexpr float MinimumSegmentWidth = 64.0f;
    static constexpr float SegmentGap = 3.0f;

    RetroPartitionBar();

    // `shareSlot` is the slot of the highlighted partition, -1 for none.
    void SetPartitions(std::vector<GptPartition> partitions, int shareSlot);
    void Clear();
    const std::vector<GptPartition>& Partitions() const { return m_partitions; }
    // Where the segments are drawn for the current width (local coordinates), for the paint and the tests.
    std::vector<PartitionSegment> Segments() const;
    // The text of one segment's first line ("SHARE") and second line ("ext4 (share), 7.2 GB").
    std::string NameOf(std::size_t index) const;
    std::string DetailOf(std::size_t index) const;
    bool IsShare(std::size_t index) const;

    GenericData::GDESizeHint SizeHint() const override;
    void OnPaint(GenericData::GDEPaintContext& context) override;
    std::string ToolTipAt(GenericData::GDEPoint local, GenericData::GDERect& region) const override;

private:
    std::vector<GptPartition> m_partitions;
    int m_shareSlot = -1;
};

} // namespace RetroManager
