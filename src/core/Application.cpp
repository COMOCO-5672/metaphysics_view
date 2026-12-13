#include "Application.h"

#include "../core/model/Model.h"
#include "imgui.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>

namespace Metaphysics
{

namespace
{

std::string resolveProjectPath(const std::string &inputPath)
{
    namespace fs = std::filesystem;

    if (inputPath.empty()) {
        return inputPath;
    }

    const fs::path requested(inputPath);
    if (requested.is_absolute() && fs::exists(requested)) {
        return requested.string();
    }

    fs::path cursor = fs::current_path();
    for (int i = 0; i < 8; ++i) {
        const fs::path candidate = cursor / requested;
        if (fs::exists(candidate)) {
            return candidate.lexically_normal().string();
        }

        const fs::path modelsRoot = cursor / "models";
        if (fs::exists(modelsRoot) && fs::exists(modelsRoot / requested.filename()) &&
            requested.parent_path().empty()) {
            return (modelsRoot / requested.filename()).lexically_normal().string();
        }

        if (!cursor.has_parent_path()) {
            break;
        }
        cursor = cursor.parent_path();
    }

    return inputPath;
}

std::string toLowerCopy(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

} // namespace

Application *Application::s_instance_ = nullptr;

Application::Application()
{
    s_instance_ = this;
}

Application::~Application()
{
    Shutdown();
    if (s_instance_ == this) {
        s_instance_ = nullptr;
    }
}

bool Application::Init(const ApplicationOptions &options)
{
    m_options_ = options;

    bool useImGui = true;
#ifdef TARGET_WINDOWS
    if (const char *uiBackend = std::getenv("METAPHYSICS_UI")) {
        const std::string uiValue = toLowerCopy(uiBackend);
        if (uiValue == "blender") {
            useImGui = false;
        }
    }

    m_active_api_ = RendererAPIType::OpenGL;
    if (const char *backend = std::getenv("METAPHYSICS_RENDERER")) {
        const std::string value = toLowerCopy(backend);
        if (value == "dx11" || value == "directx" || value == "directx11") {
            m_active_api_ = RendererAPIType::DirectX11;
        }
        else if (value == "gl" || value == "opengl") {
            m_active_api_ = RendererAPIType::OpenGL;
        }
    }
#endif

    RenderAPI::SetAPI(m_active_api_);

    if (!glfwInit()) {
        std::cerr << "Failed to initialize GLFW" << std::endl;
        return false;
    }

    if (m_active_api_ == RendererAPIType::OpenGL) {
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    }
    else {
        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    }

    m_window_ = glfwCreateWindow(m_options_.windowWidth, m_options_.windowHeight,
                                 "Metaphysics 3D Studio — PBR Model Renderer", nullptr, nullptr);
    if (!m_window_) {
        std::cerr << "Failed to create GLFW window" << std::endl;
        glfwTerminate();
        return false;
    }

    if (m_active_api_ == RendererAPIType::OpenGL) {
        glfwMakeContextCurrent(m_window_);
        glfwSwapInterval(1);

        glewExperimental = GL_TRUE;
        if (glewInit() != GLEW_OK) {
            std::cerr << "Failed to initialize GLEW" << std::endl;
            return false;
        }

        m_renderer_ = std::make_unique<OpenGLRenderer>();
    }
#ifdef TARGET_WINDOWS
    else if (m_active_api_ == RendererAPIType::DirectX11) {
        m_renderer_ = std::make_unique<DirectX11Renderer>();
    }
#endif

    glfwSetFramebufferSizeCallback(m_window_, framebufferSizeCallback);
    glfwSetMouseButtonCallback(m_window_, mouseButtonCallback);
    glfwSetCursorPosCallback(m_window_, cursorPosCallback);
    glfwSetScrollCallback(m_window_, scrollCallback);
    glfwSetKeyCallback(m_window_, keyCallback);
    glfwSetDropCallback(m_window_, dropCallback);

    if (!m_renderer_ || !m_renderer_->Init(m_window_)) {
        std::cerr << "Failed to initialize renderer" << std::endl;
        return false;
    }

    m_asset_loader_ = std::make_unique<AsyncAssetLoader>();

    if (useImGui) {
        m_imgui_layer_ = std::make_unique<ImGuiLayer>();
        const auto uiCtx = m_renderer_->GetUIContext();
        ImGuiInitInfo initInfo {};
        initInfo.window = m_window_;
        initInfo.rendererAPI = m_active_api_;
        initInfo.device = uiCtx.device;
        initInfo.deviceContext = uiCtx.deviceContext;

        if (!m_imgui_layer_->Init(initInfo)) {
            std::cerr << "Failed to initialize ImGui layer" << std::endl;
            return false;
        }

        m_imgui_layer_->OnModelLoadRequest([this](const std::string &path) { loadModelAsync(path, false); });
        m_imgui_layer_->OnHdriLoadRequest([this](const std::string &path) { loadHdriAsync(path); });
        m_imgui_layer_->OnScreenshotRequest([this](const std::string &path) { saveScreenshot(path); });
        m_imgui_layer_->OnSaveSceneRequest([this](const std::string &path) { saveStudioScene(path); });
        m_imgui_layer_->OnLoadSceneRequest([this](const std::string &path) { loadStudioScene(path); });
        m_imgui_layer_->OnUndoRequest([this]() { undoTransform(); });
        m_imgui_layer_->OnRedoRequest([this]() { redoTransform(); });
        m_imgui_layer_->SetTransformHistory(&m_transform_history_);
        m_imgui_layer_->OnFocusSelectionRequest([this]() { focusCameraOnSelection(); });
        m_imgui_layer_->OnExitRequest([this]()
                                      {
                                          if (m_window_) glfwSetWindowShouldClose(m_window_, GLFW_TRUE);
                                      });
    }
    else {
        m_blender_ui_ = std::make_unique<BlenderUI>();
    }

    m_app_state_.currentScene = std::make_shared<Scene>("Main Studio Scene");
    m_app_state_.camera =
        std::make_shared<Camera>(glm::vec3(3.5f, 2.2f, 4.5f), glm::vec3(0.0f, 1.0f, 0.0f), -125.0f, -18.0f);
    m_app_state_.usesOffscreenViewport = m_renderer_->UsesOffscreenViewport();

    int width = 0;
    int height = 0;
    glfwGetFramebufferSize(m_window_, &width, &height);
    m_app_state_.screenWidth = width;
    m_app_state_.screenHeight = height;
    m_renderer_->SetViewport(0, 0, static_cast<uint32_t>(width), static_cast<uint32_t>(height));
    if (m_blender_ui_) {
        m_blender_ui_->SetViewportSize(width, height);
    }

    loadStartupAssets();

    std::cout << "Metaphysics 3D Studio initialized ("
              << (m_active_api_ == RendererAPIType::DirectX11 ? "DirectX11" : "OpenGL 3.3") << ")"
              << std::endl;
    return true;
}

void Application::Run()
{
    m_last_frame_time_ = static_cast<float>(glfwGetTime());

    while (!glfwWindowShouldClose(m_window_)) {
        const float currentFrame = static_cast<float>(glfwGetTime());
        m_delta_time_ = std::clamp(currentFrame - m_last_frame_time_, 0.0001f, 0.1f);
        m_last_frame_time_ = currentFrame;

        const float instantFps = 1.0f / m_delta_time_;
        m_smoothed_fps_ = m_smoothed_fps_ * 0.9f + instantFps * 0.1f;

        processInput();
        update(m_delta_time_);
        render();

        ++m_rendered_frames_;
        if (!m_app_state_.asyncStatus.isBusy) {
            ++m_frames_since_load_;
        }
        else {
            m_frames_since_load_ = 0;
        }

        if (!m_options_.screenshotPath.empty() && !m_screenshot_captured_ &&
            !m_app_state_.asyncStatus.isBusy && m_frames_since_load_ >= 4) {
            saveScreenshot(m_options_.screenshotPath);
            m_screenshot_captured_ = true;
        }

        if (m_options_.maxFrames > 0 && !m_app_state_.asyncStatus.isBusy &&
            m_frames_since_load_ >= 6 && m_rendered_frames_ >= m_options_.maxFrames) {
            break;
        }

        glfwPollEvents();
    }
}

void Application::Shutdown()
{
    if (m_asset_loader_) {
        m_asset_loader_->Shutdown();
        m_asset_loader_.reset();
    }

    if (m_imgui_layer_) {
        m_imgui_layer_->Shutdown();
        m_imgui_layer_.reset();
    }

    if (m_renderer_) {
        m_renderer_->Shutdown();
        m_renderer_.reset();
    }

    if (m_window_) {
        glfwDestroyWindow(m_window_);
        m_window_ = nullptr;
    }

    glfwTerminate();
}

void Application::processInput()
{
    if (!m_window_ || !m_app_state_.camera) {
        return;
    }

    if (m_imgui_layer_ && ImGui::GetIO().WantTextInput) {
        return;
    }

    const bool canMove = (m_drag_mode_ == CameraDragMode::FlyLook) ||
                         m_app_state_.viewportRect.isHovered || !m_imgui_layer_;
    if (!canMove) {
        return;
    }

    const bool boost = (glfwGetKey(m_window_, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS) ||
                       (glfwGetKey(m_window_, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS);

    if (glfwGetKey(m_window_, GLFW_KEY_W) == GLFW_PRESS) {
        m_app_state_.camera->ProcessKeyboard(CameraMovement::FORWARD, m_delta_time_, boost);
    }
    if (glfwGetKey(m_window_, GLFW_KEY_S) == GLFW_PRESS) {
        m_app_state_.camera->ProcessKeyboard(CameraMovement::BACKWARD, m_delta_time_, boost);
    }
    if (glfwGetKey(m_window_, GLFW_KEY_A) == GLFW_PRESS) {
        m_app_state_.camera->ProcessKeyboard(CameraMovement::LEFT, m_delta_time_, boost);
    }
    if (glfwGetKey(m_window_, GLFW_KEY_D) == GLFW_PRESS) {
        m_app_state_.camera->ProcessKeyboard(CameraMovement::RIGHT, m_delta_time_, boost);
    }
    if (glfwGetKey(m_window_, GLFW_KEY_Q) == GLFW_PRESS) {
        m_app_state_.camera->ProcessKeyboard(CameraMovement::DOWN, m_delta_time_, boost);
    }
    if (glfwGetKey(m_window_, GLFW_KEY_E) == GLFW_PRESS) {
        m_app_state_.camera->ProcessKeyboard(CameraMovement::UP, m_delta_time_, boost);
    }
}

void Application::update(float deltaTime)
{
    pollAsyncAssetResults();

    if (m_asset_loader_) {
        m_app_state_.asyncStatus = m_asset_loader_->GetStatus();
    }

    if (m_app_state_.statusNotificationTimer > 0.0f) {
        m_app_state_.statusNotificationTimer =
            std::max(0.0f, m_app_state_.statusNotificationTimer - deltaTime);
    }

    // Turntable auto-orbit showcase mode
    if (m_app_state_.renderSettings.turntableEnabled && m_app_state_.camera &&
        m_drag_mode_ == CameraDragMode::None) {
        const float degDelta = m_app_state_.renderSettings.turntableSpeedDegPerSec * deltaTime;
        m_app_state_.camera->Orbit(degDelta / 0.35f, 0.0f);
    }

    // Resize offscreen render target to match the ImGui viewport size
    if (m_renderer_ && m_renderer_->UsesOffscreenViewport() && m_imgui_layer_) {
        const uint32_t vpW = static_cast<uint32_t>(std::max(m_app_state_.viewportRect.width, 64.0f));
        const uint32_t vpH = static_cast<uint32_t>(std::max(m_app_state_.viewportRect.height, 64.0f));
        m_renderer_->ResizeViewport(vpW, vpH);
    }
}

void Application::render()
{
    m_renderer_->BeginFrame(m_app_state_.renderSettings.clearColor);
    m_renderer_->RenderScene(m_app_state_.currentScene, m_app_state_.camera,
                             m_app_state_.renderSettings);

    m_app_state_.renderStats = m_renderer_->GetRenderStats();
    m_app_state_.renderStats.fps = m_smoothed_fps_;
    m_app_state_.renderStats.frameTimeMs = m_delta_time_ * 1000.0f;
    m_app_state_.viewportTextureID = m_renderer_->GetViewportTextureID();
    m_app_state_.hasHdriEnvironment = m_renderer_->HasEnvironmentMap();

    if (m_blender_ui_) {
        const BlenderUIModel uiModel = m_blender_ui_->BuildModel(
            m_app_state_.currentScene, m_app_state_.selectedEntity, m_app_state_.renderSettings);
        BlenderDrawList drawList;
        m_blender_ui_->BuildDrawList(uiModel, drawList);
        m_renderer_->RenderBlenderUI(drawList);
    }
    else if (m_imgui_layer_) {
        m_imgui_layer_->BeginFrame();
        m_imgui_layer_->RenderUI(m_app_state_);
        m_imgui_layer_->EndFrame();
    }

    m_renderer_->EndFrame();

    if (m_active_api_ == RendererAPIType::OpenGL) {
        glfwSwapBuffers(m_window_);
    }
}

void Application::loadModelAsync(const std::string &path, bool replaceScene)
{
    const std::string resolved = resolveProjectPath(path);
    if (resolved.empty() || !std::filesystem::exists(resolved)) {
        pushNotification("Model not found: " + path);
        std::cerr << "Model not found: " << resolved << std::endl;
        return;
    }

    if (m_asset_loader_) {
        m_asset_loader_->RequestModelLoad(resolved, replaceScene);
    }
}

void Application::loadHdriAsync(const std::string &path)
{
    const std::string resolved = resolveProjectPath(path);
    if (resolved.empty() || !std::filesystem::exists(resolved)) {
        pushNotification("HDRI not found: " + path);
        return;
    }

    if (m_asset_loader_) {
        m_asset_loader_->RequestHdriLoad(resolved);
    }
}

void Application::pollAsyncAssetResults()
{
    if (!m_asset_loader_) {
        return;
    }

    auto results = m_asset_loader_->PollCompleted();
    for (auto &res : results) {
        m_frames_since_load_ = 0;
        if (res.kind == AsyncAssetKind::Model) {
            if (res.success && res.model) {
                applyLoadedModel(res.model, res.replaceScene);
                pushNotification("Loaded model: " + res.model->GetName() + " (" +
                                 std::to_string(res.model->GetMeshes().size()) + " meshes)");
            }
            else {
                pushNotification(res.errorMessage);
            }
        }
        else if (res.kind == AsyncAssetKind::HdriEnvironment) {
            if (res.success && res.hdrTexture && m_renderer_) {
                m_renderer_->SetEnvironmentMap(res.hdrTexture);
                m_app_state_.renderSettings.environment.hdriPath = res.sourcePath;
                m_app_state_.renderSettings.environment.skyboxMode = SkyboxMode::HdriEnvironment;
                pushNotification("Loaded HDRI environment");
            }
            else {
                pushNotification(res.errorMessage);
            }
        }
    }
}

void Application::applyLoadedModel(const std::shared_ptr<Model> &model, bool replaceScene)
{
    if (!model || !m_app_state_.currentScene) {
        return;
    }

    if (replaceScene) {
        m_app_state_.currentScene->Clear();
        m_app_state_.selectedEntity = nullptr;
        m_app_state_.selectedMesh = nullptr;
    }

    const glm::vec3 spawnPos = computeSpawnPosition();
    auto entity = m_app_state_.currentScene->CreateEntity(model->GetName(), model);
    entity->SetPosition(spawnPos);

    // Apply deferred serialized transform if this model was loaded via .mscene
    for (auto it = m_pending_scene_entities_.begin(); it != m_pending_scene_entities_.end(); ++it) {
        if (resolveProjectPath(it->modelPath) == resolveProjectPath(model->GetPath())) {
            entity->SetName(it->name);
            entity->SetPosition(it->position);
            entity->SetRotation(it->rotation);
            entity->SetScale(it->scale);
            entity->SetVisible(it->visible);
            m_pending_scene_entities_.erase(it);
            break;
        }
    }

    if (m_app_state_.selectedEntity) {
        m_app_state_.selectedEntity->SetSelected(false);
    }
    m_app_state_.selectedEntity = entity;
    entity->SetSelected(true);
    m_app_state_.selectedMesh =
        model->GetMeshes().empty() ? nullptr : model->GetMeshes()[0];

    // If the model contains an embedded HeroCamera (like cyberpunk_vending_tifa.glb), frame with it
    if (!model->GetEmbeddedCameras().empty() && m_app_state_.camera) {
        const auto &cam = model->GetEmbeddedCameras()[0];
        const glm::mat4 entityMat = entity->GetTransform();
        m_app_state_.camera->SetPosition(glm::vec3(entityMat * glm::vec4(cam.position, 1.0f)));
        m_app_state_.camera->LookAt(glm::vec3(entityMat * glm::vec4(cam.target, 1.0f)));
        m_app_state_.camera->SetZoom(cam.fovDeg);
        // Disable wireframe overlay on hero multi-mesh scenes so PBR shaders shine cleanly
        if (model->GetMeshes().size() > 8) {
            m_app_state_.renderSettings.showSelectionOutline = false;
        }
    }
    else {
        focusCameraOnSelection();
    }
}

void Application::focusCameraOnSelection()
{
    if (!m_app_state_.camera) {
        return;
    }

    glm::vec3 mn(-1.0f);
    glm::vec3 mx(1.0f);
    if (m_app_state_.selectedEntity) {
        m_app_state_.selectedEntity->ComputeWorldAABB(mn, mx);
    }
    else if (m_app_state_.currentScene &&
             !m_app_state_.currentScene->ComputeSceneWorldAABB(mn, mx)) {
        return;
    }

    m_app_state_.camera->FocusOnBounds(mn, mx);
}

void Application::loadStartupAssets()
{
    // Apply lighting preset if requested via CLI
    if (!m_options_.lightingPreset.empty()) {
        const std::string p = toLowerCopy(m_options_.lightingPreset);
        if (p == "cyberpunk") {
            m_app_state_.renderSettings.ApplyLightingPreset(LightingPreset::CyberpunkNeon);
        }
        else if (p == "daylight") {
            m_app_state_.renderSettings.ApplyLightingPreset(LightingPreset::DaylightOutdoor);
        }
        else if (p == "rim") {
            m_app_state_.renderSettings.ApplyLightingPreset(LightingPreset::DramaticRim);
        }
        else {
            m_app_state_.renderSettings.ApplyLightingPreset(LightingPreset::StudioThreePoint);
        }
    }

    // Explicit CLI paths take priority
    if (!m_options_.initialHdriPath.empty()) {
        loadHdriAsync(m_options_.initialHdriPath);
    }
    if (!m_options_.initialModelPath.empty()) {
        loadModelAsync(m_options_.initialModelPath, true);
        return;
    }

    // Auto-detect exported cyberpunk_vending_tifa showcase model + HDRI if present
    const std::string showcaseGlb =
        resolveProjectPath("models/cyberpunk_vending_tifa/cyberpunk_vending_tifa.glb");
    const std::string showcaseHdri =
        resolveProjectPath("models/cyberpunk_vending_tifa/cobblestone_street_night_1k.hdr");

    if (std::filesystem::exists(showcaseGlb)) {
        m_app_state_.renderSettings.ApplyLightingPreset(LightingPreset::CyberpunkNeon);
        if (std::filesystem::exists(showcaseHdri)) {
            loadHdriAsync(showcaseHdri);
        }
        loadModelAsync(showcaseGlb, true);
        return;
    }

    const std::string defaultCube = resolveProjectPath("models/cube.obj");
    if (std::filesystem::exists(defaultCube)) {
        loadModelAsync(defaultCube, true);
    }
    else {
        applyLoadedModel(Model::CreateSphere(0.85f), true);
    }
}

void Application::saveScreenshot(const std::string &path)
{
    if (!m_renderer_) {
        return;
    }
    if (m_renderer_->CaptureViewportToPng(path)) {
        pushNotification("Saved render: " + std::filesystem::path(path).filename().string());
        std::cout << "Saved viewport render to: " << path << std::endl;
    }
    else {
        pushNotification("Failed to save render: " + path);
    }
}

void Application::saveStudioScene(const std::string &path)
{
    if (SceneSerializer::SaveToFile(path, m_app_state_.currentScene, m_app_state_.camera,
                                    m_app_state_.renderSettings)) {
        pushNotification("Saved scene: " + std::filesystem::path(path).filename().string());
    }
    else {
        pushNotification("Failed to save scene");
    }
}

void Application::loadStudioScene(const std::string &path)
{
    LoadedSceneDocument doc;
    if (!SceneSerializer::LoadFromFile(path, doc)) {
        pushNotification("Failed to load scene: " + path);
        return;
    }

    m_transform_history_.Clear();
    m_app_state_.renderSettings = doc.renderSettings;
    if (m_app_state_.currentScene) {
        m_app_state_.currentScene->Clear();
        m_app_state_.currentScene->SetName(doc.sceneName);
    }
    m_app_state_.selectedEntity = nullptr;
    m_app_state_.selectedMesh = nullptr;

    if (m_app_state_.camera) {
        m_app_state_.camera->SetPosition(doc.cameraPosition);
        m_app_state_.camera->LookAt(doc.cameraTarget);
        m_app_state_.camera->SetZoom(doc.cameraZoom);
    }

    if (!doc.renderSettings.environment.hdriPath.empty()) {
        loadHdriAsync(doc.renderSettings.environment.hdriPath);
    }

    for (const auto &rec : doc.entities) {
        if (rec.modelPath == "<procedural>/cube") {
            auto e = m_app_state_.currentScene->CreateEntity(rec.name, Model::CreateCube(1.2f));
            e->SetPosition(rec.position);
            e->SetRotation(rec.rotation);
            e->SetScale(rec.scale);
            e->SetVisible(rec.visible);
        }
        else if (rec.modelPath == "<procedural>/sphere") {
            auto e = m_app_state_.currentScene->CreateEntity(rec.name, Model::CreateSphere(0.85f));
            e->SetPosition(rec.position);
            e->SetRotation(rec.rotation);
            e->SetScale(rec.scale);
            e->SetVisible(rec.visible);
        }
        else if (rec.modelPath == "<procedural>/plane") {
            auto e = m_app_state_.currentScene->CreateEntity(rec.name, Model::CreatePlane(14.0f, 14.0f));
            e->SetPosition(rec.position);
            e->SetRotation(rec.rotation);
            e->SetScale(rec.scale);
            e->SetVisible(rec.visible);
        }
        else if (!rec.modelPath.empty()) {
            m_pending_scene_entities_.push_back(rec);
            loadModelAsync(rec.modelPath, false);
        }
    }

    pushNotification("Loaded scene: " + std::filesystem::path(path).filename().string());
}

void Application::undoTransform()
{
    if (m_transform_history_.Undo(m_app_state_.currentScene)) {
        pushNotification("Undo transform");
    }
}

void Application::redoTransform()
{
    if (m_transform_history_.Redo(m_app_state_.currentScene)) {
        pushNotification("Redo transform");
    }
}

void Application::pushNotification(const std::string &message, float durationSec)
{
    m_app_state_.statusNotification = message;
    m_app_state_.statusNotificationTimer = durationSec;
}

glm::vec3 Application::computeSpawnPosition() const
{
    if (!m_app_state_.currentScene || m_app_state_.currentScene->GetEntities().empty()) {
        return glm::vec3(0.0f);
    }
    const size_t idx = m_app_state_.currentScene->GetEntities().size();
    return glm::vec3(static_cast<float>(idx % 4) * 2.5f, 0.0f,
                     static_cast<float>(idx / 4) * 2.5f);
}

bool Application::isPointInsideViewport(double x, double y) const
{
    if (!m_imgui_layer_) {
        return true;
    }
    const auto &vp = m_app_state_.viewportRect;
    return x >= vp.x && x <= (vp.x + vp.width) && y >= vp.y && y <= (vp.y + vp.height);
}

void Application::framebufferSizeCallback(GLFWwindow * /*window*/, int width, int height)
{
    if (s_instance_ && s_instance_->m_renderer_ && width > 0 && height > 0) {
        s_instance_->m_renderer_->SetViewport(0, 0, static_cast<uint32_t>(width),
                                              static_cast<uint32_t>(height));
        s_instance_->m_app_state_.screenWidth = width;
        s_instance_->m_app_state_.screenHeight = height;
        if (s_instance_->m_blender_ui_) {
            s_instance_->m_blender_ui_->SetViewportSize(width, height);
        }
    }
}

void Application::mouseButtonCallback(GLFWwindow *window, int button, int action, int mods)
{
    if (!s_instance_) {
        return;
    }

    double curX = 0.0;
    double curY = 0.0;
    glfwGetCursorPos(window, &curX, &curY);

    if (action == GLFW_PRESS) {
        if (s_instance_->m_imgui_layer_ &&
            (!s_instance_->isPointInsideViewport(curX, curY) ||
             s_instance_->m_imgui_layer_->IsGizmoHovered() ||
             s_instance_->m_imgui_layer_->IsGizmoUsing())) {
            return;
        }

        s_instance_->m_press_mouse_x_ = curX;
        s_instance_->m_press_mouse_y_ = curY;
        s_instance_->m_last_mouse_x_ = curX;
        s_instance_->m_last_mouse_y_ = curY;

        if (button == GLFW_MOUSE_BUTTON_MIDDLE) {
            s_instance_->m_drag_mode_ =
                (mods & GLFW_MOD_SHIFT) ? CameraDragMode::Pan : CameraDragMode::Orbit;
        }
        else if (button == GLFW_MOUSE_BUTTON_RIGHT) {
            s_instance_->m_drag_mode_ = CameraDragMode::FlyLook;
        }
        else if (button == GLFW_MOUSE_BUTTON_LEFT) {
            if (mods & GLFW_MOD_ALT) {
                s_instance_->m_drag_mode_ = CameraDragMode::Orbit;
            }
            else {
                s_instance_->m_left_click_candidate_ = true;
                s_instance_->m_drag_mode_ = CameraDragMode::Orbit;
            }
        }
    }
    else if (action == GLFW_RELEASE) {
        if (button == GLFW_MOUSE_BUTTON_LEFT && s_instance_->m_left_click_candidate_) {
            const double dx = curX - s_instance_->m_press_mouse_x_;
            const double dy = curY - s_instance_->m_press_mouse_y_;
            if (std::hypot(dx, dy) < 5.0 &&
                (!s_instance_->m_imgui_layer_ || !s_instance_->m_imgui_layer_->IsGizmoUsing())) {
                const auto &vp = s_instance_->m_app_state_.viewportRect;
                const int localX = static_cast<int>(curX - vp.x);
                const int localY = static_cast<int>(curY - vp.y);
                const int vpW = static_cast<int>(vp.width);
                const int vpH = static_cast<int>(vp.height);

                const PickResult hit = s_instance_->m_renderer_->PickMesh(
                    s_instance_->m_app_state_.currentScene, s_instance_->m_app_state_.camera,
                    localX, localY, vpW, vpH);

                if (s_instance_->m_app_state_.selectedEntity) {
                    s_instance_->m_app_state_.selectedEntity->SetSelected(false);
                }

                if (hit.IsHit()) {
                    s_instance_->m_app_state_.selectedEntity = hit.entity;
                    s_instance_->m_app_state_.selectedMesh = hit.mesh;
                    hit.entity->SetSelected(true);
                }
                else {
                    s_instance_->m_app_state_.selectedEntity = nullptr;
                    s_instance_->m_app_state_.selectedMesh = nullptr;
                }
            }
            s_instance_->m_left_click_candidate_ = false;
        }

        s_instance_->m_drag_mode_ = CameraDragMode::None;
    }
}

void Application::cursorPosCallback(GLFWwindow * /*window*/, double xpos, double ypos)
{
    if (!s_instance_ || s_instance_->m_drag_mode_ == CameraDragMode::None ||
        !s_instance_->m_app_state_.camera) {
        return;
    }

    if (s_instance_->m_imgui_layer_ && s_instance_->m_imgui_layer_->IsGizmoUsing()) {
        s_instance_->m_drag_mode_ = CameraDragMode::None;
        return;
    }

    const float dx = static_cast<float>(xpos - s_instance_->m_last_mouse_x_);
    const float dy = static_cast<float>(ypos - s_instance_->m_last_mouse_y_);
    s_instance_->m_last_mouse_x_ = xpos;
    s_instance_->m_last_mouse_y_ = ypos;

    switch (s_instance_->m_drag_mode_) {
        case CameraDragMode::Orbit:
            s_instance_->m_app_state_.camera->Orbit(dx, dy);
            break;
        case CameraDragMode::Pan:
            s_instance_->m_app_state_.camera->Pan(dx, dy);
            break;
        case CameraDragMode::FlyLook:
            s_instance_->m_app_state_.camera->ProcessMouseMovement(dx, -dy);
            break;
        case CameraDragMode::None:
            break;
    }
}

void Application::scrollCallback(GLFWwindow *window, double /*xoffset*/, double yoffset)
{
    if (!s_instance_ || !s_instance_->m_app_state_.camera) {
        return;
    }

    double curX = 0.0;
    double curY = 0.0;
    glfwGetCursorPos(window, &curX, &curY);
    if (!s_instance_->isPointInsideViewport(curX, curY)) {
        return;
    }

    s_instance_->m_app_state_.camera->Dolly(static_cast<float>(yoffset));
}

void Application::keyCallback(GLFWwindow *window, int key, int /*scancode*/, int action, int mods)
{
    if (!s_instance_ || action != GLFW_PRESS) {
        return;
    }

    if (s_instance_->m_imgui_layer_ && ImGui::GetIO().WantTextInput) {
        return;
    }

    if (key == GLFW_KEY_ESCAPE) {
        glfwSetWindowShouldClose(window, GLFW_TRUE);
        return;
    }

    if (key == GLFW_KEY_O && (mods & GLFW_MOD_CONTROL)) {
        s_instance_->m_app_state_.showModelLoader = true;
    }
    else if (key == GLFW_KEY_S && (mods & GLFW_MOD_CONTROL)) {
        s_instance_->saveScreenshot("renders/viewport_capture.png");
    }
    else if (key == GLFW_KEY_Z && (mods & GLFW_MOD_CONTROL)) {
        s_instance_->undoTransform();
    }
    else if (key == GLFW_KEY_Y && (mods & GLFW_MOD_CONTROL)) {
        s_instance_->redoTransform();
    }
    else if (key == GLFW_KEY_F) {
        s_instance_->focusCameraOnSelection();
    }
    else if (key == GLFW_KEY_G && !(mods & GLFW_MOD_CONTROL)) {
        s_instance_->m_app_state_.renderSettings.gizmoMode = GizmoMode::Translate;
    }
    else if (key == GLFW_KEY_R && !(mods & GLFW_MOD_CONTROL)) {
        s_instance_->m_app_state_.renderSettings.gizmoMode = GizmoMode::Rotate;
    }
    else if (key == GLFW_KEY_S && !(mods & GLFW_MOD_CONTROL) &&
             s_instance_->m_drag_mode_ == CameraDragMode::None &&
             !s_instance_->m_app_state_.viewportRect.isHovered) {
        s_instance_->m_app_state_.renderSettings.gizmoMode = GizmoMode::Scale;
    }
    else if (key == GLFW_KEY_1 && s_instance_->m_app_state_.camera) {
        s_instance_->m_app_state_.camera->SetViewPreset(CameraViewPreset::Front);
    }
    else if (key == GLFW_KEY_3 && s_instance_->m_app_state_.camera) {
        s_instance_->m_app_state_.camera->SetViewPreset(CameraViewPreset::Right);
    }
    else if (key == GLFW_KEY_7 && s_instance_->m_app_state_.camera) {
        s_instance_->m_app_state_.camera->SetViewPreset(CameraViewPreset::Top);
    }
    else if (key == GLFW_KEY_DELETE && s_instance_->m_app_state_.selectedEntity) {
        s_instance_->m_app_state_.currentScene->RemoveEntity(s_instance_->m_app_state_.selectedEntity);
        s_instance_->m_app_state_.selectedEntity = nullptr;
        s_instance_->m_app_state_.selectedMesh = nullptr;
    }
}

void Application::dropCallback(GLFWwindow * /*window*/, int count, const char **paths)
{
    if (!s_instance_ || count <= 0 || !paths) {
        return;
    }

    for (int i = 0; i < count; ++i) {
        const std::string filePath(paths[i]);
        const std::string ext = toLowerCopy(std::filesystem::path(filePath).extension().string());
        if (ext == ".hdr") {
            s_instance_->loadHdriAsync(filePath);
        }
        else if (ext == ".glb" || ext == ".gltf" || ext == ".fbx" || ext == ".obj" ||
                 ext == ".dae" || ext == ".stl") {
            s_instance_->loadModelAsync(filePath, false);
        }
    }
}

} // namespace Metaphysics
