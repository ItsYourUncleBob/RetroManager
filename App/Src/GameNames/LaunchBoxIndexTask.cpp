#include "GameNames/LaunchBoxIndexTask.h"

#include "GameNames/LaunchBoxIndexStore.h"

namespace RetroManager
{

void LaunchBoxIndexTask::Run()
{
    std::expected<std::shared_ptr<const LaunchBoxNameIndex>, GenericData::Error> index = LaunchBoxIndexStore::Get(m_folder, m_cancel.get(), &m_built);
    if (index)
        m_index = std::move(*index);
    else
        m_error = index.error().ToString();
}

} // namespace RetroManager
