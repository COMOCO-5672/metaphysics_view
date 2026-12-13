#include "ImGuiLayer.h"

#include "../../core/texture/Texture.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <imgui_internal.h>

#ifdef TARGET_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commdlg.h>
#include <d3d11.h>
#include <imgui_impl_dx11.h>
#endif

#include <GLFW/glfw3.h>

namespace Metaphysics
{

namespace
{

bool containsCaseInsensitive(const std::string &haystack, const char *needle)
{
    if (!needle || needle[0] == '\0') {
        return true;
    }
    std::string h = haystack;
    std::string n(needle);
    std::transform(h.begin(), h.end(), h.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return h.find(n) != std::string::npos;
}

bool drawVec3Control(const char *label, glm::vec3 &values, float resetValue, float dragSpeed)
{
    bool changed = false;
    ImGui::PushID(label);

    ImGui::Columns(2, nullptr, false);
    ImGui::SetColumnWidth(0, 76.0f);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::NextColumn();

    const float lineHeight = ImGui::GetFontSize() + ImGui::GetStyle().FramePadding.y * 2.0f;
    const ImVec2 btnSize(19.0f, lineHeight);
    const float avail = std::max(ImGui::GetContentRegionAvail().x - btnSize.x * 3.0f - 18.0f, 60.0f);
    const float itemW = avail / 3.0f;

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2.0f, 3.0f));

    auto drawAxis = [&](const char *axisLabel, const char *dragId, float &val,
                        const ImVec4 &col, const ImVec4 &hov)
    {
        ImGui::PushStyleColor(ImGuiCol_Button, col);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, hov);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, col);
        if (ImGui::Button(axisLabel, btnSize)) {
            val = resetValue;
            changed = true;
        }
        ImGui::PopStyleColor(3);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(itemW);
        if (ImGui::DragFloat(dragId, &val, dragSpeed, 0.0f, 0.0f, "%.2f")) {
            changed = true;
        }
    };

    drawAxis("X", "##X", values.x, ImVec4(0.68f, 0.22f, 0.22f, 1.0f), ImVec4(0.82f, 0.28f, 0.28f, 1.0f));
    ImGui::SameLine();
    drawAxis("Y", "##Y", values.y, ImVec4(0.22f, 0.56f, 0.28f, 1.0f), ImVec4(0.28f, 0.70f, 0.35f, 1.0f));
    ImGui::SameLine();
    drawAxis("Z", "##Z", values.z, ImVec4(0.22f, 0.42f, 0.76f, 1.0f), ImVec4(0.30f, 0.54f, 0.90f, 1.0f));

    ImGui::PopStyleVar();
    ImGui::Columns(1);
    ImGui::PopID();
    return changed;
}

#ifdef TARGET_WINDOWS
bool openFileDialog(char *outPath,
                    size_t outPathSize,
                    const char *filter,
                    const char *title)
{
    OPENFILENAMEA ofn {};
    char szFile[512] = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = GetActiveWindow();
    ofn.lpstrFile = szFile;
    ofn.nMaxFile = sizeof(szFile);
    ofn.lpstrFilter = filter;
    ofn.nFilterIndex = 1;
    ofn.lpstrTitle = title;
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;

    if (GetOpenFileNameA(&ofn) == TRUE) {
        strncpy_s(outPath, outPathSize, szFile, outPathSize - 1);
        return true;
    }
    return false;
}

bool saveFileDialog(char *outPath,
                    size_t outPathSize,
                    const char *filter,
                    const char *defaultExt,
                    const char *defaultName,
                    const char *title)
{
    OPENFILENAMEA ofn {};
    char szFile[512] = {};
    strncpy_s(szFile, defaultName, sizeof(szFile) - 1);
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = GetActiveWindow();
    ofn.lpstrFile = szFile;
    ofn.nMaxFile = sizeof(szFile);
    ofn.lpstrFilter = filter;
    ofn.lpstrDefExt = defaultExt;
    ofn.nFilterIndex = 1;
    ofn.lpstrTitle = title;
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;

    if (GetSaveFileNameA(&ofn) == TRUE) {
        strncpy_s(outPath, outPathSize, szFile, outPathSize - 1);
        return true;
    }
    return false;
}

bool savePngDialog(char *outPath, size_t outPathSize)
{
    return saveFileDialog(outPath, outPathSize,
                          "PNG Image (*.png)\0*.png\0All Files (*.*)\0*.*\0",
                          "png", "render_output.png", "Save Viewport Render");
}
#endif

} // namespace

ImGuiLayer::ImGuiLayer()
{
    std::memset(m_model_path_buffer_, 0, sizeof(m_model_path_buffer_));
    std::memset(m_outliner_filter_, 0, sizeof(m_outliner_filter_));
}

ImGuiLayer::~ImGuiLayer() = default;

bool ImGuiLayer::Init(const ImGuiInitInfo &initInfo)
{
    m_renderer_api_ = initInfo.rendererAPI;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr; // Managed deterministic Blender-style studio layout

    loadCrispFonts();
    applyBlenderStyle();

    GLFWwindow *window = static_cast<GLFWwindow *>(initInfo.window);
    if (!window) {
        return false;
    }

    if (m_renderer_api_ == RendererAPIType::OpenGL) {
        if (!ImGui_ImplGlfw_InitForOpenGL(window, true)) {
            return false;
        }
        return ImGui_ImplOpenGL3_Init("#version 330");
    }

#ifdef TARGET_WINDOWS
    if (m_renderer_api_ == RendererAPIType::DirectX11) {
        if (!ImGui_ImplGlfw_InitForOther(window, true)) {
            return false;
        }
        return ImGui_ImplDX11_Init(static_cast<ID3D11Device *>(initInfo.device),
                                   static_cast<ID3D11DeviceContext *>(initInfo.deviceContext));
    }
#endif

    return false;
}

void ImGuiLayer::Shutdown()
{
#ifdef TARGET_WINDOWS
    if (m_renderer_api_ == RendererAPIType::DirectX11) {
        ImGui_ImplDX11_Shutdown();
    }
#endif

    if (m_renderer_api_ == RendererAPIType::OpenGL) {
        ImGui_ImplOpenGL3_Shutdown();
    }

    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
}

void ImGuiLayer::BeginFrame()
{
#ifdef TARGET_WINDOWS
    if (m_renderer_api_ == RendererAPIType::DirectX11) {
        ImGui_ImplDX11_NewFrame();
    }
#endif

    if (m_renderer_api_ == RendererAPIType::OpenGL) {
        ImGui_ImplOpenGL3_NewFrame();
    }

    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
}

