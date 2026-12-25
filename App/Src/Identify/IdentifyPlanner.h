#pragma once

#include <atomic>
#include <string>

#include "Identify/IdentifyGameKeys.h"
#include "Identify/IdentifyHit.h"
#include "Identify/IdentifyHits.h"
#include "Identify/IdentifyPlan.h"
#include "Identify/IdentifySnapshot.h"

namespace RetroManager
{

// Works out, from the games and the hits of the DAT files, what each game becomes. Pure (no model access, no I/O): it runs on a worker.
//
// Matching. A game of an arcade system is looked up by the base name of its ROM file against the set names of the DAT files; the
// identified name is the entry's description. Any other game is looked up by its hashes: SHA-1, then MD5, then CRC-32. Among several
// matches the best wins: the user's DAT files before the libretro database, then the stronger hash, then the file that sorts first. A
// CRC-32 match is accepted only when the name agrees too (the game's name or its ROM file's name equals the DAT entry's name or the
// name of its ROM, compared as the importer compares names), because the size of the hashed content is not stored with the game and
// 32 bits alone are too few for a database of a million entries. The identified name is the entry's name.
//
// A game with hashes (or an arcade game with a ROM file) that nothing matches is Unknown; a game without hashes stays as it is.
//
// The name. The item name is replaced by the identified name only when it is still the default name of the ROM file (what the scanner
// gives a ROM it knows nothing about), or it is the name an earlier identification set; and never when its origin is User or Scraped.
class IdentifyPlanner
{
public:
    IdentifyPlanner() = delete;

    [[nodiscard]] static IdentifyPlan Plan(const IdentifySnapshot& snapshot, const IdentifyHits& hits, const std::atomic<bool>* cancel = nullptr);

    // The identified name of a hit (an arcade set's description, else the entry's name).
    [[nodiscard]] static std::string NameOf(const IdentifyHit& hit);
    // True when the game's name or ROM file name agrees with the name of the hit's entry or of its ROM.
    [[nodiscard]] static bool NamesAgree(const IdentifyGameInfo& game, const IdentifyGameKeys& keys, const IdentifyHit& hit);
    // True when the hit `a` wins over `b`.
    [[nodiscard]] static bool Beats(const IdentifyHit& a, const IdentifyHit& b);
};

} // namespace RetroManager
