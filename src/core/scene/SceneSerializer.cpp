#include "SceneSerializer.h"

#include <fstream>
#include <iomanip>
#include <sstream>

namespace Metaphysics
{

namespace
{

void writeVec3(std::ostream &out, const glm::vec3 &v)
{
    out << v.x << " " << v.y << " " << v.z;
}

bool readVec3(std::istream &in, glm::vec3 &v)
{
    return static_cast<bool>(in >> v.x >> v.y >> v.z);
}

std::string sanitizeToken(const std::string &s)
{
    std::string out = s;
    for (char &c : out) {
        if (c == '\n' || c == '\r') {
            c = ' ';
        }
    }
    return out;
}

} // namespace

bool SceneSerializer::SaveToFile(const std::string &filePath,
                                 const std::shared_ptr<Scene> &scene,
                                 const std::shared_ptr<Camera> &camera,
                                 const RenderSettings &settings)
{
    if (filePath.empty() || !scene) {
        return false;
    }

    std::ofstream out(filePath);
    if (!out.is_open()) {
        return false;
    }

    out << std::fixed << std::setprecision(5);
    out << "METAPHYSICS_SCENE 1\n";
    out << "scene_name " << sanitizeToken(scene->GetName()) << "\n";

    if (camera) {
        out << "cam_pos "; writeVec3(out, camera->GetPosition()); out << "\n";
        out << "cam_target "; writeVec3(out, camera->GetTarget()); out << "\n";
        out << "cam_zoom " << camera->GetZoom() << "\n";
    }

    const auto &env = settings.environment;
    out << "env_sky_mode " << static_cast<int>(env.skyboxMode) << "\n";
    out << "env_hdri " << sanitizeToken(env.hdriPath) << "\n";
    out << "env_ibl " << env.iblIntensity << " " << env.skyboxExposure << " " << env.skyboxBlur
        << " " << env.skyboxRotationDeg << " " << (env.showSkybox ? 1 : 0) << "\n";
    out << "env_zenith "; writeVec3(out, env.skyZenithColor); out << "\n";
    out << "env_horizon "; writeVec3(out, env.skyHorizonColor); out << "\n";
    out << "env_ground "; writeVec3(out, env.skyGroundColor); out << "\n";

    const auto &pp = settings.postProcess;
    out << "pp_params " << static_cast<int>(pp.toneMapMode) << " " << pp.exposure << " "
        << pp.gamma << " " << (pp.bloomEnabled ? 1 : 0) << " " << pp.bloomThreshold << " "
        << pp.bloomIntensity << " " << pp.bloomBlurPasses << " " << pp.vignetteStrength << "\n";

    const auto &sh = settings.shadow;
    out << "shadow_params " << (sh.enabled ? 1 : 0) << " " << sh.bias << " " << sh.softness << " "
        << sh.shadowDistance << " " << sh.strength << "\n";

    out << "render_modes " << static_cast<int>(settings.shadingMode) << " "
        << static_cast<int>(settings.renderMode) << " " << (settings.showGrid ? 1 : 0) << " "
        << (settings.turntableEnabled ? 1 : 0) << " " << settings.turntableSpeedDegPerSec << "\n";

    for (const auto &l : settings.lights) {
        out << "light_begin\n";
        out << "light_name " << sanitizeToken(l.name) << "\n";
        out << "light_meta " << static_cast<int>(l.type) << " " << (l.enabled ? 1 : 0) << " "
            << (l.castShadow ? 1 : 0) << " " << l.intensity << " " << l.range << " "
            << l.innerConeDeg << " " << l.outerConeDeg << "\n";
        out << "light_pos "; writeVec3(out, l.position); out << "\n";
        out << "light_dir "; writeVec3(out, l.direction); out << "\n";
        out << "light_color "; writeVec3(out, l.color); out << "\n";
        out << "light_end\n";
    }

    for (const auto &e : scene->GetEntities()) {
        if (!e || !e->GetModel()) {
            continue;
        }
        out << "entity_begin\n";
        out << "entity_name " << sanitizeToken(e->GetName()) << "\n";
        out << "entity_path " << sanitizeToken(e->GetModel()->GetPath()) << "\n";
        out << "entity_pos "; writeVec3(out, e->GetPosition()); out << "\n";
        out << "entity_rot "; writeVec3(out, e->GetRotation()); out << "\n";
        out << "entity_scale "; writeVec3(out, e->GetScale()); out << "\n";
        out << "entity_vis " << (e->IsVisible() ? 1 : 0) << "\n";
        out << "entity_end\n";
    }

    return out.good();
}

bool SceneSerializer::LoadFromFile(const std::string &filePath, LoadedSceneDocument &outDoc)
{
    std::ifstream in(filePath);
    if (!in.is_open()) {
        return false;
    }

    std::string header;
    std::getline(in, header);
    if (header.rfind("METAPHYSICS_SCENE", 0) != 0) {
        return false;
    }

    outDoc = LoadedSceneDocument {};
    outDoc.renderSettings.lights.clear();

    SceneLight currentLight;
    bool inLight = false;
    SerializedEntityRecord currentEntity;
    bool inEntity = false;

    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) {
            continue;
        }
        std::istringstream iss(line);
        std::string key;
        iss >> key;

