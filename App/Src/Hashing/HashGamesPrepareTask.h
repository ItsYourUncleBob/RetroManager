#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "GDWorkerTask.h"
#include "Hashing/RomHashRequest.h"
#include "Import/ImportProblem.h"
#include "Sources/FileSource.h"
#include "UniqueId.h"

namespace RetroManager
{

// A game whose ROM is to be hashed.
struct HashGameItem
{
    GenericData::UniqueId gameId;
    std::size_t sourceIndex = 0;
    std::string folderName;
    std::string romPath;
    bool isArcade = false;
};

// Asks a source about the ROM files of some games (a Stat each) and makes the hash requests, on a worker. One request per file, however many
// games name it.
class HashGamesPrepareTask : public GenericData::GDWorkerTask
{
public:
    HashGamesPrepareTask(std::size_t sourceIndex, std::string sourceName, std::shared_ptr<const FileSource> source, std::vector<HashGameItem> items);
    void Run() override;

    std::size_t SourceIndex() const { return m_sourceIndex; }
    // Read on the main thread after delivery.
    std::vector<RomHashRequest>& Requests() { return m_requests; }
    // The positions (in the items given) of the games of each request key.
    std::unordered_map<std::string, std::vector<GenericData::UniqueId>>& GamesByKey() { return m_gamesByKey; }
    std::vector<ImportProblem>& Problems() { return m_problems; }

private:
    std::size_t m_sourceIndex;
    std::string m_sourceName;
    std::shared_ptr<const FileSource> m_source;
    std::vector<HashGameItem> m_items;
    std::vector<RomHashRequest> m_requests;
    std::unordered_map<std::string, std::vector<GenericData::UniqueId>> m_gamesByKey;
    std::vector<ImportProblem> m_problems;
};

} // namespace RetroManager
