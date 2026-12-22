#include "Hashing/RomHashRequests.h"

#include "Hashing/RomHasher.h"

namespace RetroManager
{

std::vector<RomHashRequest> RomHashRequests::FromScan(const RomScanResult& scan, const RetroSystemInfo& system)
{
    std::vector<RomHashRequest> requests;
    if (!RomHasher::ShouldHash(system))
        return requests;
    requests.reserve(scan.roms.size());
    for (const RomCandidate& rom : scan.roms)
    {
        RomHashRequest request;
        request.key = system.id + "/" + rom.relativePath;
        request.sharePath = rom.sharePath;
        request.size = rom.size;
        request.modifiedTime = rom.modifiedTime;
        requests.push_back(std::move(request));
    }
    return requests;
}

} // namespace RetroManager
