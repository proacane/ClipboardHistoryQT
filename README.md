# ClipboardHistoryQT · 剪贴板历史

按 **Ctrl + Shift + V** 找回复制过的文字、链接、图片和文件路径。直接在列表里展开长文和图片，为常用内容加备注或收藏。历史记录保存在本机。

**[下载安装版](https://github.com/proacane/ClipboardHistoryQT/releases/download/v1.0.0/ClipboardHistory-1.0.0-Windows-x64-Setup.exe)** · [下载便携版](https://github.com/proacane/ClipboardHistoryQT/releases/download/v1.0.0/ClipboardHistory-1.0.0-Windows-x64-Portable.zip) · [发行说明与校验值](https://github.com/proacane/ClipboardHistoryQT/releases/latest)

Windows 10 1809 及以上 x64 · Qt Quick / QML · C++17 · SQLite · MIT

这是 [ClipboardHistory](https://github.com/proacane/ClipboardHistory) 的重构项目，当前优先支持 Windows 10，采用 **MIT** 许可证。Linux 平台集成尚未完成。


## 功能

| 功能 | 说明 |
| --- | --- |
| 持续采集 | 文本、HTTP(S) 链接、图片、本地文件；相同内容合并并更新采集时间和使用次数 |
| 查找历史 | 类型及收藏筛选、字面子串搜索、分页加载、全库总数统计 |
| 完整预览 | 长文本展开与收起；图片默认裁剪预览，展开查看完整图片 |
| 条目备注 | 最多 2000 字，摘要展示、编辑及清空；不改变复制内容或去重 |
| 复制结果提示 | 主题化临时浮层，不抢焦点，成功约 2 秒、失败约 3.5 秒后消失；设置中可关闭 |
| 文件状态 | 保存源路径引用；源文件消失或恢复时更新提示，不保存源文件本体 |
| 快速使用 | 点击条目复制；Windows 可选恢复此前窗口并发送 Ctrl+V |
| Windows 集成 | 托盘、单实例、可录制的全局快捷键、可选登录自启动、应用图标 |
| 关闭行为 | 隐藏至托盘或直接退出，可记住选择并在设置中修改 |
| 自定义外观 | 六套玻璃配色，可调节底色、主色、混合色、渐变强度、角度与不透明度 |
| 自动清理 | 可选按小时/天保留非收藏记录，也可设置总条目上限；默认全部关闭 |
| 数据迁移 | 自选存储目录；旧项目数据库只读导入，重复导入跳过已有记录 |

**删除规则：**收藏始终受保护。数量上限统计全库，包含收藏；收藏数量超过上限时，实际总数允许超过上限。时长按最近采集时间计算，后台分批执行。历史清理不会删除引用的源文件；仅清理已无记录引用的应用图片。关闭策略不会恢复已删除记录。

## 快速上手

1. 日常使用推荐安装版，无需管理员权限。选择便携版时，请将 ZIP 完整解压到可写目录。
2. 从开始菜单或解压目录运行 `ClipboardHistory.exe`。首次启动窗口为 600 × 460，拖动边缘调整后会自动记住尺寸。
3. 复制一些内容，使用默认 `Ctrl+Shift+V` 呼出窗口，或从托盘打开。
4. 在设置中选择玻璃配色、录制快捷键，并按需要开启自动粘贴、自启动及清理规则。

首次使用默认永久保留历史、无数量上限。真实启动程序会持续监听剪贴板；退出程序后停止监听。

**升级已有安装：**先从托盘菜单选择“退出”，再直接运行新版安装包。安装包沿用原安装目录。新版会接入原有历史、图片、设置与外部数据目录，主题复制到用户存储根目录。旧版若为便携版，首次安装时请选择原来的程序目录。

安装包支持 Windows 10 1809+ x64，未进行代码签名。发布页提供 SHA-256 校验值。

## 备注与复制提示

条目右下角“备注”可添加或编辑；留空后保存可清除。输入 note:关键词 可搜索备注，有备注的记录仍受清理规则影响，长期保留请收藏。

设置 → 复制结果提示 → 显示复制结果提示：默认开启，可关闭并保存选择。主窗口因自动粘贴隐藏后仍可显示结果，提示不包含剪贴板正文。

旧数据库会自动升级为 v6，建议升级前备份完整数据目录；旧版程序无法直接打开升级后的数据库。

## 数据目录与隐私

Windows 安装版在 `%LOCALAPPDATA%\ClipboardHistory` 保存存储指针和主题，默认历史数据在其中的 `data/`。便携版使用程序目录中的 `data/`。Debug 和 RelWithDebInfo 各自使用构建产物旁的 `debug-storage/`。旧安装会继续使用原数据路径。

设置 → 数据存储中选择已有、可写的空文件夹，下次启动在打开数据库前复制并切换。原目录保留。已登记数据缺失时，程序会提示恢复原位置。详见 [存储设计](docs/STORAGE.md)。

历史保存在本地，当前没有云同步、遥测或数据库加密。部分敏感 MIME 标记会被忽略，但不能保证所有敏感内容都被识别，请保护数据目录并按需清理历史。`PrivacyLogger` 是独立模块，目前未接入实际应用日志。

## 液态玻璃配色

从托盘或历史窗口打开「偏好设置 → 液态玻璃配色」。选择预设后可以微调三种颜色和渐变参数，拖动滑块时实时预览，松开后保存。点击「恢复默认极光」可重置配色。

Windows 允许透明效果且支持相应材质时，窗口使用系统背景模糊。关闭透明效果或开启高对比度后，重新打开窗口会使用不透明底色。旧 JSON 主题文件保留，新界面不再加载或导入这些主题。

## 从源码构建

### 依赖

- Qt **6.11 或 6.12**；当前验证 Qt 6.11.1。
- Qt Core、Gui、Quick、Quick Controls 2、Quick Dialogs 2、Sql；Windows 还使用 Network。
- CMake 3.21+，C++17 编译器，工具链须与 Qt kit 匹配。
- 当前验证 Windows kit：MinGW 64-bit / GCC 13.1。

Windows 目标为 Windows 10 1809+ / x64；CMake 针对此目标拒绝 Qt 6.13+。Linux 后端尚未完成，不将 Linux 构建视作完整功能支持。

### Qt Creator（推荐）

打开 `CMakeLists.txt`，选择 `Desktop Qt 6.11.1 MinGW 64-bit` kit，添加 **Release** 构建配置，再配置、构建并运行。需要调试信息或 QML Profiler 时可使用 RelWithDebInfo；日常试用使用 Release。

### 命令行

在仓库根目录运行 PowerShell，按本机安装位置修改路径。每步失败时先停止并解决错误。

```powershell
$env:PATH = "C:\Qt\6.11.1\mingw_64\bin;C:\Qt\Tools\mingw1310_64\bin;" + $env:PATH
$taskBuildDir = ".\build\Release"
& "C:\Qt\Tools\CMake_64\bin\cmake.exe" -S . -B $taskBuildDir `
  -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_PREFIX_PATH="C:/Qt/6.11.1/mingw_64"
& "C:\Qt\Tools\CMake_64\bin\cmake.exe" --build $taskBuildDir --parallel 4
& "$taskBuildDir\ClipboardHistory.exe"
```

已有 Qt Creator 构建目录可直接使用，不需要额外建立测试副本。第二次启动会激活已运行实例。

向未安装 Qt 的电脑提供程序时，须部署 Qt DLL、QML 和插件，不能只复制 EXE。可使用 kit 的 `windeployqt --release --qmldir src/ui` 部署到独立目录，保持 Qt 与编译器运行库版本一致。详见 [Windows 打包说明](packaging/windows/README.md)。

## 验证状态

v1.0.0 在 Windows x64 上通过 Debug 和 Release 各 12 项 CTest，覆盖窗口尺寸同步、搜索框交互、图片预览与存储等功能。默认构建测试需要 Qt Test，仅构建应用时可在配置阶段添加 `-DBUILD_TESTING=OFF`。

50 万条记录下的无结果搜索曾超出性能目标。完整的长期资源占用、各档 DPI 和干净系统部署验证仍待完成。

## 代码结构与贡献

```text
src/app/               程序启动、图形缓存
src/core/history/      采集、模型、队列、数据库和图片存储
src/core/settings/     数据路径与配置
src/core/import/       旧版数据只读导入
src/core/logging/      独立隐私日志模块
src/platform/windows/ 托盘、热键、单实例、自启动、焦点恢复
src/ui/                QML 页面、主题默认值
resources/             图标、主题模板
```

QML 负责呈现及交互，C++ 负责采集、平台和业务，存储任务在后台队列执行。纯样式调整通常集中在 QML；接口或业务变化须同步核心和测试。

欢迎通过 [Issues](https://github.com/proacane/ClipboardHistoryQT/issues) 提交建议或复现步骤。请注明系统、Qt/构建版本、操作步骤及预期结果，分享前移除截图、数据库及日志中的私人内容。提交修改时请说明影响范围和验证方式。

## 许可证与致谢

原创代码使用 [MIT License](LICENSE)，版权归 proacane。Qt 及其他第三方内容保留各自许可证，MIT 不替代其许可；见 [第三方声明](THIRD_PARTY_NOTICES.md)。开发过程中参考 CopyQ、Ditto 的功能与架构思路，当前 Windows 热键直接使用 Win32 `RegisterHotKey`，没有引入 QHotkey。

### 筛选与隐私

- 搜索支持 type:text、type:image、type:path、type:link、is:favorite，可组合两个筛选项并继续输入关键词。note: 只搜备注，literal: 按原文查找指令。
- 在列表或搜索框中，空格可在列表内展开当前项。Shift+Enter 仅复制，Ctrl+Enter 按纯文本处理（文件转路径，图片不转换），是否自动粘贴仍服从原设置。
- 设置中的剪贴板隐私可暂停 5、30、60 分钟，或用英文分号列出排除的 exe。设置排除项后会跳过未知来源。通过中间应用复制时，Windows 返回的所有者可能不同于原应用。暂停不会清除旧记录。
