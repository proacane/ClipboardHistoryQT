# 进度记录

## 2026-12-13：恢复 CTest 与 Windows CI

- 新增仓库与图片各一项真实 CTest：仓库覆盖初始化、写入、去重、收藏、备注、分页、删除与重开；图片覆盖 PNG 保存/读取、同图去重、非法引用与删除。
- 测试仅在 `build/<配置>/test-scratch` 下创建自动清理的合成 SQLite 数据库和图片；启用 Qt 测试模式，不启动主程序或访问剪贴板。
- 新增共享 `qt-relwithdebinfo` CMake 预设与 Windows GitHub Actions 构建测试工作流。现有本机 `qt-release` 预设保留。
- 本机 Qt 6.11.1 MinGW 验证：`cmake --preset qt-release`、`cmake --build build/release -j 5`、`ctest --test-dir build/release --output-on-failure` 均成功，2/2 测试通过；`qt-relwithdebinfo` 配置、完整构建及 CTest 亦成功，2/2 通过。
- 剩余风险：GitHub Actions 工作流尚未在远端 Windows runner 实际执行；当前测试覆盖核心仓库与图片行为，不覆盖完整 UI 或剪贴板集成。

## 2026-12-13：隔离 Release 性能基准

- 新增独立 isolated_benchmark，直接编译实际 HistoryRepository / ImageStore；PowerShell 7 启动器固定运行该目标，最长 900 秒。仅使用 build 内随机合成夹具，离屏软件窗口、禁用 QML 磁盘缓存，不启动主程序或接触真实剪贴板/用户历史。
- 覆盖 SQLite 10k/100k/500k/1M 的最近、常见词、中文稀疏词、无命中、深分页、额外总数；3840×2160 高熵图片完整循环与去重；9.5 MiB UTF-8 中文/emoji 大文本；200 次合成窗口生命周期及进程 CPU/RSS/句柄/线程。
- 完整最终运行 206.520 秒，28 项成功；百万条无命中中位 989.778 ms、深分页 135.265 ms；4K 完整循环 6858.082 ms、去重 6571.664 ms；进程峰值 RSS 84.80 MiB。窗口第 20–200 次句柄均 219、线程均 6，RSS 约 33.5–33.7 MiB。详见 [PERFORMANCE_REPORT.md](PERFORMANCE_REPORT.md)。
- 用户指定 Release 配置、构建、CTest 成功，3/3 测试通过；新增 smoke 验证真实结果、中文搜索、截断、完整文本/像素及去重。输出契约测试通过有效结果与七项损坏结果拒绝测试；实测 1 秒上限返回失败并终止本次基准，仅清理其新增夹具。正常基准夹具已清空。
- 自审修复窗口异步 QML 导入的等待时序，并将资源采样移出 CPU/墙钟工作计时；废弃首轮 CPU 数据，重跑后记录。两轮完整基准合计约 410 秒，加 smoke 与超时检查仍少于 15 分钟。未调用代理、未提交或推送。
- 剩余缺口：仅合成负载、暖缓存、7 次搜索样本；批量 SQL 填充不代表真实写入吞吐；短查询 CPU 受 Windows 时间粒度限制；窗口模拟不覆盖 Main.qml、HistoryModel、任务队列、GPU 帧率或长期泄漏。PNG 重复图仍需重新编码，百万条无命中接近 1 秒，本阶段未优化这些行为。原始 JSON 留在 build/performance/20261212-164745-8642798，清理 build 后需重跑；超时可能留下该次夹具。

## 2026-12-13 性能优化与队列关停

- **搜索与计数**。Qt 6.11.1 MinGW Release，同机两轮完整合成基准各通过 28 项。百万条暖缓存的 7 次采样中位数，无命中 988.594 → 781.565 ms，中文稀疏词 49.091 → 37.256 ms，重复请求总数 101.187 → 0.309 ms。搜索沿用原子串匹配、ASCII 大小写规则与倒序，计数缓存检测本连接写入及其他连接提交。首次计数或失效后仍需扫描，无命中搜索仍可能扫描全档。[优化前](../build/performance/20261212-165730-4954599/results.json) · [优化后](../build/performance/20261212-171253-2750425/results.json)
- **分页**。界面继续翻页使用上一页末行的时间戳和 ID，通过现有排序索引定位。保留 OFFSET 接口。百万条中同一个 50 条末页，以已取得的游标对比原 OFFSET，7 次暖缓存中位数 137.820 → 0.259 ms，逐条验证 ID 与倒序。在仓库根运行 `build/release/isolated_benchmark.exe --paging` 可复测。[分页样本](../build/stage-optimization/paging.json)
- **预览内存**。100% 缩放下，折叠长图按可见高度裁剪，宽图保留原比例。8 张 480×3600 合成 PNG，预览宽 400，每种方式 5 次独立进程，解码像素按 RGBA 估算 36.621 → 1.172 MiB，准备就绪后的 Windows 工作集增量中位数 39.852 → 4.320 MiB，未测解码瞬时峰值。离屏测试覆盖长图、宽图、小图、展开及 200% 缩放。展开和缩放显示器沿用 Qt 原有完整解码路径。[预览样本](../build/stage-optimization/cache.log)
- **队列关停**。Windows 退出先停止接收任务，仅跳过待执行的分页，工作线程按顺序处理已接收的写入并关闭后退出。5 万条合成历史、12 个待执行分页、两条记录及一条备注，5 次中位数 568.989 → 49.078 ms，两种模式重开均读回写入。析构回归另验证满队列、收藏、备注及 PNG 像素。正在运行的查询仍要结束，磁盘写入失败、进程被强杀及系统断电未纳入验证。[关停样本](../build/stage-optimization/queue.log)
- **验证**。`cmake --preset qt-release`、`cmake --build build/release -j 5`、`ctest --test-dir build/release --output-on-failure` 均成功，6/6 通过，队列测试连续通过 20 次。夹具均位于 build，正常结束后已清理。验证使用离屏组件及合成数据，未运行主程序或接触真实剪贴板与历史。[Release 日志](../build/stage-optimization/release-verification.log) · [重复测试日志](../build/stage-optimization/queue-repeat.log)
- **复测**。在 `build/release/test-scratch` 分别运行 `../history_image_preview_test.exe --benchmark-baseline` 和 `--benchmark`，以及 `../history_task_queue_test.exe --benchmark-drain` 和 `--benchmark-skip`。每组交替运行 5 次取中位数。清理 build 后需重新采样。

