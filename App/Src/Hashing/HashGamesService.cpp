#include "Hashing/HashGamesService.h"

#include <chrono>
#include <thread>

#include "GDMainThreadQueue.h"
#include "GDWorkerPool.h"
#include "Hashing/HashGamesRunner.h"

namespace RetroManager
{

HashGamesResult HashGamesService::Run(GenericData::GDDocument& document, GenericData::GDCommandStack& stack, const HashGamesRequest& request, const RetroSystemTable& table)
{
    GenericData::GDMainThreadQueue queue;
    GenericData::GDWorkerPool pool(queue);
    HashGamesRunner runner(pool, document, stack, request, table);
    runner.Start();
    while (!runner.IsFinished())
    {
        if (queue.Drain() == 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return runner.Result();
}

} // namespace RetroManager
