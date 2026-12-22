#pragma once

#include <cstddef>
#include <expected>
#include <string>
#include <vector>

#include "Error.h"
#include "Systems/RetroSystemInfo.h"
#include "Systems/RetroSystemTable.h"

namespace GenericData
{
class GDCommandStack;
class GDDocument;
class GDItem;
} // namespace GenericData

namespace RetroManager
{

// The UI-free part of "Add Systems...": which table systems the project does not have yet, and creating a RetroSystem for each
// chosen one as one undo step. No instances.
class RetroSystemAdder
{
public:
    RetroSystemAdder() = delete;

    // The first RetroSystems container of the document, or null (a project always has one, as it is a fixed class).
    static GenericData::GDItem* FindContainer(GenericData::GDDocument& document);

    // The table systems no RetroSystem under `container` stands for (its System property, or its item name when System is empty),
    // sorted by category, then display name.
    static std::vector<const RetroSystemInfo*> MissingSystems(const RetroSystemTable& table, const GenericData::GDItem& container);

    // Creates one RetroSystem per id under `container` (item name = id, System = id, IsIncluded = true) in ONE undo step on `stack`
    // and returns how many were created. An id the project already has is skipped. An Error, with nothing changed, when an id is not
    // in the table or the container does not accept the items.
    static std::expected<std::size_t, GenericData::Error> Add(GenericData::GDCommandStack& stack, GenericData::GDItem& container,
                                                              const RetroSystemTable& table, const std::vector<std::string>& ids);
};

} // namespace RetroManager
