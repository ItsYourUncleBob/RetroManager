#pragma once

namespace RetroManager
{

// Asked by long reads (streaming a file, scanning a folder tree) between blocks and entries. A worker implements it over its job's
// cancel flag. IsCancelled may be called from the thread that reads, so it must be cheap and thread-safe.
class CancelCheck
{
public:
    virtual ~CancelCheck() = default;
    virtual bool IsCancelled() const = 0;
};

} // namespace RetroManager