void ImGuiLayer::EndFrame()
{
    ImGui::Render();

#ifdef TARGET_WINDOWS
    if (m_renderer_api_ == RendererAPIType::DirectX11) {
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        return;
    }
#endif

    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

void ImGuiLayer::loadCrispFonts()
{
    ImGuiIO &io = ImGui::GetIO();
    namespace fs = std::filesystem;

    const char *candidates[] = {
        "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/arial.ttf"
    };

    for (const char *fontPath : candidates) {
        if (fs::exists(fontPath)) {
            ImFontConfig cfg;
            cfg.OversampleH = 3;
            cfg.OversampleV = 2;
            cfg.PixelSnapH = true;
            if (io.Fonts->AddFontFromFileTTF(fontPath, 15.5f, &cfg)) {
                return;
            }
        }
    }

    io.Fonts->AddFontDefault();
}

void ImGuiLayer::applyBlenderStyle()
{
    ImGuiStyle &style = ImGui::GetStyle();
    style.WindowRounding = 0.0f;
    style.ChildRounding = 3.0f;
    style.FrameRounding = 3.0f;
    style.PopupRounding = 4.0f;
    style.GrabRounding = 2.0f;
    style.TabRounding = 3.0f;
    style.ScrollbarRounding = 4.0f;

    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.ScrollbarSize = 11.0f;
    style.GrabMinSize = 10.0f;

    style.WindowPadding = ImVec2(8.0f, 7.0f);
    style.FramePadding = ImVec2(6.0f, 4.0f);
    style.ItemSpacing = ImVec2(6.0f, 5.0f);
    style.ItemInnerSpacing = ImVec2(5.0f, 4.0f);

    ImVec4 *c = style.Colors;
    c[ImGuiCol_Text] = ImVec4(0.89f, 0.90f, 0.92f, 1.00f);
    c[ImGuiCol_TextDisabled] = ImVec4(0.50f, 0.53f, 0.58f, 1.00f);
    c[ImGuiCol_WindowBg] = ImVec4(0.118f, 0.125f, 0.137f, 1.00f);
    c[ImGuiCol_ChildBg] = ImVec4(0.102f, 0.108f, 0.120f, 1.00f);
    c[ImGuiCol_PopupBg] = ImVec4(0.114f, 0.122f, 0.135f, 0.98f);
    c[ImGuiCol_Border] = ImVec4(0.200f, 0.215f, 0.240f, 1.00f);
    c[ImGuiCol_MenuBarBg] = ImVec4(0.094f, 0.100f, 0.112f, 1.00f);

    c[ImGuiCol_TitleBg] = ImVec4(0.125f, 0.133f, 0.149f, 1.00f);
    c[ImGuiCol_TitleBgActive] = ImVec4(0.149f, 0.161f, 0.180f, 1.00f);

    c[ImGuiCol_FrameBg] = ImVec4(0.173f, 0.184f, 0.204f, 1.00f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.220f, 0.239f, 0.267f, 1.00f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.255f, 0.282f, 0.322f, 1.00f);

    c[ImGuiCol_Button] = ImVec4(0.200f, 0.218f, 0.248f, 1.00f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.268f, 0.302f, 0.355f, 1.00f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.278f, 0.447f, 0.702f, 1.00f);

    c[ImGuiCol_Header] = ImVec4(0.188f, 0.204f, 0.231f, 1.00f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.243f, 0.275f, 0.325f, 1.00f);
    c[ImGuiCol_HeaderActive] = ImVec4(0.278f, 0.447f, 0.702f, 1.00f);

    c[ImGuiCol_Tab] = ImVec4(0.145f, 0.155f, 0.175f, 1.00f);
    c[ImGuiCol_TabHovered] = ImVec4(0.255f, 0.365f, 0.545f, 1.00f);
    c[ImGuiCol_TabActive] = ImVec4(0.278f, 0.447f, 0.702f, 1.00f);
    c[ImGuiCol_TabUnfocused] = ImVec4(0.135f, 0.145f, 0.162f, 1.00f);
    c[ImGuiCol_TabUnfocusedActive] = ImVec4(0.210f, 0.255f, 0.335f, 1.00f);

    c[ImGuiCol_CheckMark] = ImVec4(0.380f, 0.620f, 0.980f, 1.00f);
    c[ImGuiCol_SliderGrab] = ImVec4(0.340f, 0.545f, 0.855f, 1.00f);
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.450f, 0.660f, 1.000f, 1.00f);
    c[ImGuiCol_Separator] = ImVec4(0.220f, 0.235f, 0.260f, 1.00f);
    c[ImGuiCol_PlotHistogram] = ImVec4(0.310f, 0.550f, 0.900f, 1.00f);
}

void ImGuiLayer::RenderUI(AppState &state)
{
    const ImGuiIO &io = ImGui::GetIO();
    const float displayW = std::max(io.DisplaySize.x, 320.0f);
    const float displayH = std::max(io.DisplaySize.y, 240.0f);

    constexpr float kMenuHeight = 28.0f;
    constexpr float kStatusHeight = 26.0f;
    const float bodyY = kMenuHeight;
    const float bodyH = std::max(displayH - kMenuHeight - kStatusHeight, 120.0f);

    renderTopMenuBar(state);

    const float leftW = state.showSceneHierarchy
                            ? std::clamp(m_left_panel_width_, 180.0f, displayW * 0.35f)
                            : 0.0f;
    const float rightW = state.showProperties
                             ? std::clamp(m_right_panel_width_, 240.0f, displayW * 0.40f)
                             : 0.0f;
    const float centerW = std::max(displayW - leftW - rightW, 180.0f);

    if (state.showSceneHierarchy) {
        renderOutlinerPanel(state, 0.0f, bodyY, leftW, bodyH);
    }

    renderViewportPanel(state, leftW, bodyY, centerW, bodyH);

    if (state.showProperties) {
        renderInspectorPanel(state, leftW + centerW, bodyY, rightW, bodyH);
    }

    // Invisible vertical splitter drag zones for resizing sidebars
    auto handleSplitter = [&](const char *id, float splitX, float &targetW, float sign)
    {
        ImGui::SetNextWindowPos(ImVec2(splitX - 3.0f, bodyY));
        ImGui::SetNextWindowSize(ImVec2(6.0f, bodyH));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
        ImGui::Begin(id, nullptr,
                     ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                         ImGuiWindowFlags_NoSavedSettings);
        ImGui::InvisibleButton("##split_btn", ImVec2(6.0f, bodyH));
        if (ImGui::IsItemHovered() || ImGui::IsItemActive()) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        }
        if (ImGui::IsItemActive()) {
            targetW += ImGui::GetIO().MouseDelta.x * sign;
        }
        ImGui::End();
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar();
    };

    if (state.showSceneHierarchy) {
        handleSplitter("##LeftSplitter", leftW, m_left_panel_width_, 1.0f);
    }
    if (state.showProperties) {
        handleSplitter("##RightSplitter", leftW + centerW, m_right_panel_width_, -1.0f);
    }

    renderStatusBar(state, bodyY + bodyH, displayW, kStatusHeight);

    if (state.showModelLoader) {
        renderModelLoaderModal(state);
    }
    if (state.showDemoWindow) {
        ImGui::ShowDemoWindow(&state.showDemoWindow);
    }
}

