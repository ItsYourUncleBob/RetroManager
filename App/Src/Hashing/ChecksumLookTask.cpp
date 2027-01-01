#include "Hashing/ChecksumLookTask.h"

#include "Hashing/SourceChecksumLook.h"

namespace RetroManager
{

ChecksumLookTask::ChecksumLookTask(ImportSourceInfo source, std::set<std::string> arcade) : m_source(std::move(source)), m_arcade(std::move(arcade)) {}

void ChecksumLookTask::Run()
{
    m_plan = SourceChecksumLook::Look(m_source, m_arcade, this);
}

} // namespace RetroManager
