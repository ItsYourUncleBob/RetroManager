#pragma once

#include <memory>
#include <string>
#include <string_view>

#include "GDItem.h"
#include "GDRegistry.h"
#include "Import/Legacy/LegacyReport.h"

namespace RetroManager
{

// Making and adding new objects while a project is converted. No instances.
class LegacyTree
{
public:
    LegacyTree() = delete;

    // A new object of class T (fresh id, its required components) named `name` (`fallback` when that is empty), added under `parent`. Null, with the
    // reason in the report as a skip of `kind`, when the parent does not accept it.
    template <class T>
    [[nodiscard]] static T* Make(GenericData::GDItem& parent, std::string name, std::string_view fallback, LegacyReport& report, std::string_view kind)
    {
        std::unique_ptr<T> created = GenericData::GDRegistry::Instance().Create<T>(GenericData::CreateMode::New);
        created->SetName(name.empty() ? std::string(fallback) : std::move(name));
        T* raw = created.get();
        const std::expected<GenericData::GDItem*, GenericData::Error> added = parent.AddChild(std::move(created));
        if (!added)
        {
            report.Skipped(kind, std::string("the new project does not accept it here: ") + std::string(added.error().Message()), std::string(parent.Name()));
            return nullptr;
        }
        return raw;
    }

    // The first child of class T, or null.
    template <class T>
    [[nodiscard]] static T* FindChild(GenericData::GDItem& parent)
    {
        for (const auto& child : parent.Children())
        {
            if (T* found = dynamic_cast<T*>(child.get()))
                return found;
        }
        return nullptr;
    }
};

} // namespace RetroManager