void ImGuiLayer::renderTopMenuBar(AppState &state)
{
    if (!ImGui::BeginMainMenuBar()) {
        return;
    }

    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("Import 3D Model...", "Ctrl+O")) {
            state.showModelLoader = true;
        }
        if (ImGui::MenuItem("Load HDRI Environment (.hdr)...")) {
#ifdef TARGET_WINDOWS
            char path[512] = {};
            if (openFileDialog(path, sizeof(path),
                               "HDR Environment (*.hdr)\0*.hdr\0All Files (*.*)\0*.*\0",
                               "Select HDRI Environment Map") &&
                m_on_hdri_load_) {
                m_on_hdri_load_(path);
            }
#endif
        }
        if (ImGui::MenuItem("Save Viewport Render (.png)...", "Ctrl+S")) {
#ifdef TARGET_WINDOWS
            char path[512] = {};
            if (savePngDialog(path, sizeof(path)) && m_on_screenshot_) {
                m_on_screenshot_(path);
            }
#endif
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Open Studio Scene (.mscene)...")) {
#ifdef TARGET_WINDOWS
            char path[512] = {};
            if (openFileDialog(path, sizeof(path),
                               "Metaphysics Scene (*.mscene)\0*.mscene\0All Files (*.*)\0*.*\0",
                               "Open Studio Scene") &&
                m_on_load_scene_) {
                m_on_load_scene_(path);
            }
#endif
        }
        if (ImGui::MenuItem("Save Studio Scene (.mscene)...")) {
#ifdef TARGET_WINDOWS
            char path[512] = {};
            if (saveFileDialog(path, sizeof(path),
                               "Metaphysics Scene (*.mscene)\0*.mscene\0All Files (*.*)\0*.*\0",
                               "mscene", "studio_scene.mscene", "Save Studio Scene") &&
                m_on_save_scene_) {
                m_on_save_scene_(path);
            }
#endif
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Clear Scene")) {
            if (state.currentScene) {
                state.currentScene->Clear();
                state.selectedEntity = nullptr;
                state.selectedMesh = nullptr;
            }
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Exit", "Alt+F4")) {
            if (m_on_exit_) {
                m_on_exit_();
            }
        }
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Edit")) {
        const bool canUndo = m_transform_history_ && m_transform_history_->CanUndo();
        const bool canRedo = m_transform_history_ && m_transform_history_->CanRedo();
        if (ImGui::MenuItem("Undo Transform", "Ctrl+Z", false, canUndo) && m_on_undo_) {
            m_on_undo_();
        }
        if (ImGui::MenuItem("Redo Transform", "Ctrl+Y", false, canRedo) && m_on_redo_) {
            m_on_redo_();
        }
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Add")) {
        auto addPrimitive = [&](const std::string &name, std::shared_ptr<Model> model)
        {
            if (!state.currentScene || !model) {
                return;
            }
            if (state.selectedEntity) {
                state.selectedEntity->SetSelected(false);
            }
            auto entity = state.currentScene->CreateEntity(name, std::move(model));
            entity->SetSelected(true);
            state.selectedEntity = entity;
            state.selectedMesh = entity->GetModel()->GetMeshes().empty()
                                     ? nullptr
                                     : entity->GetModel()->GetMeshes()[0];
        };

        if (ImGui::MenuItem("PBR Sphere")) {
            addPrimitive("PBR Sphere", Model::CreateSphere(0.85f));
        }
        if (ImGui::MenuItem("Cube")) {
            addPrimitive("Cube", Model::CreateCube(1.2f));
        }
        if (ImGui::MenuItem("Floor Plane")) {
            addPrimitive("Floor Plane", Model::CreatePlane(14.0f, 14.0f));
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Point Light") &&
            state.renderSettings.lights.size() < RenderSettings::kMaxLights) {
            SceneLight l;
            l.name = "Point Light " + std::to_string(state.renderSettings.lights.size() + 1);
            l.type = LightType::Point;
            l.position = glm::vec3(0.0f, 2.5f, 2.0f);
            l.intensity = 15.0f;
            state.renderSettings.lights.push_back(l);
            state.selectedLightIndex = static_cast<int>(state.renderSettings.lights.size()) - 1;
            m_active_inspector_tab_ = 2;
        }
        if (ImGui::MenuItem("Directional Light") &&
            state.renderSettings.lights.size() < RenderSettings::kMaxLights) {
            SceneLight l;
            l.name = "Directional Light " + std::to_string(state.renderSettings.lights.size() + 1);
            l.type = LightType::Directional;
            l.intensity = 2.5f;
            state.renderSettings.lights.push_back(l);
            state.selectedLightIndex = static_cast<int>(state.renderSettings.lights.size()) - 1;
            m_active_inspector_tab_ = 2;
        }
        if (ImGui::MenuItem("Spot Light") &&
            state.renderSettings.lights.size() < RenderSettings::kMaxLights) {
            SceneLight l;
            l.name = "Spot Light " + std::to_string(state.renderSettings.lights.size() + 1);
            l.type = LightType::Spot;
            l.position = glm::vec3(0.0f, 3.5f, 2.5f);
            l.direction = glm::normalize(glm::vec3(0.0f, -1.0f, -0.5f));
            l.intensity = 24.0f;
            state.renderSettings.lights.push_back(l);
            state.selectedLightIndex = static_cast<int>(state.renderSettings.lights.size()) - 1;
            m_active_inspector_tab_ = 2;
        }
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("View")) {
        if (ImGui::MenuItem("Focus Selected", "F") && m_on_focus_selection_) {
            m_on_focus_selection_();
        }
        if (ImGui::BeginMenu("Camera Presets") && state.camera) {
            if (ImGui::MenuItem("Front (1)")) state.camera->SetViewPreset(CameraViewPreset::Front);
            if (ImGui::MenuItem("Back")) state.camera->SetViewPreset(CameraViewPreset::Back);
            if (ImGui::MenuItem("Right (3)")) state.camera->SetViewPreset(CameraViewPreset::Right);
            if (ImGui::MenuItem("Left")) state.camera->SetViewPreset(CameraViewPreset::Left);
            if (ImGui::MenuItem("Top (7)")) state.camera->SetViewPreset(CameraViewPreset::Top);
            if (ImGui::MenuItem("3/4 Perspective")) state.camera->SetViewPreset(CameraViewPreset::ThreeQuarter);
            ImGui::EndMenu();
        }
        ImGui::Separator();
        ImGui::MenuItem("Outliner Panel", nullptr, &state.showSceneHierarchy);
        ImGui::MenuItem("Inspector Panel", nullptr, &state.showProperties);
        ImGui::Separator();
        ImGui::MenuItem("Show Grid", nullptr, &state.renderSettings.showGrid);
        ImGui::MenuItem("Show Bounding Boxes", nullptr, &state.renderSettings.showBoundingBox);
        ImGui::MenuItem("Show Light Gizmos", nullptr, &state.renderSettings.showLightGizmos);
        ImGui::MenuItem("Show Viewport Stats", nullptr, &state.renderSettings.showViewportStats);
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Presets")) {
        if (ImGui::MenuItem("Cyberpunk Neon Showcase")) {
            state.renderSettings.ApplyLightingPreset(LightingPreset::CyberpunkNeon);
        }
        if (ImGui::MenuItem("3-Point Studio")) {
            state.renderSettings.ApplyLightingPreset(LightingPreset::StudioThreePoint);
        }
        if (ImGui::MenuItem("Daylight Outdoor")) {
            state.renderSettings.ApplyLightingPreset(LightingPreset::DaylightOutdoor);
        }
        if (ImGui::MenuItem("Dramatic Rim")) {
            state.renderSettings.ApplyLightingPreset(LightingPreset::DramaticRim);
        }
        ImGui::EndMenu();
    }

    // Right-aligned quick Shading pills + FPS readout
    const float rightControlsWidth = 370.0f;
    const float availX = ImGui::GetContentRegionAvail().x;
    if (availX > rightControlsWidth) {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (availX - rightControlsWidth));
    }

    auto shadingPill = [&](const char *label, ShadingMode mode, RenderMode rMode)
    {
        const bool active = (state.renderSettings.renderMode == rMode) &&
                            (rMode == RenderMode::Wireframe || state.renderSettings.shadingMode == mode);
        if (active) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.278f, 0.447f, 0.702f, 1.0f));
        }
        if (ImGui::SmallButton(label)) {
            state.renderSettings.renderMode = rMode;
            if (rMode != RenderMode::Wireframe) {
                state.renderSettings.shadingMode = mode;
            }
        }
        if (active) {
            ImGui::PopStyleColor();
        }
        ImGui::SameLine(0.0f, 3.0f);
    };

    shadingPill("PBR", ShadingMode::PBR, RenderMode::Solid);
    shadingPill("Phong", ShadingMode::BlinnPhong, RenderMode::Solid);
    shadingPill("Unlit", ShadingMode::Unlit, RenderMode::Solid);
    shadingPill("Normal", ShadingMode::Normals, RenderMode::Solid);
    shadingPill("Wire", ShadingMode::PBR, RenderMode::Wireframe);

    ImGui::SameLine(0.0f, 10.0f);
    ImGui::TextColored(ImVec4(0.55f, 0.85f, 0.62f, 1.0f), "%.0f FPS", state.renderStats.fps);

    ImGui::EndMainMenuBar();
}

