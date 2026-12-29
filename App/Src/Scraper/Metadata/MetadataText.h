#pragma once

#include <optional>
#include <string>

#include "Scraper/Metadata/MetadataField.h"

namespace RetroManager
{

// The text of one game as one source gives it, in the forms RetroGame holds. A field that is not set is one the source had nothing for
// (never an invented or default value): a source that knows no rating has no `rating`, not 0.
struct MetadataText
{
    std::optional<std::string> name;
    std::optional<std::string> description;
    // 0 to 1.
    std::optional<float> rating;
    // The game list form, yyyyMMddThhmmss.
    std::optional<std::string> releaseDate;
    std::optional<std::string> developer;
    std::optional<std::string> publisher;
    std::optional<std::string> genre;
    std::optional<std::string> players;
    std::optional<std::string> family;

    [[nodiscard]] bool Has(MetadataField field) const;
    // True when no field is set.
    [[nodiscard]] bool IsEmpty() const;
    // Copies one field of `other` into this one.
    void Take(const MetadataText& other, MetadataField field);
    // The field as the text a RetroGame property holds (a rating as the number the property stores is not text: use `rating`); empty when not set.
    [[nodiscard]] const std::optional<std::string>& Text(MetadataField field) const;
};

} // namespace RetroManager
