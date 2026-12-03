#include "structure/formats/McstructureExportWriter.h"

#include <utility>

namespace lholo::structure {

McstructureExportWriter::McstructureExportWriter() : mThread([this] { run(); }) {}

McstructureExportWriter::~McstructureExportWriter() {
    {
        std::lock_guard lock(mMutex);
        mStopping = true;
    }
    mWake.notify_one();
    mThread.join();
}

std::future<bool> McstructureExportWriter::submit(std::filesystem::path output, std::string prefix, std::string tail,
                                                  std::int32_t count, FillStructureIndices fill) {
    std::packaged_task<bool()> job([output = std::move(output), prefix = std::move(prefix), tail = std::move(tail),
                                    count, fill = std::move(fill)]() mutable {
        try {
            return writeIndexedMcstructure(output, std::move(prefix), tail, count, fill);
        } catch (std::exception const&) {
            return false;
        }
    });
    auto result = job.get_future();
    {
        std::lock_guard lock(mMutex);
        mJobs.push(std::move(job));
    }
    mWake.notify_one();
    return result;
}

void McstructureExportWriter::run() {
    for (;;) {
        std::packaged_task<bool()> job;
        {
            std::unique_lock lock(mMutex);
            mWake.wait(lock, [&] { return mStopping || !mJobs.empty(); });
            if (mJobs.empty()) return;
            job = std::move(mJobs.front());
            mJobs.pop();
        }
        job();
    }
}
}