void ImGuiLayer::renderOutlinerPanel(AppState &state, float x, float y, float width, float height)
{
    ImGui::SetNextWindowPos(ImVec2(x, y));
    ImGui::SetNextWindowSize(ImVec2(width, height));

    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                                   ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoBringToFrontOnFocus;
    ImGui::Begin("Scene Outliner", nullptr, flags);

    // Quick toolbar row
    if (ImGui::Button("+ Model")) {
        state.showModelLoader = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("+ Sphere") && state.currentScene) {
        auto e = state.currentScene->CreateEntity("PBR Sphere", Model::CreateSphere(0.85f));
        if (state.selectedEntity) state.selectedEntity->SetSelected(false);
        e->SetSelected(true);
        state.selectedEntity = e;
        state.selectedMesh = e->GetModel()->GetMeshes()[0];
    }
    ImGui::SameLine();
    if (ImGui::Button("Focus") && m_on_focus_selection_) {
        m_on_focus_selection_();
    }

    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##OutlinerSearch", "Filter scene objects...", m_outliner_filter_,
                             sizeof(m_outliner_filter_));
    ImGui::Separator();

    // Entities tree
    if (ImGui::CollapsingHeader("Entities", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (!state.currentScene || state.currentScene->GetEntities().empty()) {
            ImGui::TextDisabled("  (Scene is empty - drop a .glb/.obj here)");
        }
        else {
            std::shared_ptr<Entity> pendingDelete;
            std::shared_ptr<Entity> pendingDuplicate;

            for (const auto &entity : state.currentScene->GetEntities()) {
                if (!entity || !containsCaseInsensitive(entity->GetName(), m_outliner_filter_)) {
                    continue;
                }

                ImGui::PushID(static_cast<int>(entity->GetID()));

                bool visible = entity->IsVisible();
                if (ImGui::Checkbox("##vis", &visible)) {
                    entity->SetVisible(visible);
                }
                ImGui::SameLine();

                const bool isSelected =
                    (state.selectedEntity && state.selectedEntity->GetID() == entity->GetID());
                const auto model = entity->GetModel();
                const bool hasMeshes = model && model->GetMeshes().size() > 1;

                ImGuiTreeNodeFlags nodeFlags =
                    ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
                if (isSelected) {
                    nodeFlags |= ImGuiTreeNodeFlags_Selected;
                }
                if (!hasMeshes) {
                    nodeFlags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
                }

                const bool open = ImGui::TreeNodeEx(entity->GetName().c_str(), nodeFlags);

                if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) {
                    if (state.selectedEntity) state.selectedEntity->SetSelected(false);
                    state.selectedEntity = entity;
                    entity->SetSelected(true);
                    if (model && !model->GetMeshes().empty()) {
                        state.selectedMesh = model->GetMeshes()[0];
                    }
                    else {
                        state.selectedMesh = nullptr;
                    }
                }

                if (ImGui::BeginPopupContextItem()) {
                    if (ImGui::MenuItem("Focus Camera (F)") && m_on_focus_selection_) {
                        if (state.selectedEntity) state.selectedEntity->SetSelected(false);
                        state.selectedEntity = entity;
                        entity->SetSelected(true);
                        m_on_focus_selection_();
                    }
                    if (ImGui::MenuItem("Duplicate")) {
                        pendingDuplicate = entity;
                    }
                    if (ImGui::MenuItem("Reset Transform")) {
                        entity->ResetTransform();
                    }
                    ImGui::Separator();
                    if (ImGui::MenuItem("Delete")) {
                        pendingDelete = entity;
                    }
                    ImGui::EndPopup();
                }

                if (hasMeshes && open) {
                    int mIdx = 0;
                    for (const auto &mesh : model->GetMeshes()) {
                        ImGui::PushID(mIdx);
                        const bool meshSelected = (state.selectedMesh == mesh);
                        ImGuiTreeNodeFlags mFlags = ImGuiTreeNodeFlags_Leaf |
                                                    ImGuiTreeNodeFlags_NoTreePushOnOpen |
                                                    ImGuiTreeNodeFlags_SpanAvailWidth;
                        if (meshSelected) {
                            mFlags |= ImGuiTreeNodeFlags_Selected;
                        }
                        ImGui::TreeNodeEx(mesh->name.c_str(), mFlags);
                        if (ImGui::IsItemClicked()) {
                            if (state.selectedEntity) state.selectedEntity->SetSelected(false);
                            state.selectedEntity = entity;
                            entity->SetSelected(true);
                            state.selectedMesh = mesh;
                            m_active_inspector_tab_ = 1; // Switch to Material tab
                        }
                        ImGui::PopID();
                        ++mIdx;
                    }
                    ImGui::TreePop();
                }

                ImGui::PopID();
            }

            if (pendingDuplicate) {
                auto copy = state.currentScene->DuplicateEntity(pendingDuplicate);
                if (copy) {
                    if (state.selectedEntity) state.selectedEntity->SetSelected(false);
                    state.selectedEntity = copy;
                    copy->SetSelected(true);
                }
            }
            if (pendingDelete) {
                if (state.selectedEntity == pendingDelete) {
                    state.selectedEntity = nullptr;
                    state.selectedMesh = nullptr;
                }
                state.currentScene->RemoveEntity(pendingDelete);
            }
        }
    }

    ImGui::Spacing();
    if (ImGui::CollapsingHeader("Lights", ImGuiTreeNodeFlags_DefaultOpen)) {
        auto &lights = state.renderSettings.lights;
        for (size_t i = 0; i < lights.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            ImGui::Checkbox("##len", &lights[i].enabled);
            ImGui::SameLine();
            ImGui::ColorButton("##lcol",
                               ImVec4(lights[i].color.r, lights[i].color.g, lights[i].color.b, 1.0f),
                               ImGuiColorEditFlags_NoTooltip, ImVec2(12.0f, 12.0f));
            ImGui::SameLine();
            const bool selected = (state.selectedLightIndex == static_cast<int>(i));
            if (ImGui::Selectable(lights[i].name.c_str(), selected)) {
                state.selectedLightIndex = static_cast<int>(i);
                m_active_inspector_tab_ = 2; // Jump to Lighting tab
            }
            ImGui::PopID();
        }
    }

    // Embedded cameras from loaded GLB models
    if (state.selectedEntity && state.selectedEntity->GetModel() &&
        !state.selectedEntity->GetModel()->GetEmbeddedCameras().empty()) {
        ImGui::Spacing();
        if (ImGui::CollapsingHeader("Embedded Cameras", ImGuiTreeNodeFlags_DefaultOpen)) {
            const auto &cams = state.selectedEntity->GetModel()->GetEmbeddedCameras();
            const glm::mat4 entityMat = state.selectedEntity->GetTransform();
            for (const auto &cam : cams) {
                if (ImGui::Selectable(cam.name.c_str()) && state.camera) {
                    const glm::vec3 worldPos = glm::vec3(entityMat * glm::vec4(cam.position, 1.0f));
                    const glm::vec3 worldTarget = glm::vec3(entityMat * glm::vec4(cam.target, 1.0f));
                    state.camera->SetPosition(worldPos);
                    state.camera->LookAt(worldTarget);
                    state.camera->SetZoom(cam.fovDeg);
                }
            }
        }
    }

    ImGui::End();
}

