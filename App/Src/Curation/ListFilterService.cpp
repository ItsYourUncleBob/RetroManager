#include "Curation/ListFilterService.h"

#include <chrono>
#include <thread>

#include "Curation/ListFilterRunner.h"
#include "GDMainThreadQueue.h"
#include "GDWorkerPool.h"

namespace RetroManager
{

ListFilterResult ListFilterService::Run(GenericData::GDDocument& document, GenericData::GDCommandStack& stack, const ListFilterRequest& request,
                                        const RetroSystemTable& table, bool useLaunchBox)
{
    GenericData::GDMainThreadQueue queue;
    GenericData::GDWorkerPool pool(queue);
    ListFilterRunner runner(pool, queue, document, stack, request, table);
    runner.SetUseLaunchBox(useLaunchBox);
    runner.Start();
    while (!runner.IsFinished())
    {
        if (queue.Drain() == 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return runner.Result();
}

} // namespace RetroManager
