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
