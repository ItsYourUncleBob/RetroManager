#pragma once

#include <string>

#include "Identify/DatEntry.h"

namespace RetroManager
{

// Receives what DatFileReader reads, one entry at a time, so that a reader never holds a whole database.
class DatEntrySink
{
public:
    virtual ~DatEntrySink() = default;
    // The name of the DAT (its header), once, before the first entry, when the file has one.
    virtual void OnHeader(const std::string& name) { (void)name; }
    // An entry; the reference is valid for the call only.
    virtual void OnEntry(const DatEntry& entry) = 0;
};

} // namespace RetroManager
