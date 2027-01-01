#pragma once

#include <expected>
#include <filesystem>
#include <string>
#include <vector>

#include "Error.h"
#include "GDWorkerTask.h"
#include "GameLists/GameListHashFill.h"

namespace RetroManager
{

// ChecksumListWriter on a worker. It owns its inputs.
class ChecksumWriteTask : public GenericData::GDWorkerTask
{
public:
    ChecksumWriteTask(std::filesystem::path list, std::string expected, std::vector<GameListHashFill> fills);
    void Run() override;

    // The name of the backup, or why the list was not written. Read on the main thread after delivery.
    const std::expected<std::string, GenericData::Error>& Outcome() const { return m_outcome; }

private:
    std::filesystem::path m_list;
    std::string m_expected;
    std::vector<GameListHashFill> m_fills;
    std::expected<std::string, GenericData::Error> m_outcome;
};

} // namespace RetroManager
