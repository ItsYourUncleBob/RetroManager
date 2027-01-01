#include "Hashing/ChecksumWriteTask.h"

#include "Hashing/ChecksumListWriter.h"

namespace RetroManager
{

ChecksumWriteTask::ChecksumWriteTask(std::filesystem::path list, std::string expected, std::vector<GameListHashFill> fills)
    : m_list(std::move(list)), m_expected(std::move(expected)), m_fills(std::move(fills)),
      m_outcome(std::unexpected(GenericData::Error("gamelist.xml was not written")))
{
}

void ChecksumWriteTask::Run()
{
    m_outcome = ChecksumListWriter::Write(m_list, m_expected, m_fills, ChecksumListWriter::Stamp());
}

} // namespace RetroManager