void ImGuiLayer::renderViewportPanel(AppState &state, float x, float y, float width, float height)
{
    ImGui::SetNextWindowPos(ImVec2(x, y));
    ImGui::SetNextWindowSize(ImVec2(width, height));

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                   ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                                   ImGuiWindowFlags_NoBringToFrontOnFocus;
    ImGui::Begin("##3DViewport", nullptr, flags);
    ImGui::PopStyleVar();

    const ImVec2 vpPos = ImGui::GetCursorScreenPos();
    const ImVec2 vpSize = ImGui::GetContentRegionAvail();

    state.viewportRect.x = vpPos.x;
    state.viewportRect.y = vpPos.y;
    state.viewportRect.width = std::max(vpSize.x, 64.0f);
    state.viewportRect.height = std::max(vpSize.y, 64.0f);
    state.viewportRect.isHovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    state.viewportRect.isFocused = ImGui::IsWindowFocused();

    // Render offscreen 3D texture
    if (state.usesOffscreenViewport && state.viewportTextureID != nullptr) {
        const ImVec2 uv0 = (m_renderer_api_ == RendererAPIType::OpenGL) ? ImVec2(0.0f, 1.0f) : ImVec2(0.0f, 0.0f);
        const ImVec2 uv1 = (m_renderer_api_ == RendererAPIType::OpenGL) ? ImVec2(1.0f, 0.0f) : ImVec2(1.0f, 1.0f);
        ImGui::Image(reinterpret_cast<ImTextureID>(state.viewportTextureID), vpSize, uv0, uv1);
    }

    // Interactive 3D Transform Gizmo & Orientation Axis Widget
    if (state.selectedEntity && state.camera) {
        m_transform_gizmo_.Manipulate(state.selectedEntity,
                                      state.camera,
                                      state.renderSettings.gizmoMode,
                                      state.renderSettings.gizmoSpace,
                                      vpPos,
                                      vpSize,
                                      m_transform_history_);
    }
    m_transform_gizmo_.DrawOrientationWidget(state.camera, vpPos, vpSize);

    // Floating translucent top-left gizmo & overlay toolbar
    ImGui::SetCursorScreenPos(ImVec2(vpPos.x + 10.0f, vpPos.y + 10.0f));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.08f, 0.09f, 0.11f, 0.78f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f, 4.0f));
    ImGui::BeginChild("##ViewportToolbar", ImVec2(475.0f, 30.0f), true,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    auto gizmoBtn = [&](const char *label, GizmoMode mode)
    {
        const bool active = (state.renderSettings.gizmoMode == mode);
        if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.278f, 0.447f, 0.702f, 1.0f));
        if (ImGui::SmallButton(label)) {
            state.renderSettings.gizmoMode = mode;
        }
        if (active) ImGui::PopStyleColor();
        ImGui::SameLine(0.0f, 4.0f);
    };

    gizmoBtn("Select", GizmoMode::Select);
    gizmoBtn("Move (G)", GizmoMode::Translate);
    gizmoBtn("Rot (R)", GizmoMode::Rotate);
    gizmoBtn("Scale (S)", GizmoMode::Scale);

    const bool isLocal = (state.renderSettings.gizmoSpace == GizmoSpace::Local);
    if (ImGui::SmallButton(isLocal ? "Local" : "World")) {
        state.renderSettings.gizmoSpace = isLocal ? GizmoSpace::World : GizmoSpace::Local;
    }
    ImGui::SameLine(0.0f, 6.0f);

    if (ImGui::SmallButton(state.renderSettings.showGrid ? "Grid:ON" : "Grid:OFF")) {
        state.renderSettings.showGrid = !state.renderSettings.showGrid;
    }
    ImGui::SameLine(0.0f, 4.0f);
    if (ImGui::SmallButton(state.renderSettings.showSelectionOutline ? "Wire:ON" : "Wire:OFF")) {
        state.renderSettings.showSelectionOutline = !state.renderSettings.showSelectionOutline;
    }
    ImGui::SameLine(0.0f, 4.0f);
    if (state.renderSettings.turntableEnabled) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.278f, 0.447f, 0.702f, 1.0f));
    }
    if (ImGui::SmallButton("Turntable")) {
        state.renderSettings.turntableEnabled = !state.renderSettings.turntableEnabled;
    }
    if (state.renderSettings.turntableEnabled) {
        ImGui::PopStyleColor();
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();

    // Viewport stats HUD (bottom-left corner)
    if (state.renderSettings.showViewportStats) {
        ImGui::SetCursorScreenPos(ImVec2(vpPos.x + 10.0f, vpPos.y + vpSize.y - 76.0f));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.07f, 0.08f, 0.10f, 0.70f));
        ImGui::BeginChild("##ViewportStats", ImVec2(290.0f, 66.0f), false,
                          ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoScrollbar);
        ImGui::Text("%s | %.0fx%.0f | %.1f ms",
                    m_renderer_api_ == RendererAPIType::DirectX11 ? "DirectX 11 PBR" : "OpenGL 3.3 PBR",
                    vpSize.x, vpSize.y, state.renderStats.frameTimeMs);
        ImGui::Text("Tris: %u | Meshes: %u | Lights: %u | Tex: %u",
                    state.renderStats.triangleCount, state.renderStats.meshCount,
                    state.renderStats.activeLights, state.renderStats.gpuTextureCount);
        ImGui::TextDisabled("MMB/Alt+LMB: Orbit | Shift+MMB: Pan | RMB+WASD: Fly");
        ImGui::EndChild();
        ImGui::PopStyleColor();
    }

    // Async background loading progress banner (bottom-center)
    if (state.asyncStatus.isBusy) {
        const float barW = std::min(360.0f, vpSize.x - 40.0f);
        ImGui::SetCursorScreenPos(ImVec2(vpPos.x + (vpSize.x - barW) * 0.5f, vpPos.y + vpSize.y - 62.0f));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.09f, 0.11f, 0.14f, 0.92f));
        ImGui::BeginChild("##AsyncBanner", ImVec2(barW, 48.0f), true, ImGuiWindowFlags_NoScrollbar);
        ImGui::Text("%s", state.asyncStatus.stageText.c_str());
        ImGui::ProgressBar(state.asyncStatus.progress, ImVec2(-1.0f, 14.0f));
        ImGui::EndChild();
        ImGui::PopStyleColor();
    }

    ImGui::End();
}

void ImGuiLayer::renderInspectorPanel(AppState &state, float x, float y, float width, float height)
{
    ImGui::SetNextWindowPos(ImVec2(x, y));
    ImGui::SetNextWindowSize(ImVec2(width, height));

    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                                   ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoBringToFrontOnFocus;
    ImGui::Begin("Inspector", nullptr, flags);

    if (ImGui::BeginTabBar("##InspectorTabs")) {
        const char *tabNames[4] = { "Object", "Material", "Lighting", "Render" };
        for (int i = 0; i < 4; ++i) {
            ImGuiTabItemFlags tabFlags =
                (m_active_inspector_tab_ == i) ? ImGuiTabItemFlags_SetSelected : 0;
            if (ImGui::BeginTabItem(tabNames[i], nullptr, tabFlags)) {
                m_active_inspector_tab_ = -1; // Clear forced tab once applied
                switch (i) {
                    case 0: renderObjectTab(state); break;
                    case 1: renderMaterialTab(state); break;
                    case 2: renderLightingTab(state); break;
                    case 3: renderRenderSettingsTab(state); break;
                }
                ImGui::EndTabItem();
            }
        }
        ImGui::EndTabBar();
    }

    ImGui::End();
}

void ImGuiLayer::renderObjectTab(AppState &state)
{
    if (!state.selectedEntity) {
        ImGui::TextDisabled("No object selected.");
        ImGui::TextWrapped("Click any object in the 3D viewport or Scene Outliner to inspect its transform and geometry.");
        return;
    }

    auto entity = state.selectedEntity;
    char nameBuf[256] = {};
    strncpy_s(nameBuf, entity->GetName().c_str(), sizeof(nameBuf) - 1);
    if (ImGui::InputText("Name", nameBuf, sizeof(nameBuf))) {
        entity->SetName(nameBuf);
    }

    bool visible = entity->IsVisible();
    if (ImGui::Checkbox("Visible", &visible)) {
        entity->SetVisible(visible);
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset Transform")) {
        entity->ResetTransform();
    }
    ImGui::SameLine();
    if (ImGui::Button("Focus") && m_on_focus_selection_) {
        m_on_focus_selection_();
    }

    if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
        glm::vec3 pos = entity->GetPosition();
        glm::vec3 rot = entity->GetRotation();
        glm::vec3 scl = entity->GetScale();

        if (drawVec3Control("Position", pos, 0.0f, 0.05f)) entity->SetPosition(pos);
        if (drawVec3Control("Rotation", rot, 0.0f, 0.5f)) entity->SetRotation(rot);
        if (drawVec3Control("Scale", scl, 1.0f, 0.02f)) {
            scl = glm::max(scl, glm::vec3(0.001f));
            entity->SetScale(scl);
        }
    }

    if (auto model = entity->GetModel()) {
        if (ImGui::CollapsingHeader("Asset Summary", ImGuiTreeNodeFlags_DefaultOpen)) {
            glm::vec3 wMin(0.0f);
            glm::vec3 wMax(0.0f);
            entity->ComputeWorldAABB(wMin, wMax);
            const glm::vec3 dim = wMax - wMin;

            ImGui::Text("Asset: %s", model->GetName().c_str());
            ImGui::TextWrapped("Path: %s", model->GetPath().c_str());
            ImGui::Text("Meshes: %zu", model->GetMeshes().size());
            ImGui::Text("Vertices: %zu", model->GetTotalVertexCount());
            ImGui::Text("Triangles: %zu", model->GetTotalTriangleCount());
            ImGui::Text("Bounds: %.2f x %.2f x %.2f m", dim.x, dim.y, dim.z);
        }
    }
}

