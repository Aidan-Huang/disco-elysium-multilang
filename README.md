# DiscoMultiLang — 《极乐迪斯科》全平台多语言快速切换插件

突破《极乐迪斯科》（Disco Elysium）原版仅支持 2 种语言快速切换的限制，在 **macOS、Windows 以及 Linux / Steam Deck（Proton）** 上均可随时自定义快捷键，一键直达或循环切换游戏支持的全部 13 种语言。

## 效果预览

### 游戏内悬浮快捷键设置面板（按 `F9` / 手柄 `LB+RB+View` 随时呼出）

![游戏内悬浮快捷键设置面板](docs/screenshots/ingame-overlay.jpg)

### 实时多语言一键切换效果（带右上角轻量提示 Toast）

| 简体中文 | English |
| :---: | :---: |
| ![简体中文](docs/screenshots/lang-zh.jpg) | ![English](docs/screenshots/lang-en.jpg) |

| 日本語 | Français |
| :---: | :---: |
| ![日本語](docs/screenshots/lang-ja.jpg) | ![Français](docs/screenshots/lang-fr.jpg) |

## 功能特性

- **动态识别全语种**：直接读取游戏内 `LanguageListProvider` 支持的所有语言（English、简体中文、繁體中文、日本語、한국어、Français、Deutsch、Español、Português (Br)、Русский、Polski、Türkçe、العربية 等）。
- **自动加载语言资源包 + 原生平滑过渡**：切换前自动通过 `LocalizationAssetBundlesManager.LoadBundlesForLanguage` 加载目标语言的字体、图片与词库 AssetBundle，优先复用原版 `SmoothLanguageSwitch` 淡入淡出过渡动画。
- **游戏内悬浮设置面板**：默认按 **`F9`**（Windows/Steam Deck 亦支持手柄 **`LB + RB + View`**）随时呼出/收起：
  - 为每种语言绑定任意单键或组合键（支持 `F1`–`F12`、字母、数字、符号 + 修饰键）。
  - 自定义「上一个语言」和「下一个语言」循环热键（默认 macOS `⌥[`/`⌥]`，Windows/Deck `Alt+[`/`Alt+]`），自由勾选参与循环的语言。
  - **Windows / Steam Deck 原生手柄组合键**：内置 XInput 手柄快捷键支持（默认 `LB+RB+左/右十字键` 循环语言，`LB+RB+View` 开关面板），且可在面板内自定义录制或关闭；同时完美适配 Steam Deck 游戏模式（Gamescope）触控与手柄导航。
  - 自动检测并解除按键冲突，支持在面板内点击「切换」按钮实时测试。
- **右上角轻提示 Toast**：切语时短暂显示当前语言，不抢焦点、不遮挡对话框（可开关）。
- **零外部运行时依赖**：无需 BepInEx、无需 .NET，不修改游戏本体任何文件，不影响原版 `L` 键双语切换、Steam 成就与云存档。

---

## 安装与使用

> 预编译好的双端安装包可直接在本仓库 **Actions** 或 **Releases** 页面下载：
> - macOS：`DiscoMultiLang-macOS-Universal.zip`
> - Windows / Linux / Steam Deck：`DiscoMultiLang-Windows-SteamDeck-x64.zip`

### 1. macOS（Apple Silicon & Intel Universal）

1. 克隆本仓库并编译（或直接下载预编译包）：
   ```bash
   git clone https://github.com/Aidan-Huang/disco-elysium-multilang.git
   cd disco-elysium-multilang
   ./build.sh
   ```
