# MTEngine

独立的 C++17 / CMake 工程，使用 Ninja 构建。目前包含一个 Qt Widgets 窗口，中央视图由 Qt Advanced Docking System 管理。应用入口位于 `src/`，第三方子模块位于 `3rd/`，构建产物写入 `bin/` 和 `lib/`。

## 依赖

- Qt Base **v6.8.5-lts-lgpl**，已固定为 `3rd/qtbase` 子模块。
- Qt Advanced Docking System **v5.1.1**，已固定为 `3rd/Qt-Advanced-Docking-System` 子模块。

## 构建

### 默认构建

在 MTEngine 根目录运行构建脚本，无需传入 Qt 路径。脚本会初始化 Git 子模块，将 `3rd/qtbase` 的源码编译到 `build/qtbase`，安装到 `build/qt`，再用该 Qt 安装构建 MTEngine。

Windows（MSVC 开发者 PowerShell）

```powershell
.\scripts\build.ps1
```

Linux 和 macOS（Bash）

```sh
bash scripts/build.sh
```

### 复用已有的 Qt 安装（可选）

如果已经安装了与当前编译器及目标架构匹配的 Qt 6.8.5，可以传入 Qt 的安装根目录，跳过 Qt Base 的源码编译。PowerShell 使用 `-QtPrefix`，Bash 使用第一个位置参数。

```powershell
.\scripts\build.ps1 -QtPrefix "C:/path/to/Qt/6.8.5/msvc2022_64"
```

```sh
bash scripts/build.sh /path/to/qt-6.8.5
```
