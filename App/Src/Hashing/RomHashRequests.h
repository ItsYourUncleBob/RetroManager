#pragma once

#include <string_view>
#include <vector>

#include "Hashing/RomHashRequest.h"
#include "Import/RomScanResult.h"
#include "Systems/RetroSystemInfo.h"

namespace RetroManager
{

// Makes the requests for a batch from a folder scan.
class RomHashRequests
{
public:
    RomHashRequests() = delete;

    // One request per ROM of the scan, with the key "<system id>/<relative path>". Empty for an arcade system (not hashed).
    [[nodiscard]] static std::vector<RomHashRequest> FromScan(const RomScanResult& scan, const RetroSystemInfo& system);
};

} // namespace RetroManager
