#include "ThreadAllocator.h"

#include <cassert>


namespace Hakko
{

ThreadAllocator::ThreadAllocator()
{
    Init();
}

ThreadAllocator::~ThreadAllocator()
{
    Finalize();
}


ThreadAllocator& ThreadAllocator::getInstance()
{
    static ThreadAllocator instance;

    return instance;
}


void ThreadAllocator::Init()
{
    uint32_t coreCount = std::thread::hardware_concurrency();
    if (coreCount == 0)
    {
        coreCount = 1;
    }

    threadList.reserve(coreCount - 1);
    for (uint32_t i = 1; i < coreCount; ++i)
    {
        threadList.emplace_back(&ThreadAllocator::WorkerLoop, this, i);
    }
}

void ThreadAllocator::Finalize()
{
    quitRequested.store(true);
    runNumber.fetch_add(1);
    runNumber.notify_all();

    for (std::thread& thread : threadList)
    {
        thread.join();
    }
    threadList.clear();

    if (asyncThread.joinable())
    {
        asyncPushCount.fetch_add(1);
        asyncPushCount.notify_all();
        asyncThread.join();
    }
}


void ThreadAllocator::WorkerLoop(uint32_t workerIndex)
{
    uint32_t seenRunNumber = 0;

    while (true)
    {
        runNumber.wait(seenRunNumber);

        if (quitRequested.load())
        {
            return;
        }

        const uint32_t currentRunNumber = runNumber.load();
        if (currentRunNumber == seenRunNumber)
        {
            continue;
        }
        seenRunNumber = currentRunNumber;

        PullTasks(workerIndex);

        if (busyThreadCount.fetch_sub(1) == 1)
        {
            busyThreadCount.notify_one();
        }
    }
}

void ThreadAllocator::PullTasks(uint32_t workerIndex)
{
    while (true)
    {
        const uint32_t taskIndex = nextTaskIndex.fetch_add(1);
        if (taskIndex >= runTaskCount)
        {
            break;
        }

        runTask(taskIndex, workerIndex);
    }
}

void ThreadAllocator::AsyncLoop()
{
    uint32_t processedCount = 0;

    while (true)
    {
        asyncPushCount.wait(processedCount);

        if (quitRequested.load())
        {
            return;
        }

        std::function<void()> task;
        {
            std::lock_guard<std::mutex> lock(asyncTaskLock);
            task = std::move(asyncTaskList.front());
            asyncTaskList.pop_front();
        }

        task();

        processedCount++;
        asyncDoneCount.store(processedCount);
        asyncDoneCount.notify_all();
    }
}


uint32_t ThreadAllocator::GetWorkerCount()
{
    return (uint32_t)threadList.size() + 1;
}


uint32_t ThreadAllocator::Acquire()
{
    assert(!acquired);
    acquired = true;

    return GetWorkerCount();
}

void ThreadAllocator::Release()
{
    assert(acquired && !started);
    acquired = false;
}


void ThreadAllocator::Start(uint32_t taskCount, const std::function<void(uint32_t taskIndex, uint32_t workerIndex)>& task)
{
    assert(acquired && !started);
    started = true;

    runTask = task;
    runTaskCount = taskCount;
    nextTaskIndex.store(0);

    if (taskCount == 0)
    {
        return;
    }

    busyThreadCount.store((uint32_t)threadList.size());
    runNumber.fetch_add(1);
    runNumber.notify_all();
}

void ThreadAllocator::Wait()
{
    assert(started);

    PullTasks(0);

    uint32_t busyCount = busyThreadCount.load();
    while (busyCount != 0)
    {
        busyThreadCount.wait(busyCount);
        busyCount = busyThreadCount.load();
    }

    runTask = nullptr;
    runTaskCount = 0;
    started = false;
}


void ThreadAllocator::StartAsync(const std::function<void()>& task)
{
    if (!asyncThread.joinable())
    {
        asyncThread = std::thread(&ThreadAllocator::AsyncLoop, this);
    }

    {
        std::lock_guard<std::mutex> lock(asyncTaskLock);
        asyncTaskList.push_back(task);
    }

    asyncPushCount.fetch_add(1);
    asyncPushCount.notify_one();
}

void ThreadAllocator::WaitAsync()
{
    const uint32_t pushCount = asyncPushCount.load();

    uint32_t doneCount = asyncDoneCount.load();
    while (doneCount != pushCount)
    {
        asyncDoneCount.wait(doneCount);
        doneCount = asyncDoneCount.load();
    }
}

}
