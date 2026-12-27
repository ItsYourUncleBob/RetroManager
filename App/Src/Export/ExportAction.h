#pragma once

#include <string_view>

namespace RetroManager
{

// What the plan does with one file.
enum class ExportAction
{
    // Wanted, not at the destination: copy it.
    Add,
    // Wanted, written by an earlier export, and the source changed (or the copy is not there as written): copy over it.
    Replace,
    // Wanted and already there as it should be: nothing to do.
    Keep,
    // Written by an earlier export, no longer wanted, still as written: delete it.
    Remove,
    // The manifest records it and nothing is to be done to the file: it is gone, or it was changed since and is kept. The record is dropped.
    Forget,
    // Wanted, but something that is not ours is in the way (a file not in the manifest, a file changed since, a folder): left alone.
    Conflict,
};

class ExportActions
{
public:
    ExportActions() = delete;
    [[nodiscard]] static std::string_view Name(ExportAction action);
};

} // namespace RetroManager
