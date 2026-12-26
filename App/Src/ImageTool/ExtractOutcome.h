#pragma once

#include <cstdint>
#include <string>

#include "BlockHasher.h"

namespace RetroManager
{

enum class ExtractStatus
{
    // Written, verified and renamed into place.
    Copied,
    // The target exists with the same size and the same hashes: nothing was written.
    Present,
    // The target exists with other content (or is not a file): it was not touched.
    Conflict,
    // Could not be done; see `error`.
    Error,
    // Ctrl+C: no partial file is left.
    Cancelled,
};

// What extracting one file did.
struct ExtractOutcome
{
    ExtractStatus status = ExtractStatus::Error;
    // Size and hashes of the file as read from the image; empty when it could not be read.
    GenericData::HashResult hashes;
    std::string error;
    double seconds = 0.0;
};

} // namespace RetroManager
