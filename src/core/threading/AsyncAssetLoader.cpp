#include "AsyncAssetLoader.h"

namespace Metaphysics
{

AsyncAssetLoader::AsyncAssetLoader(size_t workerCount)
    : m_thread_pool_(workerCount)
{
}

AsyncAssetLoader::~AsyncAssetLoader()
{
    Shutdown();
}

void AsyncAssetLoader::RequestModelLoad(const std::string &resolvedPath, bool replaceScene)
{
    m_active_jobs_.fetch_add(1, std::memory_order_relaxed);
    setStatus(0.02f, "Queued model: " + resolvedPath);

    m_thread_pool_.Enqueue(
        [this, resolvedPath, replaceScene]()
        {
            AsyncLoadResult result;
            result.kind = AsyncAssetKind::Model;
            result.sourcePath = resolvedPath;
            result.replaceScene = replaceScene;

            auto model = std::make_shared<Model>();
            const bool loaded = model->LoadFromFile(
                resolvedPath,
                [this](float progress, const std::string &stage)
                {
                    setStatus(progress, stage);
                });

            result.success = loaded;
            if (loaded) {
                result.model = std::move(model);
            }
            else {
                result.errorMessage = "Failed to load model: " + resolvedPath;
            }

            {
                std::lock_guard<std::mutex> lock(m_result_mutex_);
                m_completed_results_.push_back(std::move(result));
            }
            m_active_jobs_.fetch_sub(1, std::memory_order_relaxed);
        });
}

void AsyncAssetLoader::RequestHdriLoad(const std::string &resolvedPath)
{
    m_active_jobs_.fetch_add(1, std::memory_order_relaxed);
    setStatus(0.15f, "Loading HDRI environment...");

    m_thread_pool_.Enqueue(
        [this, resolvedPath]()
        {
            AsyncLoadResult result;
            result.kind = AsyncAssetKind::HdriEnvironment;
            result.sourcePath = resolvedPath;

            auto hdr = TextureLoader::LoadHdrFromFile(resolvedPath, true);
            result.success = (hdr && hdr->IsValid());
            if (result.success) {
                result.hdrTexture = std::move(hdr);
            }
            else {
                result.errorMessage = "Failed to load HDRI: " + resolvedPath;
            }

            {
                std::lock_guard<std::mutex> lock(m_result_mutex_);
                m_completed_results_.push_back(std::move(result));
            }
            m_active_jobs_.fetch_sub(1, std::memory_order_relaxed);
        });
}

std::vector<AsyncLoadResult> AsyncAssetLoader::PollCompleted()
{
    std::vector<AsyncLoadResult> out;
    std::lock_guard<std::mutex> lock(m_result_mutex_);
    if (!m_completed_results_.empty()) {
        out.swap(m_completed_results_);
    }
    return out;
}

AsyncLoadStatus AsyncAssetLoader::GetStatus() const
{
    AsyncLoadStatus status;
    status.activeJobCount = m_active_jobs_.load(std::memory_order_relaxed);
    status.isBusy = (status.activeJobCount > 0);
    status.progress = m_progress_.load(std::memory_order_relaxed);
    {
        std::lock_guard<std::mutex> lock(m_status_mutex_);
        status.stageText = m_current_stage_;
    }
    return status;
}

void AsyncAssetLoader::Shutdown()
{
    m_thread_pool_.Shutdown();
}

void AsyncAssetLoader::setStatus(float progress, const std::string &stage)
{
    m_progress_.store(progress, std::memory_order_relaxed);
    std::lock_guard<std::mutex> lock(m_status_mutex_);
    m_current_stage_ = stage;
}

} // namespace Metaphysics
