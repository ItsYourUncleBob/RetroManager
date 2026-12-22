#pragma once

#include "Data/RetroDataBase.h"

namespace RetroManager
{

// One entry in a source's metadata map. The owning source's MetaDataMode decides whether the entries are an include filter
// (only the listed kinds) or an exclude filter (everything except the listed kinds). An empty list always means all kinds.
class MetaDataMapEntry : public GDItem
{
    GD_CLASS(MetaDataMapEntry, GDItem)
    GD_CLASS_DISPLAY_NAME("Metadata Map Entry")
    GD_CLASS_ICON("swap_vert")
    GD_IS_LEAF

    GD_PROPERTY(std::string, SrcTag, "")
    GD_ATTR_GROUP(SrcTag, "Mapping")
    GD_ATTR_TOOLTIP(SrcTag, "Gamelist tag to read from the source (for example fanart or controlpanel). Pick a standard tag or type a custom one.")
    GD_PROPERTY(std::string, DstTag, "")
    GD_ATTR_GROUP(DstTag, "Mapping")
    GD_ATTR_TOOLTIP(DstTag, "Output tag / media folder to publish this media as. Leave empty to reuse SrcTag. Used in Include mode only.")

public:
    MetaDataMapEntry();
    ~MetaDataMapEntry() override;
};

} // namespace RetroManager
