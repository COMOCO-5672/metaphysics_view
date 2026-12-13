#pragma once

#include <GL/glew.h>
#include <GLFW/glfw3.h>

#include "../core/camera/Camera.h"
#include "../core/history/TransformHistory.h"
#include "../core/renderer/ISceneRenderer.h"
#include "../core/scene/Scene.h"
#include "../core/scene/SceneSerializer.h"
#include "../core/threading/AsyncAssetLoader.h"
#include "../platform/opengl/OpenGLRenderer.h"
#include "../ui/blender_ui/BlenderUI.h"
#include "../ui/imgui_layer/ImGuiLayer.h"
#ifdef TARGET_WINDOWS
#include "../platform/directx/DirectX11Renderer.h"
#endif

#include <memory>
#include <string>

namespace Metaphysics
{

struct ApplicationOptions {
    std::string initialModelPath;
    std::string initialHdriPath;
    std::string screenshotPath;
    std::string lightingPreset;
    int maxFrames = 0; // 0 = run interactively until closed
    int windowWidth = 1600;
    int windowHeight = 920;
};

class Application
{
public:
    Application();
    ~Application();

    bool Init(const ApplicationOptions &options = ApplicationOptions {});
    void Run();
    void Shutdown();

private:
    void processInput();
    void update(float deltaTime);
    void render();

    void loadModelAsync(const std::string &path, bool replaceScene = false);
    void loadHdriAsync(const std::string &path);
    void pollAsyncAssetResults();
    void applyLoadedModel(const std::shared_ptr<Model> &model, bool replaceScene);
    void focusCameraOnSelection();
    void loadStartupAssets();
    void saveScreenshot(const std::string &path);
    void saveStudioScene(const std::string &path);
    void loadStudioScene(const std::string &path);
    void undoTransform();
    void redoTransform();
    void pushNotification(const std::string &message, float durationSec = 4.0f);
    glm::vec3 computeSpawnPosition() const;
    bool isPointInsideViewport(double x, double y) const;

    static void framebufferSizeCallback(GLFWwindow *window, int width, int height);
    static void mouseButtonCallback(GLFWwindow *window, int button, int action, int mods);
    static void cursorPosCallback(GLFWwindow *window, double xpos, double ypos);
    static void scrollCallback(GLFWwindow *window, double xoffset, double yoffset);
    static void keyCallback(GLFWwindow *window, int key, int scancode, int action, int mods);
    static void dropCallback(GLFWwindow *window, int count, const char **paths);

private:
    enum class CameraDragMode {
        None = 0,
        Orbit,
        Pan,
        FlyLook
    };

    GLFWwindow *m_window_ = nullptr;
    ApplicationOptions m_options_;

    std::unique_ptr<ISceneRenderer> m_renderer_;
    std::unique_ptr<ImGuiLayer> m_imgui_layer_;
    std::unique_ptr<BlenderUI> m_blender_ui_;
    std::unique_ptr<AsyncAssetLoader> m_asset_loader_;
    TransformHistory m_transform_history_;
    std::vector<SerializedEntityRecord> m_pending_scene_entities_;

    AppState m_app_state_;
    RendererAPIType m_active_api_ = RendererAPIType::OpenGL;

    float m_last_frame_time_ = 0.0f;
    float m_delta_time_ = 0.0f;
    float m_smoothed_fps_ = 60.0f;
    int m_rendered_frames_ = 0;
    int m_frames_since_load_ = 0;
    bool m_screenshot_captured_ = false;

    CameraDragMode m_drag_mode_ = CameraDragMode::None;
    bool m_left_click_candidate_ = false;
    double m_press_mouse_x_ = 0.0;
    double m_press_mouse_y_ = 0.0;
    double m_last_mouse_x_ = 0.0;
    double m_last_mouse_y_ = 0.0;

    static Application *s_instance_;
};

} // namespace Metaphysics
