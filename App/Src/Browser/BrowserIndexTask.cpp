#include "Browser/BrowserIndexTask.h"

namespace RetroManager
{

BrowserIndexTask::BrowserIndexTask(std::shared_ptr<const FileSource> source, std::shared_ptr<BrowserTaskState> state)
    : m_source(std::move(source)), m_state(std::move(state))
{
}

void BrowserIndexTask::Run()
{
    if (IsCancelled())
        m_state->cancel = true;
    try
    {
        std::expected<MemFileTree, GenericData::Error> tree = MemFileTree::Build(*m_source, "/", -1, &m_state->cancel);
        if (!tree)
            m_result = std::unexpected(tree.error());
        else
            m_result = std::make_shared<const MemFileTree>(std::move(*tree));
    }
    catch (...)
    {
        m_state->finished = true;
        throw;
    }
    m_state->finished = true;
}

} // namespace RetroManager
