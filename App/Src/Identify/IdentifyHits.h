#pragma once

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Identify/IdentifyHit.h"
#include "Identify/IdentifyStringHash.h"

namespace RetroManager
{

// The hits of all the DAT files, merged: per hash or set name the one that wins (the user's files before the libretro database, then
// the file that sorts first), and for CRC-32 all of them (a CRC-32 is accepted only with a matching name, so the entry matters).
// Main thread, or one worker that owns it.
class IdentifyHits
{
public:
    // Adds a hit; the order of adding does not matter.
    void Add(IdentifyHit hit);

    [[nodiscard]] const IdentifyHit* Sha1(std::string_view key) const { return Find(m_sha1, key); }
    [[nodiscard]] const IdentifyHit* Md5(std::string_view key) const { return Find(m_md5, key); }
    [[nodiscard]] const IdentifyHit* SetName(std::string_view key) const { return Find(m_sets, key); }
    // Every hit with this CRC-32, in no particular order; null when there is none.
    [[nodiscard]] const std::vector<IdentifyHit>* Crc32(std::string_view key) const;

    [[nodiscard]] std::size_t Count() const;

private:
    using Single = std::unordered_map<std::string, IdentifyHit, IdentifyStringHash, std::equal_to<>>;
    static const IdentifyHit* Find(const Single& map, std::string_view key);
    static void Put(Single& map, IdentifyHit hit);

    Single m_sha1;
    Single m_md5;
    Single m_sets;
    std::unordered_map<std::string, std::vector<IdentifyHit>, IdentifyStringHash, std::equal_to<>> m_crc;
};

} // namespace RetroManager
