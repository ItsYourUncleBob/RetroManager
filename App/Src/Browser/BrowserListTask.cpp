#include "Browser/BrowserListTask.h"

#include "Browser/BrowserEntryOrder.h"

namespace RetroManager
{

BrowserListTask::BrowserListTask(std::shared_ptr<const FileSource> source, std::string sharePath, std::uint64_t node)
    : m_source(std::move(source)), m_sharePath(std::move(sharePath)), m_node(node)
{
}

void BrowserListTask::Run()
{
    m_result = m_source->ListDirectory(m_sharePath);
    if (m_result)
        BrowserEntryOrder::Sort(*m_result);
}

} // namespace RetroManager
