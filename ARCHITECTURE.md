# Metaphysics 3D Studio — Architecture

## 分层架构

项目严格划分为三层，保证核心域代码与图形 API / UI 框架解耦：

```text
src/
├── core/                               # 平台与渲染后端无关的核心层
│   ├── Application.h/.cpp              # 应用生命周期、输入路由、异步轮询、CLI 入口
│   ├── camera/Camera.h/.cpp            # Blender 风格 Orbit/Pan/Dolly + Fly 相机
│   ├── material/Material.h/.cpp        # Metallic-Roughness PBR 材质与预设（兼容 Phong）
│   ├── texture/Texture.h/.cpp          # 线程安全纹理加载器（stb_image / HDR / PNG 导出）
│   ├── model/Model.h/.cpp              # Assimp 多格式加载、节点变换、内嵌纹理/相机、基础几何体
│   ├── scene/Scene.h/.cpp              # Scene / Entity 管理、原子 ID、世界空间 AABB
│   ├── math/RayPicker.h/.cpp           # 共享 AABB + Möller-Trumbore 子网格级射线拾取
│   ├── threading/
│   │   ├── ThreadPool.h/.cpp           # RAII C++17 工作线程池
│   │   └── AsyncAssetLoader.h/.cpp     # 后台模型与 HDRI 异步加载队列及进度上报
│   └── renderer/
│       ├── RenderAPI.h/.cpp            # 顶点布局（Pos/Normal/UV/Tangent/Bitangent）与 API 枚举
│       ├── RenderSettings.h            # 多光源、IBL、阴影、Bloom/ToneMap、Gizmo、统计信息
│       └── ISceneRenderer.h            # 渲染后端统一抽象契约
│
├── platform/                           # 图形后端与操作系统入口
│   ├── opengl/
│   │   ├── Shader.h/.cpp               # GLSL 着色器封装与 Uniform 缓存
│   │   ├── OpenGLShaders.h             # PBR / IBL / Shadow / Skybox / Bloom / ToneMap 着色器集
│   │   └── OpenGLRenderer.h/.cpp       # 离屏 HDR FBO、完整 GPU IBL、PCF 阴影、MRT Bloom
│   ├── directx/
│   │   └── DirectX11Renderer.h/.cpp    # DX11 离屏视口纹理、PBR HLSL 多光源与纹理绑定、PNG 截屏
│   └── windows/main.cpp                # Windows 入口与命令行参数解析
│
└── ui/                                 # 编辑器界面层（不依赖具体图形 API）
    ├── gizmo/TransformGizmo.h/.cpp     # 渲染器无关的 3D 变换 Gizmo 与视角方向球
    ├── imgui_layer/ImGuiLayer.h/.cpp   # Blender 风格多面板工作区与 PBR 检视器
    └── blender_ui/BlenderUI.h/.cpp     # 独立自绘 UI 原型后端（METAPHYSICS_UI=blender）
```

## OpenGL 3.3 渲染管线流程

1. **IBL 预计算（按需）**：将 `.hdr` 等距柱状贴图或程序化穹顶渲染至 `512×512 RGB16F` Cubemap，卷积生成 `32×32` Diffuse Irradiance Map、`128×128` 5-Mip Prefiltered Specular Map 与 `512×512 RG16F` BRDF LUT。
2. **Directional Shadow Pass**：以场景世界包围盒自适应正交视锥渲染 `2048×2048` 深度贴图。
3. **HDR Geometry & Lighting Pass（`RGBA16F` MRT）**：
   - Opaque & Alpha-Masked 网格执行 Cook-Torrance GGX PBR + IBL + 3×3 PCF 软阴影，同时输出 `BrightColor` 供 Bloom 提取。
   - Skybox Pass（`GL_LEQUAL` 早期深度剔除）。
   - Alpha-Blended 网格按相机距离由远及近排序渲染。
   - Grid / Axes / Bounding Box / Light Gizmo 辅助线叠加。
4. **HDR Bloom & Post-Processing Pass**：半分辨率 Ping-Pong 双向高斯模糊 → ACES Filmic / Reinhard / Neutral 色调映射 + Exposure + Vignette + Gamma → 输出至 `RGBA8` 离屏视口纹理供 ImGui 展示或 PNG 导出。

## 命名与代码规范

- **成员变量**：`m_<snake_case>_`（如 `m_viewport_width_`、`m_albedo_color_`），静态成员 `s_<snake_case>_`。
- **成员函数**：`public` 方法采用 `PascalCase`（如 `GetPosition`、`RenderScene`）；`private` / `protected` 方法采用 `camelCase`（如 `updateTransform`、`setupMesh`）。
- **资源安全**：所有线程池、着色器与 COM 对象均采用 RAII 管理；后台线程仅做 CPU 解析与图片解码，GPU 资源上传全部收敛在渲染主线程执行。
