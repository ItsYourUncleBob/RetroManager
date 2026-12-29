#pragma once

#include <memory>
#include <string_view>
#include <vector>

#include "GDEditCompanions.h"

namespace RetroManager
{

// The editor's hook for the edits a user makes in the property panel and the cells of a table: when the edited object is a RetroGame and the property one of the
// text fields a scrape can fill, the origin of that field becomes User in the same undo step (MetadataUserOrigins), so that Scrape Metadata never replaces the
// value. Does nothing when the origin is User already (so a slider drag stays one undo step), and for every other object and property. Registered on the
// editor's command stack by RetroEditorExtensions.
class RetroUserEditCompanions : public GenericData::GDEditCompanions
{
public:
    void Companions(GenericData::GDObject& object, std::string_view propertyName, const GenericData::Value& newValue,
                    std::vector<std::unique_ptr<GenericData::GDCommand>>& companions) override;
};

} // namespace RetroManager