void ImGuiLayer::renderMaterialTab(AppState &state)
{
    if (!state.selectedEntity || !state.selectedEntity->GetModel()) {
        ImGui::TextDisabled("Select an entity to edit its PBR materials.");
        return;
    }

    auto model = state.selectedEntity->GetModel();
    const auto &meshes = model->GetMeshes();
    if (meshes.empty()) {
        ImGui::TextDisabled("Model contains no meshes.");
        return;
    }

    if (!state.selectedMesh ||
        std::find(meshes.begin(), meshes.end(), state.selectedMesh) == meshes.end()) {
        state.selectedMesh = meshes[0];
    }

    // Sub-mesh picker combo
    if (ImGui::BeginCombo("Sub-Mesh", state.selectedMesh->name.c_str())) {
        for (size_t i = 0; i < meshes.size(); ++i) {
            const bool isSel = (meshes[i] == state.selectedMesh);
            const std::string label = std::to_string(i) + ": " + meshes[i]->name;
            if (ImGui::Selectable(label.c_str(), isSel)) {
                state.selectedMesh = meshes[i];
            }
            if (isSel) {
                ImGui::SetItemDefaultFocus();
            }
        }
        ImGui::EndCombo();
    }

    auto mat = state.selectedMesh->material;
    if (!mat) {
        ImGui::TextDisabled("No material assigned.");
        return;
    }

    ImGui::TextColored(ImVec4(0.55f, 0.78f, 1.0f, 1.0f), "Material: %s", mat->GetName().c_str());
    ImGui::Separator();

    // Quick PBR Presets
    if (ImGui::CollapsingHeader("Quick PBR Presets")) {
        auto presetBtn = [&](const char *label, MaterialPreset preset, bool sameLine)
        {
            if (ImGui::SmallButton(label)) {
                mat->ApplyPreset(preset);
            }
            if (sameLine) ImGui::SameLine();
        };
        presetBtn("Gold", MaterialPreset::PolishedGold, true);
        presetBtn("Chrome", MaterialPreset::ChromeMetal, true);
        presetBtn("Steel", MaterialPreset::BrushedSteel, true);
        presetBtn("Copper", MaterialPreset::Copper, false);
        presetBtn("Plastic", MaterialPreset::MattePlastic, true);
        presetBtn("Concrete", MaterialPreset::RoughConcrete, true);
        presetBtn("Neon Cyan", MaterialPreset::NeonCyan, true);
        presetBtn("Neon Pink", MaterialPreset::NeonMagenta, false);
    }

    if (ImGui::CollapsingHeader("Surface Properties", ImGuiTreeNodeFlags_DefaultOpen)) {
        glm::vec3 albedo = mat->GetAlbedoColor();
        if (ImGui::ColorEdit3("Albedo", &albedo.x)) {
            mat->SetAlbedoColor(albedo);
        }

        float metallic = mat->GetMetallic();
        if (ImGui::SliderFloat("Metallic", &metallic, 0.0f, 1.0f)) {
            mat->SetMetallic(metallic);
        }

        float roughness = mat->GetRoughness();
        if (ImGui::SliderFloat("Roughness", &roughness, 0.04f, 1.0f)) {
            mat->SetRoughness(roughness);
        }

        float ao = mat->GetAo();
        if (ImGui::SliderFloat("Ambient Occlusion", &ao, 0.0f, 1.0f)) {
            mat->SetAo(ao);
        }

        float normalScale = mat->GetNormalScale();
        if (ImGui::SliderFloat("Normal Strength", &normalScale, 0.0f, 3.0f)) {
            mat->SetNormalScale(normalScale);
        }

        glm::vec3 emissive = mat->GetEmissiveColor();
        if (ImGui::ColorEdit3("Emissive Color", &emissive.x)) {
            mat->SetEmissiveColor(emissive);
        }

        float emissiveStrength = mat->GetEmissiveStrength();
        if (ImGui::SliderFloat("Emissive Strength", &emissiveStrength, 0.0f, 15.0f)) {
            mat->SetEmissiveStrength(emissiveStrength);
        }

        float opacity = mat->GetOpacity();
        if (ImGui::SliderFloat("Opacity", &opacity, 0.0f, 1.0f)) {
            mat->SetOpacity(opacity);
        }

        int alphaMode = static_cast<int>(mat->GetAlphaMode());
        const char *alphaItems[] = { "Opaque", "Alpha Mask", "Alpha Blend" };
        if (ImGui::Combo("Alpha Mode", &alphaMode, alphaItems, 3)) {
            mat->SetAlphaMode(static_cast<MaterialAlphaMode>(alphaMode));
        }

        bool doubleSided = mat->IsDoubleSided();
        if (ImGui::Checkbox("Double-Sided", &doubleSided)) {
            mat->SetDoubleSided(doubleSided);
        }
    }

    if (ImGui::CollapsingHeader("Texture Maps", ImGuiTreeNodeFlags_DefaultOpen)) {
        auto texSlotRow = [&](const char *slotLabel,
                              const std::shared_ptr<TextureData> &tex,
                              bool isSrgb,
                              auto setter)
        {
            ImGui::PushID(slotLabel);
            ImGui::Text("%-12s", slotLabel);
            ImGui::SameLine();
            if (tex && tex->IsValid()) {
                ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.55f, 1.0f), "%dx%d", tex->width, tex->height);
            }
            else {
                ImGui::TextDisabled("None");
            }
            ImGui::SameLine();
#ifdef TARGET_WINDOWS
            if (ImGui::SmallButton("Load")) {
                char path[512] = {};
                if (openFileDialog(path, sizeof(path),
                                   "Image Files (*.png;*.jpg;*.jpeg;*.tga;*.bmp)\0*.png;*.jpg;*.jpeg;*.tga;*.bmp\0All Files (*.*)\0*.*\0",
                                   "Select Texture Map")) {
                    if (auto loaded = TextureLoader::LoadFromFile(path, isSrgb, false)) {
                        setter(loaded);
                    }
                }
            }
            if (tex) {
                ImGui::SameLine();
                if (ImGui::SmallButton("X")) {
                    setter(nullptr);
                }
            }
#endif
            ImGui::PopID();
        };

        texSlotRow("Albedo", mat->GetAlbedoMap(), true, [&](auto t) { mat->SetAlbedoMap(t); });
        texSlotRow("Normal", mat->GetNormalMap(), false, [&](auto t) { mat->SetNormalMap(t); });
        texSlotRow("Metal/Rough", mat->GetMetallicRoughnessMap(), false,
                   [&](auto t) { mat->SetMetallicRoughnessMap(t); });
        texSlotRow("AO", mat->GetAoMap(), false, [&](auto t) { mat->SetAoMap(t); });
        texSlotRow("Emissive", mat->GetEmissiveMap(), true, [&](auto t) { mat->SetEmissiveMap(t); });
    }
}

