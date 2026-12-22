#pragma once

#include <expected>
#include <memory>

#include "Browser/BrowserTaskState.h"
#include "Error.h"
#include "GDWorkerTask.h"
#include "Sources/FileSource.h"
#include "Sources/MemFileTree.h"

namespace RetroManager
{

// Reads every folder of a source into a MemFileTree on a worker (the whole image has to be walked before a search can look at all names).
class BrowserIndexTask : public GenericData::GDWorkerTask
{
public:
    BrowserIndexTask(std::shared_ptr<const FileSource> source, std::shared_ptr<BrowserTaskState> state);

    void Run() override;

    // After delivery: the snapshot, or why it could not be built (also when it was cancelled).
    std::expected<std::shared_ptr<const MemFileTree>, GenericData::Error>& Result() { return m_result; }

private:
    std::shared_ptr<const FileSource> m_source;
    std::shared_ptr<BrowserTaskState> m_state;
    std::expected<std::shared_ptr<const MemFileTree>, GenericData::Error> m_result = std::unexpected(GenericData::Error("not built"));
};

} // namespace RetroManager
