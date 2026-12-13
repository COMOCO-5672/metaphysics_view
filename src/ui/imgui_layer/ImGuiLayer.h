#pragma once

#include "../../core/camera/Camera.h"
#include "../../core/renderer/RenderAPI.h"
#include "../../core/renderer/RenderSettings.h"
#include "../../core/scene/Scene.h"
#include "../../core/threading/AsyncAssetLoader.h"
#include "../gizmo/TransformGizmo.h"

#include <functional>
#include <memory>
#include <string>

namespace Metaphysics
{

struct ViewportRect {
    float x = 0.0f;
    float y = 0.0f;
    float width = 800.0f;
    float height = 600.0f;
    bool isHovered = false;
    bool isFocused = false;
};

struct AppState {
    std::shared_ptr<Scene> currentScene;
    std::shared_ptr<Camera> camera;
    std::shared_ptr<Entity> selectedEntity;
    std::shared_ptr<Mesh> selectedMesh;

    RenderSettings renderSettings;
    RenderStats renderStats;
    AsyncLoadStatus asyncStatus;
    ViewportRect viewportRect;

    void *viewportTextureID = nullptr;
    bool usesOffscreenViewport = false;
    bool hasHdriEnvironment = false;
    int selectedLightIndex = 0;

    bool showDemoWindow = false;
    bool showSceneHierarchy = true;
    bool showProperties = true;
    bool showRenderSettings = true;
    bool showModelLoader = false;

    int screenWidth = 1280;
    int screenHeight = 720;

    std::string statusNotification;
    float statusNotificationTimer = 0.0f;
};

struct ImGuiInitInfo {
    void *window = nullptr;
    RendererAPIType rendererAPI = RendererAPIType::OpenGL;
    void *device = nullptr;
    void *deviceContext = nullptr;
};

class ImGuiLayer
{
public:
    ImGuiLayer();
    ~ImGuiLayer();

    bool Init(const ImGuiInitInfo &initInfo);
    void Shutdown();

    void BeginFrame();
    void EndFrame();

    void RenderUI(AppState &state);

    bool IsGizmoUsing() const { return m_transform_gizmo_.IsUsing(); }
    bool IsGizmoHovered() const { return m_transform_gizmo_.IsHovered(); }

    void OnModelLoadRequest(std::function<void(const std::string &)> callback)
    {
        m_on_model_load_ = std::move(callback);
    }
    void OnHdriLoadRequest(std::function<void(const std::string &)> callback)
    {
        m_on_hdri_load_ = std::move(callback);
    }
    void OnScreenshotRequest(std::function<void(const std::string &)> callback)
    {
        m_on_screenshot_ = std::move(callback);
    }
    void OnSaveSceneRequest(std::function<void(const std::string &)> callback)
    {
        m_on_save_scene_ = std::move(callback);
    }
    void OnLoadSceneRequest(std::function<void(const std::string &)> callback)
    {
        m_on_load_scene_ = std::move(callback);
    }
    void OnUndoRequest(std::function<void()> callback) { m_on_undo_ = std::move(callback); }
    void OnRedoRequest(std::function<void()> callback) { m_on_redo_ = std::move(callback); }
    void SetTransformHistory(TransformHistory *history) { m_transform_history_ = history; }
    void OnFocusSelectionRequest(std::function<void()> callback)
    {
        m_on_focus_selection_ = std::move(callback);
    }
    void OnExitRequest(std::function<void()> callback) { m_on_exit_ = std::move(callback); }

private:
    void applyBlenderStyle();
    void loadCrispFonts();

    void renderTopMenuBar(AppState &state);
    void renderOutlinerPanel(AppState &state, float x, float y, float width, float height);
    void renderViewportPanel(AppState &state, float x, float y, float width, float height);
    void renderInspectorPanel(AppState &state, float x, float y, float width, float height);
    void renderStatusBar(AppState &state, float y, float width, float height);
    void renderModelLoaderModal(AppState &state);

    void renderObjectTab(AppState &state);
    void renderMaterialTab(AppState &state);
    void renderLightingTab(AppState &state);
    void renderRenderSettingsTab(AppState &state);

private:
    std::function<void(const std::string &)> m_on_model_load_;
    std::function<void(const std::string &)> m_on_hdri_load_;
    std::function<void(const std::string &)> m_on_screenshot_;
    std::function<void(const std::string &)> m_on_save_scene_;
    std::function<void(const std::string &)> m_on_load_scene_;
    std::function<void()> m_on_undo_;
    std::function<void()> m_on_redo_;
    std::function<void()> m_on_focus_selection_;
    std::function<void()> m_on_exit_;

    TransformHistory *m_transform_history_ = nullptr;
    TransformGizmo m_transform_gizmo_;

    char m_model_path_buffer_[512] = {};
    char m_outliner_filter_[128] = {};
    float m_left_panel_width_ = 240.0f;
    float m_right_panel_width_ = 320.0f;
    int m_active_inspector_tab_ = 0;

    RendererAPIType m_renderer_api_ = RendererAPIType::OpenGL;
};

} // namespace Metaphysics
