# 进度记录

## 2026-12-13：恢复 CTest 与 Windows CI

- 新增仓库与图片各一项真实 CTest：仓库覆盖初始化、写入、去重、收藏、备注、分页、删除与重开；图片覆盖 PNG 保存/读取、同图去重、非法引用与删除。
- 测试仅在 `build/<配置>/test-scratch` 下创建自动清理的合成 SQLite 数据库和图片；启用 Qt 测试模式，不启动主程序或访问剪贴板。
- 新增共享 `qt-relwithdebinfo` CMake 预设与 Windows GitHub Actions 构建测试工作流。现有本机 `qt-release` 预设保留。
- 本机 Qt 6.11.1 MinGW 验证：`cmake --preset qt-release`、`cmake --build build/release -j 5`、`ctest --test-dir build/release --output-on-failure` 均成功，2/2 测试通过；`qt-relwithdebinfo` 配置、完整构建及 CTest 亦成功，2/2 通过。
- 剩余风险：GitHub Actions 工作流尚未在远端 Windows runner 实际执行；当前测试覆盖核心仓库与图片行为，不覆盖完整 UI 或剪贴板集成。