2. 在 Steam 库中右键 **Disco Elysium（极乐迪斯科）** → **属性…** → **通用**。
3. 在 **启动选项** 中填入（将 `/path/to/disco-elysium-multilang` 替换为实际路径；路径若含空格请用双引号包裹启动器路径）：
   ```bash
   /path/to/disco-elysium-multilang/build/disco_steam_launcher %command%
   ```
   > **注意**：macOS 版 Steam 不会通过 shell 解析启动选项，直接写 `DYLD_INSERT_LIBRARIES=... %command%` 会触发 `OS Error 260`。使用原生包装启动器 `disco_steam_launcher` 即可正常拉起并完整保留 Steam Overlay、成就与云存档。
4. 正常从 Steam 启动游戏，按 **`F9`** 即可打开设置面板。
   （卸载：清空 Steam 启动选项即可。）

### 2. Windows（10 / 11，64 位）

1. 下载 `DiscoMultiLang-Windows-SteamDeck-x64.zip` 解压得到 `version.dll`（或使用 Visual Studio / CMake 自行编译 `windows/` 目录）。
2. 在 Steam 库中右键 **Disco Elysium** → **管理** → **浏览本地文件**，将 `version.dll` 直接复制到 `disco.exe` 同级目录。
3. 直接启动游戏！无需修改任何启动选项。按 **`F9`** 打开设置面板，按 **`Alt+[` / `Alt+]`** 循环切换语言。
   - **高分屏 / 2.8K / 4K 缩放**：插件默认根据屏幕 DPI 与游戏分辨率自动缩放（2x 高清字库渲染），也可在设置面板右上角 **「缩放」** 下拉框中随时切换 `自动 / 100% / 125% / 150% / 175% / 200% / 250%`。
   - （卸载：删除游戏目录里的 `version.dll` 即可。）

### 3. Linux / Steam Deck（通过 Proton）

《极乐迪斯科》在 Steam Deck / Linux 上通过 Proton 运行 Windows 版，因此直接使用上述同一个 `version.dll`：

1. 切换到桌面模式，将 `version.dll` 复制到游戏根目录（`disco.exe` 旁边，默认路径通常在 `~/.local/share/Steam/steamapps/common/Disco Elysium/`）。
2. 回到 Steam（桌面模式或游戏模式均可），右键 **Disco Elysium** → **属性…** → **通用** → **启动选项**，填入：
   ```bash
   WINEDLLOVERRIDES="version=n,b" %command%
   ```
3. 启动游戏即可在 **Steam Deck 游戏模式（Gamescope）** 下原生渲染设置面板和角落提示：
   - **手柄直接操作**：默认按 **`LB + RB + View（双框键）`** 呼出面板，**`LB + RB + 十字键左/右`** 直接循环切换语言；面板打开时支持**触摸屏、触控板鼠标或十字键**操作，并可在面板中为任意语言录制专属手柄组合键。
   - **配合 Steam Deck 背键（推荐进阶玩法）**：也可在面板里为常用语言绑定 `F1`、`F2`、`F3` 等键，再在 Steam 控制器布局中将 `L4` / `L5` / `R4` / `R5` 映射为对应按键，实现掌机单键瞬切！
   - （卸载：清空启动选项并删除 `version.dll` 即可。）

---

## 配置文件与日志路径

- **macOS**：
  - 配置：`~/Library/Application Support/DiscoMultiLang/config.json`
  - 日志：`~/Library/Application Support/DiscoMultiLang/plugin.log`
- **Windows**：
  - 配置：`%APPDATA%\DiscoMultiLang\config.json`
  - 日志：`%APPDATA%\DiscoMultiLang\plugin.log`
- **Steam Deck / Linux Proton**：
  - 位于游戏的 Proton Prefix 目录内：`.../compatdata/632470/pfx/drive_c/users/steamuser/AppData/Roaming/DiscoMultiLang/`

---

## 从源码编译

- **macOS**：
  ```bash
  ./build.sh
  ```
- **Windows**（需 Visual Studio 2022 + CMake 3.20+）：
  ```powershell
  cmake -S windows -B windows/build -A x64
  cmake --build windows/build --config Release
  # 输出文件位于 windows\build\Release\version.dll
  ```
