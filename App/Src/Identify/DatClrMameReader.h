#pragma once

#include <atomic>

#include "Identify/DatCharReader.h"
#include "Identify/DatEntrySink.h"
#include "Identify/DatReadResult.h"

namespace RetroManager
{

// Reads the clrmamepro text form of a DAT file, as the libretro database's .dat files use it:
//
//   clrmamepro ( name "Example System" version 20240101 )
//   game ( name "Example Quest (USA)" description "Example Quest (USA)" region "USA" serial "EX-1"
//          rom ( name "Example Quest (USA).sfc" size 524288 crc 1A2B3C4D md5 .. sha1 .. ) )
//
// Words are bare or "quoted" (with \" and \\ inside), blocks nest in parentheses. Streaming and tolerant: unknown keys and blocks are
// skipped; a game whose block is cut short or has no name is skipped and counted, a stray ')' is counted and ignored. The header block
// is `clrmamepro` (or `header`). Entries are `game`, `machine` and `resource` blocks.
class DatClrMameReader
{
public:
    DatClrMameReader() = delete;

    static void Read(DatCharReader& input, DatEntrySink& sink, DatReadResult& result, const std::atomic<bool>* cancel);
};

} // namespace RetroManager
