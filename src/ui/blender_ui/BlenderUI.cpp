#include "BlenderUI.h"

namespace Metaphysics {

BlenderUI::BlenderUI()
{
    resetDefaultPanels();
    RebuildLayout();
}

void BlenderUI::SetViewportSize(int width, int height)
{
    m_viewport_width_ = width;
    m_viewport_height_ = height;
    RebuildLayout();
}

void BlenderUI::SetTheme(const BlenderTheme& theme)
{
    m_theme_ = theme;
    RebuildLayout();
}

BlenderUIState& BlenderUI::GetState()
{
    return m_state_;
}

const BlenderUIState& BlenderUI::GetState() const
{
    return m_state_;
}

const BlenderTheme& BlenderUI::GetTheme() const
{
    return m_theme_;
}

const BlenderLayoutSnapshot& BlenderUI::GetLayout() const
{
    return m_layout_;
}

BlenderUIModel BlenderUI::BuildModel(const std::shared_ptr<Scene>& scene,
                                     const std::shared_ptr<Entity>& selectedEntity,
                                     const RenderSettings& renderSettings) const
{
    BlenderUIModel model;
    model.renderSettings = renderSettings;
    model.renderMode = renderSettings.renderMode;

    if (scene) {
        model.sceneName = scene->GetName();
        model.entityCount = scene->GetEntities().size();
    }

    if (selectedEntity) {
        model.selectedEntityName = selectedEntity->GetName();
        auto selectedModel = selectedEntity->GetModel();
        if (selectedModel) {
            model.modelPath = selectedModel->GetPath();
            model.meshCount = selectedModel->GetMeshes().size();
        }
    }

    return model;
}

void BlenderUI::RebuildLayout()
{
    const float width = static_cast<float>(m_viewport_width_);
    const float height = static_cast<float>(m_viewport_height_);
    const float topBarHeight = m_theme_.titleBarHeight;
    const float workspaceTabsHeight = m_theme_.headerHeight;
    const float statusBarHeight = m_theme_.statusBarHeight;
    const float toolbarWidth = m_theme_.toolbarWidth;
    const float outlinerWidth = m_theme_.outlinerWidth;
    const float propertiesWidth = m_theme_.propertiesWidth;
    const float viewportHeaderHeight = m_theme_.headerHeight;

    const float contentTop = topBarHeight + workspaceTabsHeight;
    const float contentHeight = height - contentTop - statusBarHeight;
    const float centerLeft = toolbarWidth + outlinerWidth;
    const float centerWidth = width - centerLeft - propertiesWidth;

    m_layout_.topBar = {0.0f, 0.0f, width, topBarHeight};
    m_layout_.workspaceTabs = {0.0f, topBarHeight, width, workspaceTabsHeight};
    m_layout_.toolbar = {0.0f, contentTop, toolbarWidth, contentHeight};
    m_layout_.outliner = {toolbarWidth, contentTop, outlinerWidth, contentHeight};
    m_layout_.viewportHeader = {centerLeft, contentTop, centerWidth, viewportHeaderHeight};
    m_layout_.viewport = {centerLeft, contentTop + viewportHeaderHeight, centerWidth,
                         contentHeight - viewportHeaderHeight};
    m_layout_.properties = {centerLeft + centerWidth, contentTop, propertiesWidth, contentHeight};
    m_layout_.statusBar = {0.0f, height - statusBarHeight, width, statusBarHeight};
}

void BlenderUI::BuildDrawList(const BlenderUIModel& model, BlenderDrawList& drawList) const
{
    drawList.Clear();

    auto drawButton = [this, &drawList](const BlenderRect& rect, bool active, const std::string& label) {
        addFilledRect(drawList, rect, active ? m_theme_.accentSoft : m_theme_.regionAltBackground);
        addStrokeRect(drawList, rect, active ? m_theme_.accent : m_theme_.border);
        addText(drawList, rect.x + 10.0f, rect.y + 7.0f,
                active ? m_theme_.textPrimary : m_theme_.textMuted, label);
    };

    addFilledRect(drawList, {0.0f, 0.0f, static_cast<float>(m_viewport_width_),
                  static_cast<float>(m_viewport_height_)}, m_theme_.appBackground);

    addFilledRect(drawList, m_layout_.topBar, m_theme_.regionAltBackground);
    addFilledRect(drawList, m_layout_.workspaceTabs, m_theme_.regionBackground);
    addFilledRect(drawList, m_layout_.toolbar, m_theme_.regionBackground);
    addFilledRect(drawList, m_layout_.outliner, m_theme_.regionBackground);
    addFilledRect(drawList, m_layout_.viewportHeader, m_theme_.regionAltBackground);
    addFilledRect(drawList, m_layout_.viewport, m_theme_.appBackground);
    addFilledRect(drawList, m_layout_.properties, m_theme_.regionBackground);
    addFilledRect(drawList, m_layout_.statusBar, m_theme_.regionAltBackground);

    addStrokeRect(drawList, m_layout_.topBar, m_theme_.border);
    addStrokeRect(drawList, m_layout_.workspaceTabs, m_theme_.border);
    addStrokeRect(drawList, m_layout_.toolbar, m_theme_.border);
    addStrokeRect(drawList, m_layout_.outliner, m_theme_.border);
    addStrokeRect(drawList, m_layout_.viewportHeader, m_theme_.border);
    addStrokeRect(drawList, m_layout_.viewport, m_theme_.border);
    addStrokeRect(drawList, m_layout_.properties, m_theme_.border);
    addStrokeRect(drawList, m_layout_.statusBar, m_theme_.border);

    addText(drawList, 12.0f, 7.0f, m_theme_.textPrimary, "Metaphysics");
    addText(drawList, 112.0f, 7.0f, m_theme_.textMuted, "File");
    addText(drawList, 156.0f, 7.0f, m_theme_.textMuted, "Edit");
    addText(drawList, 200.0f, 7.0f, m_theme_.textMuted, "Render");

    drawButton({12.0f, m_layout_.workspaceTabs.y + 3.0f, 66.0f, 24.0f},
               m_state_.activeWorkspace == BlenderWorkspace::Layout, "Layout");
    drawButton({84.0f, m_layout_.workspaceTabs.y + 3.0f, 88.0f, 24.0f},
               m_state_.activeWorkspace == BlenderWorkspace::Modeling, "Modeling");
    drawButton({178.0f, m_layout_.workspaceTabs.y + 3.0f, 80.0f, 24.0f},
               m_state_.activeWorkspace == BlenderWorkspace::Shading, "Shading");
    drawButton({264.0f, m_layout_.workspaceTabs.y + 3.0f, 96.0f, 24.0f},
               m_state_.activeWorkspace == BlenderWorkspace::Rendering, "Rendering");

    const float toolX = m_layout_.toolbar.x + 8.0f;
    const float toolW = m_layout_.toolbar.width - 16.0f;
    drawButton({toolX, m_layout_.toolbar.y + 10.0f, toolW, 40.0f}, false, "Open");
    drawButton({toolX, m_layout_.toolbar.y + 62.0f, toolW, 40.0f},
               m_state_.viewport.wireframeShading, "Wire");
    drawButton({toolX, m_layout_.toolbar.y + 114.0f, toolW, 40.0f},
               m_state_.viewport.showGrid, "Grid");
    drawButton({toolX, m_layout_.toolbar.y + 166.0f, toolW, 40.0f}, false, "Focus");

    addText(drawList, m_layout_.outliner.x + 12.0f, m_layout_.outliner.y + 12.0f,
            m_theme_.textPrimary, "Outliner");
    addFilledRect(drawList, {m_layout_.outliner.x + 8.0f, m_layout_.outliner.y + 32.0f,
                  m_layout_.outliner.width - 16.0f, 30.0f}, m_theme_.regionAltBackground);
    addStrokeRect(drawList, {m_layout_.outliner.x + 8.0f, m_layout_.outliner.y + 32.0f,
                    m_layout_.outliner.width - 16.0f, 30.0f}, m_theme_.border);
    addText(drawList, m_layout_.outliner.x + 12.0f, m_layout_.outliner.y + 36.0f,
            m_theme_.textMuted, model.sceneName.empty() ? "Scene" : model.sceneName);
    addText(drawList, m_layout_.outliner.x + 12.0f, m_layout_.outliner.y + 58.0f,
            m_theme_.textMuted, "Entities: " + std::to_string(model.entityCount));
    if (!model.selectedEntityName.empty()) {
        addFilledRect(drawList, {m_layout_.outliner.x + 8.0f, m_layout_.outliner.y + 74.0f,
                      m_layout_.outliner.width - 16.0f, 26.0f}, m_theme_.accentSoft);
        addStrokeRect(drawList, {m_layout_.outliner.x + 8.0f, m_layout_.outliner.y + 74.0f,
                        m_layout_.outliner.width - 16.0f, 26.0f}, m_theme_.accent);
        addText(drawList, m_layout_.outliner.x + 14.0f, m_layout_.outliner.y + 80.0f,
                m_theme_.textPrimary, model.selectedEntityName);
    }

    addText(drawList, m_layout_.viewportHeader.x + 12.0f, m_layout_.viewportHeader.y + 8.0f,
            m_theme_.textPrimary, "3D Viewport");
    addText(drawList, m_layout_.viewportHeader.x + 140.0f, m_layout_.viewportHeader.y + 8.0f,
            m_theme_.textMuted, m_state_.viewport.usePerspective ? "Perspective" : "Orthographic");
    addText(drawList, m_layout_.viewportHeader.x + 260.0f, m_layout_.viewportHeader.y + 8.0f,
            m_theme_.textMuted, m_state_.viewport.wireframeShading ? "Wireframe" : "Solid");

    addText(drawList, m_layout_.viewport.x + 24.0f, m_layout_.viewport.y + 24.0f,
            m_theme_.textPrimary, "Independent Blender-like UI");
    addText(drawList, m_layout_.viewport.x + 24.0f, m_layout_.viewport.y + 48.0f,
            m_theme_.textMuted, "This region is intended for project-owned DX/OpenGL UI rendering.");
    addText(drawList, m_layout_.viewport.x + 24.0f, m_layout_.viewport.y + 72.0f,
            m_theme_.textMuted, std::string("Selected: ")
            + (model.selectedEntityName.empty() ? std::string("None") : model.selectedEntityName));
    addFilledRect(drawList, {m_layout_.viewport.x + 24.0f, m_layout_.viewport.y + 116.0f, 168.0f, 28.0f},
                  m_theme_.regionBackground);
    addStrokeRect(drawList, {m_layout_.viewport.x + 24.0f, m_layout_.viewport.y + 116.0f, 168.0f, 28.0f},
                  m_theme_.border);
    addText(drawList, m_layout_.viewport.x + 34.0f, m_layout_.viewport.y + 123.0f,
            m_theme_.textMuted, "Click Select  Drag Orbit");
    addFilledRect(drawList, {m_layout_.viewport.x + 24.0f, m_layout_.viewport.y + 152.0f, 156.0f, 28.0f},
                  m_theme_.regionBackground);
    addStrokeRect(drawList, {m_layout_.viewport.x + 24.0f, m_layout_.viewport.y + 152.0f, 156.0f, 28.0f},
                  m_theme_.border);
    addText(drawList, m_layout_.viewport.x + 34.0f, m_layout_.viewport.y + 159.0f,
            m_theme_.textMuted, "Scroll Dolly");

    addText(drawList, m_layout_.properties.x + 12.0f, m_layout_.properties.y + 12.0f,
            m_theme_.textPrimary, "Properties");
    drawButton({m_layout_.properties.x + 12.0f, m_layout_.properties.y + 34.0f, 62.0f, 24.0f}, true, "Model");
    drawButton({m_layout_.properties.x + 80.0f, m_layout_.properties.y + 34.0f, 78.0f, 24.0f}, false, "Material");
    drawButton({m_layout_.properties.x + 164.0f, m_layout_.properties.y + 34.0f, 68.0f, 24.0f}, false, "Render");

    addFilledRect(drawList, {m_layout_.properties.x + 12.0f, m_layout_.properties.y + 74.0f,
                  m_layout_.properties.width - 24.0f, 96.0f}, m_theme_.regionAltBackground);
    addStrokeRect(drawList, {m_layout_.properties.x + 12.0f, m_layout_.properties.y + 74.0f,
                    m_layout_.properties.width - 24.0f, 96.0f}, m_theme_.border);
    addText(drawList, m_layout_.properties.x + 22.0f, m_layout_.properties.y + 84.0f,
            m_theme_.textPrimary, "Selection");
    addText(drawList, m_layout_.properties.x + 22.0f, m_layout_.properties.y + 108.0f,
            m_theme_.textMuted, "Name");
    addText(drawList, m_layout_.properties.x + 120.0f, m_layout_.properties.y + 108.0f,
            m_theme_.textPrimary, model.selectedEntityName.empty() ? "None" : model.selectedEntityName);
    addText(drawList, m_layout_.properties.x + 22.0f, m_layout_.properties.y + 130.0f,
            m_theme_.textMuted, "Meshes");
    addText(drawList, m_layout_.properties.x + 120.0f, m_layout_.properties.y + 130.0f,
            m_theme_.textPrimary, std::to_string(model.meshCount));
    addText(drawList, m_layout_.properties.x + 22.0f, m_layout_.properties.y + 152.0f,
            m_theme_.textMuted, "Shading");
    addText(drawList, m_layout_.properties.x + 120.0f, m_layout_.properties.y + 152.0f,
            m_theme_.textPrimary, m_state_.viewport.wireframeShading ? "Wireframe" : "Solid");

    addFilledRect(drawList, {m_layout_.properties.x + 12.0f, m_layout_.properties.y + 182.0f,
                  m_layout_.properties.width - 24.0f, 84.0f}, m_theme_.regionAltBackground);
    addStrokeRect(drawList, {m_layout_.properties.x + 12.0f, m_layout_.properties.y + 182.0f,
                    m_layout_.properties.width - 24.0f, 84.0f}, m_theme_.border);
    addText(drawList, m_layout_.properties.x + 22.0f, m_layout_.properties.y + 192.0f,
            m_theme_.textPrimary, "Viewport");
    addText(drawList, m_layout_.properties.x + 22.0f, m_layout_.properties.y + 216.0f,
            m_theme_.textMuted, "Grid");
    addText(drawList, m_layout_.properties.x + 120.0f, m_layout_.properties.y + 216.0f,
            m_theme_.textPrimary, model.renderSettings.showGrid ? "Enabled" : "Disabled");
    addText(drawList, m_layout_.properties.x + 22.0f, m_layout_.properties.y + 238.0f,
            m_theme_.textMuted, "Mode");
    addText(drawList, m_layout_.properties.x + 120.0f, m_layout_.properties.y + 238.0f,
            m_theme_.textPrimary, model.renderMode == RenderMode::Wireframe ? "Wireframe" : "Solid");

    addText(drawList, m_layout_.statusBar.x + 10.0f, m_layout_.statusBar.y + 5.0f,
            m_theme_.textMuted,
            "Scene objects: " + std::to_string(model.entityCount) + " | Resolution: "
            + std::to_string(m_viewport_width_) + "x" + std::to_string(m_viewport_height_));
}

BlenderHitResult BlenderUI::HitTest(const BlenderInputState& input) const
{
    BlenderHitResult result;

    if (contains(m_layout_.topBar, input.mouseX, input.mouseY)) {
        result.region = BlenderRegion::TopBar;
        result.hit = true;
        return result;
    }

    if (contains(m_layout_.workspaceTabs, input.mouseX, input.mouseY)) {
        result.region = BlenderRegion::WorkspaceTabs;
        result.hit = true;
        if (input.leftReleased) {
            if (input.mouseX < 84.0f) {
                result.command = BlenderCommand::SetWorkspaceLayout;
            } else if (input.mouseX < 176.0f) {
                result.command = BlenderCommand::SetWorkspaceModeling;
            } else if (input.mouseX < 264.0f) {
                result.command = BlenderCommand::SetWorkspaceShading;
            } else {
                result.command = BlenderCommand::SetWorkspaceRendering;
            }
        }
        return result;
    }

    if (contains(m_layout_.toolbar, input.mouseX, input.mouseY)) {
        result.region = BlenderRegion::Toolbar;
        result.hit = true;
        if (input.leftReleased) {
            const float localY = input.mouseY - m_layout_.toolbar.y;
            if (localY < 56.0f) {
                result.command = BlenderCommand::OpenModel;
            } else if (localY < 112.0f) {
                result.command = BlenderCommand::ToggleWireframe;
            } else if (localY < 168.0f) {
                result.command = BlenderCommand::ToggleGrid;
            } else {
                result.command = BlenderCommand::FocusSelection;
            }
        }
        return result;
    }

    if (contains(m_layout_.outliner, input.mouseX, input.mouseY)) {
        result.region = BlenderRegion::Outliner;
        result.hit = true;
        return result;
    }

    if (contains(m_layout_.viewportHeader, input.mouseX, input.mouseY)) {
        result.region = BlenderRegion::ViewportHeader;
        result.hit = true;
        return result;
    }

    if (contains(m_layout_.viewport, input.mouseX, input.mouseY)) {
        result.region = BlenderRegion::Viewport;
        result.hit = true;
        return result;
    }

    if (contains(m_layout_.properties, input.mouseX, input.mouseY)) {
        result.region = BlenderRegion::Properties;
        result.hit = true;
        return result;
    }

    if (contains(m_layout_.statusBar, input.mouseX, input.mouseY)) {
        result.region = BlenderRegion::StatusBar;
        result.hit = true;
        return result;
    }

    return result;
}

void BlenderUI::OnCommand(const BlenderCommandEvent& event)
{
    switch (event.command) {
    case BlenderCommand::ToggleWireframe:
        m_state_.viewport.wireframeShading = !m_state_.viewport.wireframeShading;
        break;
    case BlenderCommand::ToggleGrid:
        m_state_.viewport.showGrid = !m_state_.viewport.showGrid;
        break;
    case BlenderCommand::SetWorkspaceLayout:
        m_state_.activeWorkspace = BlenderWorkspace::Layout;
        applyWorkspaceDefaults();
        break;
    case BlenderCommand::SetWorkspaceModeling:
        m_state_.activeWorkspace = BlenderWorkspace::Modeling;
        applyWorkspaceDefaults();
        break;
    case BlenderCommand::SetWorkspaceShading:
        m_state_.activeWorkspace = BlenderWorkspace::Shading;
        applyWorkspaceDefaults();
        break;
    case BlenderCommand::SetWorkspaceRendering:
        m_state_.activeWorkspace = BlenderWorkspace::Rendering;
        applyWorkspaceDefaults();
        break;
    default:
        break;
    }
}

void BlenderUI::resetDefaultPanels()
{
    m_state_.propertiesPanels = {
        {BlenderPanelKind::Scene, "Scene", true},
        {BlenderPanelKind::Object, "Object", true},
        {BlenderPanelKind::Material, "Material", true},
        {BlenderPanelKind::Render, "Render", true},
        {BlenderPanelKind::View, "View", true},
    };
}

void BlenderUI::applyWorkspaceDefaults()
{
    switch (m_state_.activeWorkspace) {
    case BlenderWorkspace::Layout:
        m_state_.viewport.showOverlays = true;
        m_state_.viewport.wireframeShading = false;
        break;
    case BlenderWorkspace::Modeling:
        m_state_.viewport.showOverlays = true;
        m_state_.viewport.wireframeShading = true;
        break;
    case BlenderWorkspace::Shading:
        m_state_.viewport.showOverlays = false;
        m_state_.viewport.wireframeShading = false;
        break;
    case BlenderWorkspace::Rendering:
        m_state_.viewport.showStats = false;
        m_state_.viewport.showOverlays = false;
        break;
    }
}

bool BlenderUI::contains(const BlenderRect& rect, float x, float y)
{
    return x >= rect.x && x <= (rect.x + rect.width) && y >= rect.y && y <= (rect.y + rect.height);
}

void BlenderUI::addFilledRect(BlenderDrawList& drawList, const BlenderRect& rect, const BlenderColor& color)
{
    drawList.commands.push_back({BlenderDrawCommandType::FillRect, rect, color, "", 1.0f, 13.0f});
}

void BlenderUI::addStrokeRect(BlenderDrawList& drawList, const BlenderRect& rect, const BlenderColor& color,
                              float thickness)
{
    drawList.commands.push_back({BlenderDrawCommandType::StrokeRect, rect, color, "", thickness, 13.0f});
}

void BlenderUI::addText(BlenderDrawList& drawList, float x, float y, const BlenderColor& color,
                        const std::string& text, float fontSize)
{
    drawList.commands.push_back({BlenderDrawCommandType::Text, {x, y, 0.0f, 0.0f}, color, text, 1.0f, fontSize});
}

} // namespace Metaphysics
