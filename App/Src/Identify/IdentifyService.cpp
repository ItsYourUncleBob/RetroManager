#include "Identify/IdentifyService.h"

#include <chrono>
#include <thread>

#include "GDMainThreadQueue.h"
#include "GDWorkerPool.h"
#include "Identify/IdentifyRunner.h"

namespace RetroManager
{

IdentifyResult IdentifyService::Run(GenericData::GDDocument& document, GenericData::GDCommandStack& stack, const IdentifyRequest& request, const RetroSystemTable& table)
{
    GenericData::GDMainThreadQueue queue;
    GenericData::GDWorkerPool pool(queue);
    IdentifyRunner runner(pool, queue, document, stack, request, table);
    runner.Start();
    while (!runner.IsFinished())
    {
        if (queue.Drain() == 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return runner.Result();
}

} // namespace RetroManager
