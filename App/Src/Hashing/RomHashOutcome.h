#pragma once

#include <string>

#include "Hashing/RomHashRequest.h"
#include "Hashing/RomHashResult.h"

namespace RetroManager
{

// What became of one request.
struct RomHashOutcome
{
    enum class Status
    {
        // Not delivered yet.
        Pending,
        // Hashed now.
        Hashed,
        // Found in the ROM index with the same size and time; nothing was read.
        FromIndex,
        // The file could not be opened or read; see `error`.
        Failed,
        // The batch was cancelled before or while this file was hashed.
        Cancelled,
    };

    RomHashRequest request;
    Status status = Status::Pending;
    // The hashes, for Hashed and FromIndex.
    RomHashResult result;
    // For Failed.
    std::string error;
};

} // namespace RetroManager
