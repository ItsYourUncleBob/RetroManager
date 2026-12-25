#pragma once

#include <atomic>

#include "Identify/DatCharReader.h"
#include "Identify/DatEntrySink.h"
#include "Identify/DatReadResult.h"

namespace RetroManager
{

// Reads the Logiqx XML form of a DAT file (No-Intro, Redump, MAME and FBNeo style): <datafile><header><name>..</name></header> and then
// <game name=".."> or <machine name=".."> with a <description> and one or more <rom name size crc md5 sha1>. Streaming: a small scanner
// over the bytes, never a document in memory (a MAME DAT is 250 MB; Docs/Design/Identification.md has the measurement that made this
// necessary). It reads what XML a DAT uses (comments, CDATA, a DOCTYPE with an internal subset, the five entities and numeric
// references) and is tolerant: an entry without a name is skipped and counted, a tag that is cut short ends the reading with a counted
// problem and the entries read so far are kept. A root element that is not a DAT's (a gamelist.xml) is not read: the form stays Unknown.
class DatXmlReader
{
public:
    DatXmlReader() = delete;

    static void Read(DatCharReader& input, DatEntrySink& sink, DatReadResult& result, const std::atomic<bool>* cancel);
};

} // namespace RetroManager
