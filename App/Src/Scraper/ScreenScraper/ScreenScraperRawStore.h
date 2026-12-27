#pragma once

#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#include "Error.h"

namespace RetroManager
{

// Keeps each jeuInfos.php answer as a file, ScreenScraperCache/Raw/<system>/<gameId>.json under the scrape cache root, so that text
// metadata, videos and manuals can be read later without asking again. The old tool's cache ignores this folder.
//
// An answer is scrubbed before it is stored (Scrub): the file never holds a credential, the account's name or its limits. No instances.
class ScreenScraperRawStore
{
public:
    ScreenScraperRawStore() = delete;

    // <cacheRoot>/ScreenScraperCache/Raw/<systemId>/<gameId>.json. The ids may hold only letters, digits, '_' and '-' (an Error otherwise,
    // so an id can never name a place outside the folder).
    [[nodiscard]] static std::expected<std::filesystem::path, GenericData::Error> Path(const std::filesystem::path& cacheRoot,
                                                                                         std::string_view systemId, std::string_view gameId);

    // Scrubs the answer and writes it (atomically, creating the folders). An answer that is not JSON is an Error and nothing is written.
    [[nodiscard]] static std::expected<void, GenericData::Error> Save(const std::filesystem::path& cacheRoot, std::string_view systemId,
                                                                       std::string_view gameId, std::string_view jsonBody);

    // The stored text, or no value when there is no file.
    [[nodiscard]] static std::expected<std::optional<std::string>, GenericData::Error> Load(const std::filesystem::path& cacheRoot,
                                                                                             std::string_view systemId, std::string_view gameId);

    // The answer as compact JSON without anything that identifies the account or carries a credential. The whole document is walked:
    // - every object member named ssuser, serveurs or header (at any depth) is dropped: they describe the account, its limits, the
    //   servers, and the request that was made, whose URL holds the credentials;
    // - in every other string, key included, the parameters devid, devpassword, ssid and sspassword are removed (ScreenScraperUrl::Redacted).
    // So a field nobody expected cannot leak a credential. Scrubbing a scrubbed text changes nothing. An Error when the text is not JSON.
    [[nodiscard]] static std::expected<std::string, GenericData::Error> Scrub(std::string_view jsonBody);
};

} // namespace RetroManager
