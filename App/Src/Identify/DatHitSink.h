#pragma once

#include <string>
#include <unordered_set>
#include <vector>

#include "Identify/DatEntrySink.h"
#include "Identify/IdentifyHit.h"
#include "Identify/IdentifyWanted.h"

namespace RetroManager
{

// Keeps the entries of one DAT file that match what the games in scope can be found by, and drops all the others at once (so that a
// whole database is never in memory). Per file, one hit per key (for a CRC-32: per key and entry name).
class DatHitSink : public DatEntrySink
{
public:
    // `wanted` must outlive the sink. `group` and `fileIndex` go into every hit.
    DatHitSink(const IdentifyWanted& wanted, int group, std::size_t fileIndex) : m_wanted(wanted), m_group(group), m_fileIndex(fileIndex) {}

    void OnHeader(const std::string& name) override { m_datName = name; }
    void OnEntry(const DatEntry& entry) override;

    // The hits; datName is filled in with `fallbackName` where the file had no header name.
    [[nodiscard]] std::vector<IdentifyHit> TakeHits(const std::string& fallbackName);

private:
    void Add(IdentifyHit::Kind kind, const std::string& key, const DatEntry& entry, const DatRom* rom);

    const IdentifyWanted& m_wanted;
    int m_group;
    std::size_t m_fileIndex;
    std::string m_datName;
    std::vector<IdentifyHit> m_hits;
    std::unordered_set<std::string> m_seen;
};

} // namespace RetroManager
