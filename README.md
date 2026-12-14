<div align="center">

<img src="resources/app-icon.png" width="76" alt="">

# ClipboardHistoryQT

**找回刚才复制的那张图、那条链接，或上周用过的命令。**

Windows 10 1809+ / 11 · x64 · 本地存储 · [MIT 开源](LICENSE)

**[下载安装版](https://github.com/proacane/ClipboardHistoryQT/releases/download/v1.0.0/ClipboardHistory-1.0.0-Windows-x64-Setup.exe)**　·　[下载便携版](https://github.com/proacane/ClipboardHistoryQT/releases/download/v1.0.0/ClipboardHistory-1.0.0-Windows-x64-Portable.zip)　·　[发行说明与 SHA-256](https://github.com/proacane/ClipboardHistoryQT/releases/latest)

<img src="docs/images/history.png" width="620" alt="剪贴板历史主窗口，列表中有带备注的文字、已收藏的链接、图片缩略图和构建命令">

</div>

刚复制完一张图，又顺手复制了链接？按 <kbd>Ctrl</kbd> + <kbd>Shift</kbd> + <kbd>V</kbd> 打开历史，选「图片」，展开缩略图确认细节。想把它贴回刚才的窗口，按 <kbd>Enter</kbd>。只想复制，按 <kbd>Shift</kbd> + <kbd>Enter</kbd>。

**第一次使用**　安装版无需管理员权限。便携版请把整个 ZIP 解压到可写目录，再运行 `ClipboardHistory.exe`。程序启动后开始记录，退出后停止。安装包未经代码签名，下载后可在发行页核对校验值。

> [!IMPORTANT]
> 历史默认长期保留，数据库和备份均未加密。复制密码、令牌等敏感内容前，建议在托盘菜单暂停监听。程序没有云同步或遥测，敏感内容识别也无法覆盖所有应用。

## 从几百条记录里找到一张图

选中图片后按 <kbd>F2</kbd>，给它写上「封面备选 · 暮色」。下次只记得“封面”两个字，输入 `type:image note:封面`，就能筛出这张图。备注只用于查找，不会跟着图片一起粘贴。

<p align="center"><img src="docs/images/search.png" width="590" alt="输入 type:image note:封面 找到带备注的图片，直接在历史列表中展开查看"></p>

普通搜索直接输入关键词。想缩小范围，可以试试下面几种写法。

| 想找什么 | 输入 |
| --- | --- |
| 收藏过的 GitHub 链接 | `is:favorite type:link github` |
| 带「评审」备注的记录 | `note:评审` |
| 内容里有 cmake 的文本 | `type:text cmake` |
| 路径里有 .pdf 的文件 | `type:path .pdf` |
| 正文里恰好写了 `type:image` 这几个字符 | `literal:type:image` |

文件记录只保存路径，原文件移动或删除后可能无法再粘贴。图片则会保存到本地历史目录。

## 用键盘操作

| 快捷键 | 操作 |
| --- | --- |
| `Ctrl + Shift + V` | 从其他应用呼出历史窗口，可在设置中改键 |
| `Ctrl + F`、`↓` | 聚焦搜索框，再按下方向键进入列表 |
| `Space`、`F2` | 在列表中展开或收起当前项、编辑备注 |
| `Enter`、`Shift + Enter` | 按当前设置复制并粘贴，或仅复制 |
| `Ctrl + Enter` | 按纯文本处理，文件转为路径，图片不转换 |
| `Alt + 1` 至 `Alt + 9` | 在历史窗口中使用当前列表的前九项 |
| `Ctrl + ,` | 打开偏好设置 |

担心单击误粘贴？在「窗口与交互」中开启双击确认，或关闭「复制后自动粘贴」。窗口默认 **600 × 460**，拖动边缘后会记住大小。

## 外观和隐私

| 液态玻璃配色 | 快捷键与隐私 |
| :---: | :---: |
| ![六种深浅配色和渐变调节](docs/images/appearance.png) | ![自定义唤醒快捷键、定时暂停和排除应用](docs/images/privacy.png) |
| 从六套预设开始，调整底色、主色、混合色和渐变。 | 暂停 5、30 或 60 分钟，也可按进程名排除应用。 |

截图来自 v1.0.0 的实际界面，使用演示数据。背景模糊效果取决于 Windows 版本、透明效果和高对比度设置。

排除多个应用时用英文分号分隔，例如 `Vault.exe;PrivateNotes.exe`。设置排除项后，无法识别来源的复制也会跳过。Windows 报告的剪贴板所有者可能是中间应用。暂停不会删除旧记录，恢复后也不会补录。

## 历史、清理与备份

在「清理与存储」中按保留时长、条目数量或占用空间设置上限。**收藏可避开自动清理，单独写备注不能。** 重新复制同一内容会刷新保留时间。收藏较多时，实际数量或占用空间可能超过上限。清理文件记录不会删除源文件。

<details>
<summary>数据放在哪里？如何备份、换目录或升级？</summary>

- 安装版默认使用 `%LOCALAPPDATA%\ClipboardHistory\data`，便携版默认使用程序旁的 `data`。旧安装会继续使用原数据路径。
- 在「清理与存储 → 备份与恢复」创建备份，妥善保管含历史、图片和偏好的备份目录。选择恢复后，下次启动时切换。
- 迁移时选择已有、可写的空目录。下次启动会复制数据并切换，保留原目录。详见[存储设计](docs/STORAGE.md)。
- 升级前备份完整数据目录，从托盘退出旧版，再运行安装包。便携版转安装版时请选择原程序目录。旧数据库会升级至 v6，旧程序无法直接打开升级后的数据库。
- 旧 JSON 主题文件会保留，当前界面不再加载或导入这些主题。

</details>

## 开发与反馈

发现问题？欢迎[提交 Issue](https://github.com/proacane/ClipboardHistoryQT/issues)，附上 Windows 版本、显示缩放比例、应用版本和复现步骤。请先遮住截图中的私人内容，避免上传真实剪贴板数据库。

<details>
<summary>从源码构建、运行测试和打包</summary>

### 依赖

- Qt **6.11 或 6.12**；当前验证 Qt 6.11.1。
- Qt Core、Gui、Quick、Quick Controls 2、Quick Dialogs 2、Sql；Windows 还使用 Network。
- CMake 3.21+，C++17 编译器，工具链须与 Qt kit 匹配。
- 当前验证 Windows kit：MinGW 64-bit / GCC 13.1。

Windows 目标为 Windows 10 1809+ / x64；CMake 针对此目标拒绝 Qt 6.13+。Linux 后端尚未完成，不将 Linux 构建视作完整功能支持。

### Qt Creator

打开 `CMakeLists.txt`，选择 `Desktop Qt 6.11.1 MinGW 64-bit` kit，添加 **Release** 构建配置，再配置、构建并运行。需要调试信息或 QML Profiler 时可使用 RelWithDebInfo；日常试用使用 Release。

### 命令行（也可在 VS Code 终端执行）

在仓库根目录运行 PowerShell，按本机安装位置修改路径。每步失败时先停止并解决错误。

```powershell
$env:PATH = "C:\Qt\6.11.1\mingw_64\bin;C:\Qt\Tools\mingw1310_64\bin;" + $env:PATH
$taskBuildDir = ".\build\Release"
& "C:\Qt\Tools\CMake_64\bin\cmake.exe" -S . -B $taskBuildDir `
  -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release `
  -DCMAKE_PREFIX_PATH="C:/Qt/6.11.1/mingw_64"
& "C:\Qt\Tools\CMake_64\bin\cmake.exe" --build $taskBuildDir --parallel 4
ctest --test-dir $taskBuildDir --output-on-failure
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

</details>

## 许可证与致谢

本项目重构自 [ClipboardHistory](https://github.com/proacane/ClipboardHistory)，参考了 CopyQ、Ditto 的功能和架构。原创代码使用 [MIT 许可证](LICENSE)，Qt 及其他依赖遵循各自的[第三方许可](THIRD_PARTY_NOTICES.md)。
