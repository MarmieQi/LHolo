#pragma once

#include "structure/formats/McstructureOutput.h"

#include <condition_variable>
#include <future>
#include <mutex>
#include <queue>
#include <thread>

namespace lholo::structure {

// Both export screens share this FIFO so saves to the same path commit in request order.
class McstructureExportWriter {
public:
    McstructureExportWriter();
    ~McstructureExportWriter();
    std::future<bool> submit(std::filesystem::path output, std::string prefix, std::string tail,
                             std::int32_t count, FillStructureIndices fill);

private:
    void run();

    std::queue<std::packaged_task<bool()>> mJobs;
    std::mutex mMutex;
    std::condition_variable mWake;
    bool mStopping{};
    std::thread mThread;
};
}
