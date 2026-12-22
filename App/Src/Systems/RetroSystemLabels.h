#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "Systems/RetroSystemInfo.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// How system-table entries are shown to the user. UI-free so that the rules are tested without a window. No instances.
class RetroSystemLabels
{
public:
    RetroSystemLabels() = delete;

    // The marker added to an id the table does not know.
    static constexpr std::string_view UnknownMarker = "(unknown system)";
    // What an empty id shows.
    static constexpr std::string_view NoneLabel = "(none)";

    // "Display Name (id)" for a system of the table, "<id> (unknown system)" for any other non-empty id, "(none)" for an empty one.
    static std::string Label(const RetroSystemTable& table, std::string_view id);
    // "Display Name (id)" of an entry.
    static std::string Label(const RetroSystemInfo& info);

    // Every system of the table sorted by display name (then id), compared without regard to case.
    static std::vector<const RetroSystemInfo*> SortedByName(const RetroSystemTable& table);
    // Every system of the table sorted by category (the order of RetroSystemCategory), then display name, then id.
    static std::vector<const RetroSystemInfo*> SortedByCategory(const RetroSystemTable& table);

    // The heading of a category in lists ("Consoles", "Handhelds", "Computers", "Arcade", "Engines").
    static std::string_view CategoryTitle(RetroSystemCategory category);

    // True when `info` matches the search text: every space-separated word is found (ignoring case) in the display name, the id or
    // the manufacturer. An empty text matches everything.
    static bool Matches(const RetroSystemInfo& info, std::string_view searchText);
};

} // namespace RetroManager