        auto readRestOfLine = [&]() -> std::string
        {
            std::string rest;
            std::getline(iss, rest);
            if (!rest.empty() && rest[0] == ' ') {
                rest.erase(0, 1);
            }
            return rest;
        };

        if (key == "scene_name") {
            outDoc.sceneName = readRestOfLine();
        }
        else if (key == "cam_pos") {
            readVec3(iss, outDoc.cameraPosition);
        }
        else if (key == "cam_target") {
            readVec3(iss, outDoc.cameraTarget);
        }
        else if (key == "cam_zoom") {
            iss >> outDoc.cameraZoom;
        }
        else if (key == "env_sky_mode") {
            int mode = 0;
            if (iss >> mode) outDoc.renderSettings.environment.skyboxMode = static_cast<SkyboxMode>(mode);
        }
        else if (key == "env_hdri") {
            outDoc.renderSettings.environment.hdriPath = readRestOfLine();
        }
        else if (key == "env_ibl") {
            int showSky = 1;
            auto &e = outDoc.renderSettings.environment;
            if (iss >> e.iblIntensity >> e.skyboxExposure >> e.skyboxBlur >> e.skyboxRotationDeg >> showSky) {
                e.showSkybox = (showSky != 0);
            }
        }
        else if (key == "env_zenith") {
            readVec3(iss, outDoc.renderSettings.environment.skyZenithColor);
        }
        else if (key == "env_horizon") {
            readVec3(iss, outDoc.renderSettings.environment.skyHorizonColor);
        }
        else if (key == "env_ground") {
            readVec3(iss, outDoc.renderSettings.environment.skyGroundColor);
        }
        else if (key == "pp_params") {
            int tm = 0;
            int bloomOn = 1;
            auto &pp = outDoc.renderSettings.postProcess;
            if (iss >> tm >> pp.exposure >> pp.gamma >> bloomOn >> pp.bloomThreshold >>
                pp.bloomIntensity >> pp.bloomBlurPasses >> pp.vignetteStrength) {
                pp.toneMapMode = static_cast<ToneMapMode>(tm);
                pp.bloomEnabled = (bloomOn != 0);
            }
        }
        else if (key == "shadow_params") {
            int shOn = 1;
            auto &sh = outDoc.renderSettings.shadow;
            if (iss >> shOn >> sh.bias >> sh.softness >> sh.shadowDistance >> sh.strength) {
                sh.enabled = (shOn != 0);
            }
        }
        else if (key == "render_modes") {
            int sm = 0;
            int rm = 0;
            int grid = 1;
            int tt = 0;
            if (iss >> sm >> rm >> grid >> tt >> outDoc.renderSettings.turntableSpeedDegPerSec) {
                outDoc.renderSettings.shadingMode = static_cast<ShadingMode>(sm);
                outDoc.renderSettings.renderMode = static_cast<RenderMode>(rm);
                outDoc.renderSettings.showGrid = (grid != 0);
                outDoc.renderSettings.turntableEnabled = (tt != 0);
            }
        }
        else if (key == "light_begin") {
            currentLight = SceneLight {};
            inLight = true;
        }
        else if (key == "light_end" && inLight) {
            outDoc.renderSettings.lights.push_back(currentLight);
            inLight = false;
        }
        else if (inLight && key == "light_name") {
            currentLight.name = readRestOfLine();
        }
        else if (inLight && key == "light_meta") {
            int t = 0;
            int en = 1;
            int cs = 0;
            if (iss >> t >> en >> cs >> currentLight.intensity >> currentLight.range >>
                currentLight.innerConeDeg >> currentLight.outerConeDeg) {
                currentLight.type = static_cast<LightType>(t);
                currentLight.enabled = (en != 0);
                currentLight.castShadow = (cs != 0);
            }
        }
        else if (inLight && key == "light_pos") {
            readVec3(iss, currentLight.position);
        }
        else if (inLight && key == "light_dir") {
            readVec3(iss, currentLight.direction);
        }
        else if (inLight && key == "light_color") {
            readVec3(iss, currentLight.color);
        }
        else if (key == "entity_begin") {
            currentEntity = SerializedEntityRecord {};
            inEntity = true;
        }
        else if (key == "entity_end" && inEntity) {
            outDoc.entities.push_back(currentEntity);
            inEntity = false;
        }
        else if (inEntity && key == "entity_name") {
            currentEntity.name = readRestOfLine();
        }
        else if (inEntity && key == "entity_path") {
            currentEntity.modelPath = readRestOfLine();
        }
        else if (inEntity && key == "entity_pos") {
            readVec3(iss, currentEntity.position);
        }
        else if (inEntity && key == "entity_rot") {
            readVec3(iss, currentEntity.rotation);
        }
        else if (inEntity && key == "entity_scale") {
            readVec3(iss, currentEntity.scale);
        }
        else if (inEntity && key == "entity_vis") {
            int vis = 1;
            if (iss >> vis) currentEntity.visible = (vis != 0);
        }
    }

    if (outDoc.renderSettings.lights.empty()) {
        outDoc.renderSettings.ApplyLightingPreset(LightingPreset::StudioThreePoint);
    }
    return true;
}

} // namespace Metaphysics