void ImGuiLayer::renderLightingTab(AppState &state)
{
    auto &rs = state.renderSettings;

    if (ImGui::CollapsingHeader("Studio Lighting Presets", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::Button("Cyberpunk Neon")) rs.ApplyLightingPreset(LightingPreset::CyberpunkNeon);
        ImGui::SameLine();
        if (ImGui::Button("3-Point Studio")) rs.ApplyLightingPreset(LightingPreset::StudioThreePoint);
        if (ImGui::Button("Daylight")) rs.ApplyLightingPreset(LightingPreset::DaylightOutdoor);
        ImGui::SameLine();
        if (ImGui::Button("Dramatic Rim")) rs.ApplyLightingPreset(LightingPreset::DramaticRim);
    }

    if (ImGui::CollapsingHeader("Scene Lights", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::SmallButton("+ Point") && rs.lights.size() < RenderSettings::kMaxLights) {
            SceneLight l;
            l.name = "Point " + std::to_string(rs.lights.size() + 1);
            l.type = LightType::Point;
            l.position = glm::vec3(0.0f, 2.2f, 2.0f);
            l.intensity = 12.0f;
            rs.lights.push_back(l);
            state.selectedLightIndex = static_cast<int>(rs.lights.size()) - 1;
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("+ Dir") && rs.lights.size() < RenderSettings::kMaxLights) {
            SceneLight l;
            l.name = "Directional " + std::to_string(rs.lights.size() + 1);
            l.type = LightType::Directional;
            l.intensity = 2.5f;
            rs.lights.push_back(l);
            state.selectedLightIndex = static_cast<int>(rs.lights.size()) - 1;
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("- Remove") && !rs.lights.empty() &&
            state.selectedLightIndex >= 0 &&
            state.selectedLightIndex < static_cast<int>(rs.lights.size())) {
            rs.lights.erase(rs.lights.begin() + state.selectedLightIndex);
            state.selectedLightIndex = std::max(0, state.selectedLightIndex - 1);
        }

        if (!rs.lights.empty()) {
            state.selectedLightIndex =
                std::clamp(state.selectedLightIndex, 0, static_cast<int>(rs.lights.size()) - 1);
            auto &l = rs.lights[static_cast<size_t>(state.selectedLightIndex)];

            if (ImGui::BeginCombo("Active Light", l.name.c_str())) {
                for (size_t i = 0; i < rs.lights.size(); ++i) {
                    const bool sel = (static_cast<int>(i) == state.selectedLightIndex);
                    if (ImGui::Selectable(rs.lights[i].name.c_str(), sel)) {
                        state.selectedLightIndex = static_cast<int>(i);
                    }
                }
                ImGui::EndCombo();
            }

            auto &activeLight = rs.lights[static_cast<size_t>(state.selectedLightIndex)];
            ImGui::Checkbox("Enabled", &activeLight.enabled);
            if (activeLight.type == LightType::Directional) {
                ImGui::SameLine();
                ImGui::Checkbox("Cast Shadow", &activeLight.castShadow);
            }

            int lType = static_cast<int>(activeLight.type);
            const char *typeItems[] = { "Directional", "Point", "Spot" };
            if (ImGui::Combo("Type", &lType, typeItems, 3)) {
                activeLight.type = static_cast<LightType>(lType);
            }

            ImGui::ColorEdit3("Color", &activeLight.color.x);
            ImGui::SliderFloat("Intensity", &activeLight.intensity, 0.0f, 40.0f);

            if (activeLight.type != LightType::Directional) {
                drawVec3Control("Position", activeLight.position, 0.0f, 0.1f);
                ImGui::SliderFloat("Range", &activeLight.range, 1.0f, 60.0f);
            }
            if (activeLight.type != LightType::Point) {
                if (drawVec3Control("Direction", activeLight.direction, -0.5f, 0.02f)) {
                    if (glm::length(activeLight.direction) > 1e-4f) {
                        activeLight.direction = glm::normalize(activeLight.direction);
                    }
                }
            }
            if (activeLight.type == LightType::Spot) {
                ImGui::SliderFloat("Inner Cone", &activeLight.innerConeDeg, 5.0f, 75.0f);
                ImGui::SliderFloat("Outer Cone", &activeLight.outerConeDeg, activeLight.innerConeDeg, 89.0f);
            }
        }
    }

    if (ImGui::CollapsingHeader("Environment & IBL", ImGuiTreeNodeFlags_DefaultOpen)) {
        auto &env = rs.environment;
        ImGui::Checkbox("Show Skybox", &env.showSkybox);
        int skyMode = static_cast<int>(env.skyboxMode);
        const char *skyItems[] = { "Procedural Night", "Studio Softbox", "HDRI Environment", "Solid Color" };
        if (ImGui::Combo("Sky Mode", &skyMode, skyItems, 4)) {
            env.skyboxMode = static_cast<SkyboxMode>(skyMode);
        }

        if (ImGui::Button("Load HDRI (.hdr)...")) {
#ifdef TARGET_WINDOWS
            char path[512] = {};
            if (openFileDialog(path, sizeof(path),
                               "HDR Image (*.hdr)\0*.hdr\0All Files (*.*)\0*.*\0",
                               "Load HDRI Map") &&
                m_on_hdri_load_) {
                m_on_hdri_load_(path);
            }
#endif
        }
        ImGui::SameLine();
        if (ImGui::Button("Night Street HDRI") && m_on_hdri_load_) {
            m_on_hdri_load_("models/cyberpunk_vending_tifa/cobblestone_street_night_1k.hdr");
        }

        if (!env.hdriPath.empty()) {
            ImGui::TextDisabled("HDRI: %s", std::filesystem::path(env.hdriPath).filename().string().c_str());
        }

        ImGui::SliderFloat("IBL Intensity", &env.iblIntensity, 0.0f, 3.0f);
        ImGui::SliderFloat("Sky Exposure", &env.skyboxExposure, 0.1f, 4.0f);
        ImGui::SliderFloat("Sky Blur", &env.skyboxBlur, 0.0f, 1.0f);
        ImGui::SliderFloat("Sky Rotation", &env.skyboxRotationDeg, -180.0f, 180.0f);

        if (env.skyboxMode == SkyboxMode::ProceduralNight ||
            env.skyboxMode == SkyboxMode::StudioGradient) {
            ImGui::ColorEdit3("Zenith", &env.skyZenithColor.x);
            ImGui::ColorEdit3("Horizon", &env.skyHorizonColor.x);
            ImGui::ColorEdit3("Ground", &env.skyGroundColor.x);
        }
    }
}

