# DiscoMultiLang — 《极乐迪斯科》macOS 全语种快速切换插件

突破《极乐迪斯科》（Disco Elysium）原版仅支持 2 种语言快速切换的限制，在游戏中随时自定义快捷键，一键直达或循环切换游戏支持的全部语言。

## 功能特性

- **动态识别全语种**：自动读取游戏内 `LanguageListProvider` 支持的所有语言（English、简体中文、繁體中文、日本語、한국어、Français、Deutsch、Español、Português、Русский、Polski、Türkçe、العربية 等）。
- **自动加载语言资源包 + 原生平滑过渡**：切换前自动调用 `LocalizationAssetBundlesManager.LoadBundlesForLanguage` 加载字体、图片与本地化词库，优先复用游戏原版 `SmoothLanguageSwitch` 过渡动画。
- **游戏内原生悬浮设置面板**：默认按 **`F9`** 随时呼出/收起，支持：
  - 为每种语言绑定任意单键或组合键（支持 `F1`–`F12`、字母、数字、符号 + `⌥`/`⌃`/`⇧`/`⌘`）。
  - 自定义「上一个语言」（默认 `⌥[`）和「下一个语言」（默认 `⌥]`）循环热键，并可自由勾选哪些语言参与循环。
  - 点击任意按键槽位即可录制新键（`Esc` 取消，`Delete` 清除绑定），自动检测并解除按键冲突。
  - 每种语言均提供「切换」按钮，便于实时测试。
- **右上角轻提示 Toast**：切换语言时短暂显示当前语言，不抢焦点、不遮挡对话框（可在面板内开关）。
- **无侵入加载**：不修改 `disco.app` 内任何游戏文件，不影响原版 `L` 键双语切换、Steam 云存档与成就。

## 安装与使用（Steam 启动选项 — 推荐）

1. 克隆本仓库并编译动态库：

   ```bash
   git clone https://github.com/Aidan-Huang/disco-elysium-multilang-mac.git
   cd disco-elysium-multilang-mac
   ./build.sh
   ```

2. 在 Steam 库中右键点击 **Disco Elysium（极乐迪斯科）** → **属性…** → **通用**。
3. 在 **启动选项** 中填入（将 `/path/to/disco-elysium-multilang-mac` 替换为你的实际路径，**注意：不要在开头直接写 `DYLD_INSERT_LIBRARIES=...`，macOS 版 Steam 不会经由 shell 解析环境变量赋值，直接写会报 `OS Error 260`**）：

   ```bash
   /path/to/disco-elysium-multilang-mac/build/disco_steam_launcher %command%
   ```

   > 若仓库路径包含空格，请用双引号包裹启动器路径：`"/path/with spaces/build/disco_steam_launcher" %command%`。
   > 使用原生包装器 `disco_steam_launcher` 既可避免 macOS Steam 的 `OS Error 260`，又能保留 Steam Overlay、成就与云存档（不会被 macOS SIP 剥离环境变量）。

4. 正常从 Steam 启动游戏即可。进入主菜单后右上角会出现「多语言插件已就绪」提示，随时按 **`F9`** 打开设置面板自定义按键。

> 如果想从终端直接测试启动，也可以运行 `./launch_disco.sh`（注意：需保持 Steam 处于运行状态以通过 Steam 初始化）。

## 配置文件与日志

- **快捷键配置**（自动保存，也支持手动编辑）：
  `~/Library/Application Support/DiscoMultiLang/config.json`
- **运行日志**（用于排障）：
  `~/Library/Application Support/DiscoMultiLang/plugin.log`

## 重新编译

```bash
./build.sh
```

## 卸载

清空 Steam 中的「启动选项」即可彻底还原，如需清理配置可删除 `~/Library/Application Support/DiscoMultiLang`。