## 2026-12-13 设置迁移与存储隔离

- C++ 统一读写和校验 16 项偏好。无版本和 v1 INI 从旧分类迁移到 v2，已有新键优先，保留旧键、旧主题 JSON 原件和未知字段。无效保留规则按关闭处理，损坏或版本较新的 INI 会阻止启动。
- 新安装版使用当前用户的独立存储，便携版的默认档案可随程序目录整体移动，Debug、RelWithDebInfo 和合成测试各用隔离目录。旧安装继续使用原历史路径，主题复制到用户存储根目录。已登记的指针、数据库、配置或图片目录缺失时会报错；SQLite 对已有档案禁用建库，缺失的基础主题会提示恢复。搬迁完整复制后再原子切换指针，失败保留源档案。见 [存储设计](STORAGE.md)。
- Qt 6.11.1 MinGW Release 的指定配置、构建及 CTest 均成功，8/8 通过。Debug 主程序构建和两项专项测试均成功。新增 `app_settings_test` 与 `app_paths_test` 覆盖旧 INI、非法值、模式隔离、便携目录移动、旧安装接入、中文路径、迁移回滚及文件缺失。夹具均为 `build/` 下的合成数据，未运行主程序或使用真实剪贴板和历史。[Release 日志](../build/storage-stage/release-verification.log) · [Debug 日志](../build/storage-stage/debug-verification.log)
- 剩余缺口为安装包未实际打包和安装，未验证强制结束或断电时的目标残留清理。若存储指针、登记标记与可识别的默认数据目录均已丢失，程序无法判定旧档案位置。

## 2026-12-13 安全迁移与备份恢复

- 数据迁移携带用户主题，跳过缓存、运行锁和可重建的 SQLite 共享内存。先检查目标可用空间，再校验副本的 SHA-256、SQLite 完整性和版本、图片引用、设置及主题。在目标副本中恢复 SQLite 日志，校验后原子更新存储指针。写入失败时回滚目标并保留原档案。已退出进程的可识别锁可回收，活跃锁不会按时间过期。
- Release 偏好设置新增备份、恢复和取消待执行操作。备份经历史工作队列生成独立 SQLite 快照，包含配套图片、偏好、主题和版本化校验清单。恢复写入独立档案，下次启动历史服务前复验并切换。恢复档案默认关闭自动清理、开机启动偏好和自动粘贴，原档案及备份原件保留。
- Qt 6.11.1 MinGW Release 的指定配置、构建及 CTest 成功，9/9 通过，两项存储专项各连续通过 5 次。合成用例覆盖 WAL 迁移与备份、图片及主题往返、稀疏文件触发空间不足、活跃和失效锁、损坏数据拒绝、指针写入失败、取消恢复及安全默认值。仅使用 build 内合成夹具，未运行主程序或访问真实剪贴板和历史。[Release 日志](../build/storage-transfer/release-verification.log)
- 剩余缺口包括未实测断电、强制退出和原生文件夹对话框。中断的迁移可能留下目标临时文件，大档案的备份与恢复校验会暂时阻塞窗口。安排恢复目前需要能打开设置界面。取消恢复会保留已校验的副本。[存储说明](STORAGE.md)

## 2026-12-13 容量与缩略图
- GitHub Windows CI 已在 c12ca72 通过。容量阶段在本机 MinGW Release 通过 10/10 项测试。
- 增加历史容量软上限、收藏保护、缩略图双层缓存和手动清理。普通文件名的 PNG 不参与容量淘汰。测试覆盖小图缓存、超限跳过、损坏重建和共享图片保留。
- 上限默认关闭。大幅调低上限时逐条压缩数据库可能较慢，尚未对大库清理和真实界面做验收。

## 2026-12-13 隐私、搜索、组件与设计预览

- 新增定时暂停、按 Windows 剪贴板所有者过滤、备注和组合搜索、Ctrl+Enter 文本复制。空格预览沿用原实现。快捷键仍服从自动粘贴设置。
- 拆出 VectorIcon、SettingsSection、SettingsActionButton、ThemeCheckBox、PrivacyControls。Release 10/10 通过，离屏测试新增 Main.qml 加载检查，不实例化真实主窗口。
- [三套交互原型](UI-preview.html) 可直接在浏览器打开，数字键 1–3 切换，R 重播，Esc 离开搜索。内容为模拟数据。Edge 1080 和 375 像素宽度下测试了切换、输入搜索、方向键、收藏。待选定布局后再用于正式界面。
- 未验收真实应用来源识别、跨进程粘贴、休眠恢复后的计时、安装升级及长期稳定性。长期数据使用前请保留原目录备份。
- Debug 10/10 通过，代码提交 b09a288 的 [Windows CI](https://github.com/proacane/ClipboardHistoryQT/actions/runs/49056967564) 已通过。