void ImGuiLayer::renderRenderSettingsTab(AppState &state)
{
    auto &rs = state.renderSettings;

    if (ImGui::CollapsingHeader("Shading & Geometry", ImGuiTreeNodeFlags_DefaultOpen)) {
        int sMode = static_cast<int>(rs.shadingMode);
        const char *shadingItems[] = { "PBR (Cook-Torrance)", "Blinn-Phong", "Unlit", "World Normals", "AO / Rough / Metal" };
        if (ImGui::Combo("Shading Mode", &sMode, shadingItems, 5)) {
            rs.shadingMode = static_cast<ShadingMode>(sMode);
        }

        int rMode = static_cast<int>(rs.renderMode);
        const char *renderItems[] = { "Solid", "Wireframe", "Solid + Wireframe" };
        if (ImGui::Combo("Polygon Mode", &rMode, renderItems, 3)) {
            rs.renderMode = static_cast<RenderMode>(rMode);
        }

        ImGui::Checkbox("Backface Culling", &rs.backfaceCulling);
        ImGui::Checkbox("Selection Wireframe", &rs.showSelectionOutline);
        ImGui::Checkbox("Bounding Boxes", &rs.showBoundingBox);
        ImGui::Checkbox("Light Gizmos", &rs.showLightGizmos);
        ImGui::ColorEdit3("Wire Color", &rs.wireColor.x);
        ImGui::ColorEdit3("Clear Color", &rs.clearColor.x);
    }

    if (ImGui::CollapsingHeader("Shadows", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Checkbox("Enable Directional Shadows", &rs.shadow.enabled);
        ImGui::SliderFloat("Shadow Strength", &rs.shadow.strength, 0.0f, 1.0f);
        ImGui::SliderFloat("Shadow Softness", &rs.shadow.softness, 0.5f, 3.0f);
        ImGui::SliderFloat("Shadow Bias", &rs.shadow.bias, 0.0002f, 0.01f, "%.4f");
        ImGui::SliderFloat("Shadow Distance", &rs.shadow.shadowDistance, 4.0f, 40.0f);
    }

    if (ImGui::CollapsingHeader("Post-Processing & Bloom", ImGuiTreeNodeFlags_DefaultOpen)) {
        auto &pp = rs.postProcess;
        int tm = static_cast<int>(pp.toneMapMode);
        const char *tmItems[] = { "ACES Filmic", "Reinhard", "Neutral Clamp" };
        if (ImGui::Combo("Tone Mapping", &tm, tmItems, 3)) {
            pp.toneMapMode = static_cast<ToneMapMode>(tm);
        }

        ImGui::SliderFloat("Exposure", &pp.exposure, 0.2f, 4.0f);
        ImGui::SliderFloat("Gamma", &pp.gamma, 1.2f, 3.0f);
        ImGui::Separator();
        ImGui::Checkbox("Enable HDR Bloom", &pp.bloomEnabled);
        if (pp.bloomEnabled) {
            ImGui::SliderFloat("Bloom Threshold", &pp.bloomThreshold, 0.2f, 3.0f);
            ImGui::SliderFloat("Bloom Intensity", &pp.bloomIntensity, 0.0f, 2.0f);
            ImGui::SliderInt("Blur Passes", &pp.bloomBlurPasses, 2, 12);
        }
        ImGui::SliderFloat("Vignette", &pp.vignetteStrength, 0.0f, 1.0f);
    }

    if (ImGui::CollapsingHeader("Viewport Grid & Camera")) {
        ImGui::Checkbox("Show Grid", &rs.showGrid);
        ImGui::SliderFloat("Grid Size", &rs.gridSize, 4.0f, 80.0f);
        ImGui::SliderFloat("Grid Spacing", &rs.gridSpacing, 0.25f, 4.0f);
        ImGui::Checkbox("Axis X", &rs.showAxisX); ImGui::SameLine();
        ImGui::Checkbox("Axis Y", &rs.showAxisY); ImGui::SameLine();
        ImGui::Checkbox("Axis Z", &rs.showAxisZ);

        if (state.camera) {
            float fov = state.camera->GetZoom();
            if (ImGui::SliderFloat("Camera FOV", &fov, 20.0f, 85.0f)) {
                state.camera->SetZoom(fov);
            }
            float speed = state.camera->GetMovementSpeed();
            if (ImGui::SliderFloat("Fly Speed", &speed, 0.5f, 25.0f)) {
                state.camera->SetMovementSpeed(speed);
            }
        }
        ImGui::Checkbox("Turntable Auto-Orbit", &rs.turntableEnabled);
        if (rs.turntableEnabled) {
            ImGui::SliderFloat("Turntable Speed (deg/s)", &rs.turntableSpeedDegPerSec, -90.0f, 90.0f);
        }
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    if (ImGui::Button("Save Viewport Render (.png)", ImVec2(-1.0f, 30.0f))) {
#ifdef TARGET_WINDOWS
        char path[512] = {};
        if (savePngDialog(path, sizeof(path)) && m_on_screenshot_) {
            m_on_screenshot_(path);
        }
#endif
    }
}

void ImGuiLayer::renderModelLoaderModal(AppState &state)
{
    ImGui::SetNextWindowSize(ImVec2(540.0f, 255.0f), ImGuiCond_FirstUseEver);
    ImGui::Begin("Import 3D Model", &state.showModelLoader, ImGuiWindowFlags_NoCollapse);

    ImGui::TextUnformatted("Model file path (or drag & drop any model / .hdr onto the window):");
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 95.0f);
    ImGui::InputText("##ModelPath", m_model_path_buffer_, sizeof(m_model_path_buffer_));
    ImGui::SameLine();

#ifdef TARGET_WINDOWS
    if (ImGui::Button("Browse...", ImVec2(85.0f, 0.0f))) {
        if (openFileDialog(m_model_path_buffer_, sizeof(m_model_path_buffer_),
                           "3D Models (*.glb;*.gltf;*.fbx;*.obj;*.dae;*.stl)\0*.glb;*.gltf;*.fbx;*.obj;*.dae;*.stl\0All Files (*.*)\0*.*\0",
                           "Select 3D Model")) {
            if (m_on_model_load_) {
                m_on_model_load_(std::string(m_model_path_buffer_));
                state.showModelLoader = false;
                std::memset(m_model_path_buffer_, 0, sizeof(m_model_path_buffer_));
            }
        }
    }
#endif

    if (ImGui::Button("Load Path", ImVec2(110.0f, 0.0f)) && m_model_path_buffer_[0] != '\0' &&
        m_on_model_load_) {
        m_on_model_load_(std::string(m_model_path_buffer_));
        state.showModelLoader = false;
    }
    ImGui::SameLine();
    ImGui::TextDisabled("Formats: GLB, GLTF, FBX, OBJ, DAE, STL (Async Multi-Threaded)");

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextUnformatted("Quick Load Showcase Assets:");

    if (ImGui::Button("Cyberpunk Vending Tifa (.glb)", ImVec2(-1.0f, 26.0f)) && m_on_model_load_) {
        m_on_model_load_("models/cyberpunk_vending_tifa/cyberpunk_vending_tifa.glb");
        if (m_on_hdri_load_) {
            m_on_hdri_load_("models/cyberpunk_vending_tifa/cobblestone_street_night_1k.hdr");
        }
        state.renderSettings.ApplyLightingPreset(LightingPreset::CyberpunkNeon);
        state.showModelLoader = false;
    }

    if (ImGui::Button("Cube (models/cube.obj)") && m_on_model_load_) {
        m_on_model_load_("models/cube.obj");
        state.showModelLoader = false;
    }
    ImGui::SameLine();
    if (ImGui::Button("Gundam RX-78 Part (.dae)") && m_on_model_load_) {
        m_on_model_load_("models/gundam_rx78/gundam_rx78_description/meshes/rx78_object_005-lib.dae");
        state.showModelLoader = false;
    }

    ImGui::End();
}

void ImGuiLayer::renderStatusBar(AppState &state, float y, float width, float height)
{
    ImGui::SetNextWindowPos(ImVec2(0.0f, y));
    ImGui::SetNextWindowSize(ImVec2(width, height));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 4.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.088f, 0.094f, 0.106f, 1.0f));

    ImGui::Begin("##StatusBar", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);

    const char *selectedName =
        state.selectedEntity ? state.selectedEntity->GetName().c_str() : "None";
    const char *meshName = state.selectedMesh ? state.selectedMesh->name.c_str() : "-";

    ImGui::Text("Backend: %s",
                m_renderer_api_ == RendererAPIType::DirectX11 ? "DirectX 11" : "OpenGL 3.3");
    ImGui::SameLine();
    ImGui::Text("| Selected: %s (%s)", selectedName, meshName);
    ImGui::SameLine();
    ImGui::Text("| Entities: %zu | Tris: %u",
                state.currentScene ? state.currentScene->GetEntities().size() : 0,
                state.renderStats.triangleCount);

    if (state.statusNotificationTimer > 0.0f && !state.statusNotification.empty()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.45f, 0.86f, 0.60f, 1.0f), "| %s",
                           state.statusNotification.c_str());
    }
    else if (state.asyncStatus.isBusy) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.95f, 0.78f, 0.35f, 1.0f), "| Worker: %s (%.0f%%)",
                           state.asyncStatus.stageText.c_str(), state.asyncStatus.progress * 100.0f);
    }

    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

} // namespace Metaphysics
