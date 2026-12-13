# Metaphysics 3D Studio (`metaphysics_view`)

一款基于 **C++17**、**OpenGL 3.3 Core** 与 **DirectX 11** 双后端的轻量级 **PBR 3D 模型渲染与编辑软件**。提供 Blender 风格多面板工作区、真实 HDRI IBL 环境光、实时阴影、HDR Bloom 后处理、3D 变换 Gizmo 与多线程异步资产加载管线。

---

## 核心特性

### 1. 现代 PBR 渲染管线（OpenGL 3.3 Core 默认 / DirectX 11 可选）
- **Cook-Torrance GGX PBR 材质系统**：完整支持 Albedo（sRGB 自动转线性）、法线贴图（TBN 切线空间）、Metallic / Roughness（含 glTF2 打包贴图与独立通道）、Ambient Occlusion、HDR Emissive 自发光、Alpha Mask / Alpha Blend 与双面渲染。
- **真实 GPU IBL 环境光照（OpenGL）**：支持加载 `.hdr` 等距柱状环境贴图或程序化 Studio / Cyberpunk 穹顶，GPU 实时预计算 **Environment Cubemap (512×512)**、**Diffuse Irradiance Map (32×32)**、**Prefiltered Specular Map (128×128, 5 Mips)** 与 **BRDF Integration LUT (512×512)**。
- **实时多光源与方向光软阴影**：支持最多 16 盏动态光源（Directional / Point / Spot），2048×2048 深度阴影贴图 + 3×3 PCF 软阴影过滤，内置 4 套工作室灯光预设（Cyberpunk Neon / 3-Point Studio / Daylight Outdoor / Dramatic Rim）。
- **HDR 后处理与泛光（Bloom）**：离屏 `RGBA16F` MRT 渲染 → 半分辨率 Ping-Pong 高斯模糊 Bloom → ACES Filmic / Reinhard / Neutral 色调映射 + Exposure / Gamma / Vignette。
- **多着色视图**：`PBR` / `Blinn-Phong` / `Unlit` / `World Normals` / `AO-Rough-Metal` / `Wireframe` / `Solid+Wire`。

### 2. Blender 风格专业工作区 UI
- **可拖拽分隔条固定布局**：顶部菜单与快捷着色切换栏、左侧 Scene Outliner（支持搜索、子网格/灯光/内嵌相机选择）、中央离屏 3D Viewport、右侧四标签 Inspector（`Object` / `Material` / `Lighting` / `Render`）、底部状态栏。
- **交互式 3D Transform Gizmo 与视角方向球**：平移 (`G`) / 旋转 (`R`) / 缩放 (`S`)，支持 World / Local 坐标系；右上角 X/Y/Z 方向球一键切换正交视角。
- **一键导出渲染图**：支持将当前视口渲染结果直接导出为 PNG（`Ctrl+S` 或菜单 `File -> Save Viewport Render`）。
- **拖放加载**：直接拖入 `.glb` / `.gltf` / `.fbx` / `.obj` / `.dae` / `.stl` 模型或 `.hdr` 环境贴图即可异步加载。

### 3. 多线程异步资产管线与兼容增强
- **后台线程池（`ThreadPool` + `AsyncAssetLoader`）**：Assimp 模型解析与 `stb_image` 贴图解码完全在后台工作线程执行，主线程无卡顿、视口实时显示加载进度条。
- **完整节点层级变换 & 内嵌资源**：正确传递 glTF/FBX 节点层级矩阵，支持解析内嵌贴图、灯光与相机（如 `HeroCamera`），并内置 Blender 5.x glTF 导出器负 `texCoord` 自动修复兼容。

---

## 快捷操作

| 操作 / 快捷键 | 功能 |
| :--- | :--- |
| `鼠标中键拖拽` / `Alt + 左键拖拽` / `左键拖拽` | 围绕目标点旋转视角（Orbit） |
| `Shift + 鼠标中键拖拽` | 平移视角（Pan） |
| `鼠标滚轮` | 平滑缩放（Dolly） |
| `右键拖拽` + `W/A/S/D/Q/E`（`Shift` 加速） | 自由飞行漫游（Fly） |
| `左键单击` | 射线拾取实体与子网格（自动定位对应材质） |
| `F` | 聚焦选中物体 |
| `G` / `R` / `S` | 切换平移 / 旋转 / 缩放 Gizmo |
| `1` / `3` / `7` | 前视图 / 右视图 / 顶视图 |
| `Ctrl + O` / `Ctrl + S` | 导入模型 / 保存视口 PNG 截图 |
| `Delete` | 删除选中实体 |

---

## 编译与运行（Windows）

### 编译
```powershell
.\build.ps1
```
或使用 CMake 手动构建（推荐 Release 获取最佳帧率）：
```powershell
cmake -S . -B build_win_gl
cmake --build build_win_gl --config Release
```

### 运行与后端切换
```powershell
# 默认 OpenGL 3.3 PBR 后端
.\build_win_gl\bin\Release\metaphysics.exe

# 切换到 DirectX 11 后端
$env:METAPHYSICS_RENDERER = "dx11"
.\build_win_gl\bin\Release\metaphysics.exe
```

### 命令行参数（支持批量验证与截图）
```powershell
.\metaphysics.exe --model path/to/scene.glb --hdri path/to/env.hdr --preset cyberpunk --screenshot out.png --frames 25
```

---

## 架构与编码规范
- 详细架构说明见 [ARCHITECTURE.md](ARCHITECTURE.md)。
- 代码严格遵循项目规范：成员变量 `m_xxx_`，`public` 方法采用 `PascalCase`，`private/protected` 方法采用 `camelCase`，核心层与平台渲染后端完全解耦。
