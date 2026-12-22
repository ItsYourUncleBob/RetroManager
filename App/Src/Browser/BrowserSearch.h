#pragma once

#include <cstddef>
#include <string_view>

#include "Browser/BrowserSearchHit.h"
#include "Sources/MemFileTree.h"

namespace RetroManager
{

// Searches the snapshot of a whole image by name: a file or folder matches when its name contains the text, ASCII case ignored.
class BrowserSearch
{
public:
    BrowserSearch() = delete;

    [[nodiscard]] static BrowserSearchResult Find(const MemFileTree& tree, std::string_view text, std::size_t limit = DefaultLimit);

    static constexpr std::size_t DefaultLimit = 2000;
};

} // namespace RetroManager
