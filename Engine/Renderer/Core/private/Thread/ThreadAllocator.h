#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <thread>
#include <vector>

namespace Hakko
{

class ThreadAllocator
{

public:
    static ThreadAllocator& getInstance();

private:
    ThreadAllocator();
    ThreadAllocator(const ThreadAllocator&) = delete;
    ThreadAllocator& operator=(const ThreadAllocator&) = delete;

public:
    ~ThreadAllocator();


private:
    void Init();
    void Finalize();

    void WorkerLoop(uint32_t workerIndex);
    void PullTasks(uint32_t workerIndex);


private:
    std::vector<std::thread> threadList;

    std::function<void(uint32_t, uint32_t)> runTask;
    uint32_t runTaskCount = 0;
    std::atomic<uint32_t> nextTaskIndex = 0;

    std::atomic<uint32_t> runNumber = 0;
    std::atomic<uint32_t> busyThreadCount = 0;
    std::atomic<bool> quitRequested = false;

    bool acquired = false;
    bool started = false;


public:
    uint32_t GetWorkerCount();

    uint32_t Acquire();
    void Release();

    void Start(uint32_t taskCount, const std::function<void(uint32_t taskIndex, uint32_t workerIndex)>& task);

    void Wait();

};

}
