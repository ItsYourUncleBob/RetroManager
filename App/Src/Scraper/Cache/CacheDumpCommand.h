#pragma once

#include <iosfwd>
#include <span>
#include <string>

#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// CacheDump without its console: prints what is in a scrape cache and checks that it reads and writes back unchanged. It never writes
// into the cache.
//
//   CacheDump <cacheRoot> [summary | media [--system id] [--game text] [--limit n] | screenscraper <system> [--game text] [--limit n] | verify]
//
//   summary (default)  per file: magic, version, size, record counts, counts per platform, media type and source, peeked-only records.
//   media              one line per MediaCache.dat record, tab separated, UTF-8:
//                      system, game, kind (game or system), media type, source, region, width, height, file size, flags (P peeked-only,
//                      F preferred), crc, source URL, storage location.
//   screenscraper <s>  one line per game of ScreenScraperCache/<s>.dat: game, game id, systeme id, last fetched, found, media count.
//   verify             reads every file, writes it again in memory and compares with the bytes on disk: "identical" or the first differing
//                      offset per file.
//   --game text        only records whose game name contains the text (ASCII case ignored); --system id: only that system; --limit n: at
//                      most n lines.
//
// Exit codes: 0 done (verify: every file identical), 1 a file differs or cannot be read, 2 usage. `table` (may be null) names the platform
// integers of the records.
class CacheDumpCommand
{
public:
    CacheDumpCommand() = delete;

    [[nodiscard]] static int Run(std::span<const std::string> arguments, const RetroSystemTable* table, std::ostream& out, std::ostream& err);
};

} // namespace RetroManager
