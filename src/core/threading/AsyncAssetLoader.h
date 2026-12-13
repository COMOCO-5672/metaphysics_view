#pragma once

#include "../model/Model.h"
#include "../texture/Texture.h"
#include "ThreadPool.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace Metaphysics
{

enum class AsyncAssetKind {
    Model = 0,
    HdriEnvironment = 1
};

struct AsyncLoadResult {
    AsyncAssetKind kind = AsyncAssetKind::Model;
    std::string sourcePath;
    bool success = false;
    bool replaceScene = false;
    std::string errorMessage;
    std::shared_ptr<Model> model;
    std::shared_ptr<TextureData> hdrTexture;
};

struct AsyncLoadStatus {
    bool isBusy = false;
    float progress = 0.0f;
    std::string stageText;
    uint32_t activeJobCount = 0;
};

class AsyncAssetLoader
{
public:
    explicit AsyncAssetLoader(size_t workerCount = 0);
    ~AsyncAssetLoader();

    void RequestModelLoad(const std::string &resolvedPath, bool replaceScene = false);
    void RequestHdriLoad(const std::string &resolvedPath);

    std::vector<AsyncLoadResult> PollCompleted();
    AsyncLoadStatus GetStatus() const;
    void Shutdown();

private:
    void setStatus(float progress, const std::string &stage);

private:
    ThreadPool m_thread_pool_;
    mutable std::mutex m_result_mutex_;
    std::vector<AsyncLoadResult> m_completed_results_;

    mutable std::mutex m_status_mutex_;
    std::string m_current_stage_;
    std::atomic<float> m_progress_ { 0.0f };
    std::atomic<uint32_t> m_active_jobs_ { 0 };
};

} // namespace Metaphysics
