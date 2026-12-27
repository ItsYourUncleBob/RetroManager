#include "Bios/BiosList.h"

#include "Systems/BiosHeadingMatch.h"

namespace RetroManager
{

const BiosListSystem* BiosList::Find(std::string_view heading) const
{
    const std::string key = BiosHeadingMatch::Key(heading);
    for (const BiosListSystem& system : systems)
    {
        if (BiosHeadingMatch::Key(system.heading) == key)
            return &system;
    }
    return nullptr;
}

void BiosList::MergeFrom(const BiosList& other)
{
    for (const BiosListSystem& system : other.systems)
    {
        if (Find(system.heading) == nullptr)
            systems.push_back(system);
    }
    for (const std::string& note : other.notes)
        notes.push_back(note);
}

std::size_t BiosList::FilesWithHashes() const
{
    std::size_t count = 0;
    for (const BiosListSystem& system : systems)
    {
        for (const BiosListFile& file : system.files)
        {
            if (!file.md5.empty())
                ++count;
        }
    }
    return count;
}

} // namespace RetroManager
