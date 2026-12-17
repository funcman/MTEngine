# MTEngine

独立的 C++17 / CMake 工程，使用 Ninja 构建。主窗口包含场景树、mgfx 3D 视口、日志和属性停靠栏。默认场景包含立方体和圆球。在场景树中选中节点后，可在属性栏编辑其位置、旋转和缩放。

编辑器及其源码位于 `src/editor/`，构建目标为 `MTEngine`。Player 位于 `src/player/`，构建目标为 `MTEnginePlayer`，当前启动后立即正常退出。第三方子模块位于 `3rd/`，构建产物写入 `bin/` 和 `lib/`。

## 依赖

- Qt Base **v6.8.5-lts-lgpl**，已固定为 `3rd/qtbase` 子模块。
- Qt Advanced Docking System **v5.1.1**，已固定为 `3rd/Qt-Advanced-Docking-System` 子模块。
- Jolt Physics **v5.7.0**，已固定为 `3rd/JoltPhysics` 子模块，随 MTEngine 构建为静态库。
- ZeroMQ（libzmq）**v4.3.5**，已固定为 `3rd/libzmq` 子模块，默认完整构建会生成静态库。编辑器和 Player 尚未接入通信。
- Cap'n Proto **v1.6.1**，已固定为 `3rd/capnproto` 子模块，随 MTEngine 构建为静态库（关闭 OpenSSL、zlib 与测试），编辑器和 Player 尚未使用。
- sproto（cloudwu/sproto），已固定为 `3rd/sproto` 子模块。上游无发布版本与 CMake 脚本，跟随 master 最新提交（`e93fd5a0`），由 `cmake/sproto/CMakeLists.txt` 包装为静态库。schema 文本编译为二进制用自研工具 `mt_sprotoc`（`src/tools/sprotoc/`，用法 `mt_sprotoc <input.sproto> [-o <output.spb>]`，上游解析器是 Lua，不引入），编辑器和 Player 尚未使用。
- mgfx 作为 `3rd/mgfx` 子模块由 MTEngine 链接。首次拉取需要能通过 GitHub SSH 访问 `funcman/mgfx`。Windows 构建还需要安装 Vulkan SDK 并设置 `VULKAN_SDK`，供 mgfx 链接 SPIRV-Cross。
- 视口着色器在构建时需要支持 SPIR-V 的 DXC。可用 CMake 参数 `MGFX_DXC_PATH` 或环境变量 `MGFX_DXC_PATH`、`DXC_PATH` 指定。未指定时，依次检查 Vulkan SDK、`PATH`、macOS 上的 Homebrew 和 CMake 默认搜索路径，并选择第一个通过 SPIR-V 试编的版本。

## 构建

### 默认构建

在 MTEngine 根目录运行构建脚本，无需传入 Qt 路径。脚本会初始化 Git 子模块，将 `3rd/qtbase` 的源码编译到 `build/qtbase`，安装到 `build/qt`，随后构建编辑器和 Player。

Windows（MSVC 开发者 PowerShell）

```powershell
.\scripts\build.ps1
```

`.\scripts\build.ps1 -Clean` 删除项目根目录的 `build/`、`bin/` 和 `lib/`，随后重新构建。默认编译的 Qt Base 也会重新配置和编译。

`.\scripts\build.ps1 -AllClean` 还会清理子模块工作目录，再递归初始化并检出锁定版本，然后重新构建。子模块存在未提交改动、未跟踪文件或检出版本不一致时，脚本会停止清理。Git 会保留子模块的本地对象库。

Linux 和 macOS（Bash）

```sh
bash scripts/build.sh
bash scripts/build.sh --clean
bash scripts/build.sh --all-clean
```

Bash 的两个清理模式与 PowerShell 一致，也接受 `-Clean` 和 `-AllClean`。指定外部 Qt 安装时，仍可按原方式传入路径。

### 复用已有的 Qt 安装（可选）

如果已经安装了与当前编译器及目标架构匹配的 Qt 6.8.5，可以传入 Qt 的安装根目录，跳过 Qt Base 的源码编译。PowerShell 使用 `-QtPrefix`，Bash 使用第一个位置参数。

```powershell
.\scripts\build.ps1 -QtPrefix "C:/path/to/Qt/6.8.5/msvc2022_64"
```

```sh
bash scripts/build.sh /path/to/qt-6.8.5
```

### 仅构建 Player

Player 仅依赖 C++ 工具链，可单独配置和构建。`MTENGINE_BUILD_ZMQ`、`MTENGINE_BUILD_CAPNP` 与 `MTENGINE_BUILD_SPROTO` 默认为 `MTENGINE_BUILD_EDITOR` 首次配置时的值，可单独指定。

```sh
cmake -S . -B build/player -G Ninja -DMTENGINE_BUILD_EDITOR=OFF
cmake --build build/player
```
