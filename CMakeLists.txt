cmake_minimum_required(VERSION 3.21)

project(ClipboardHistory
    VERSION 1.0.0
    DESCRIPTION "A local-first clipboard history manager"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.11 REQUIRED COMPONENTS Core Gui Quick QuickControls2 QuickDialogs2 Sql)
if(WIN32)
    find_package(Qt6 6.11 REQUIRED COMPONENTS Network)
endif()

if(WIN32 AND Qt6_VERSION VERSION_GREATER_EQUAL 6.13)
    message(FATAL_ERROR "Qt 6.12 is the last Qt release with official Windows 10 support. Use a Qt 6.11 or 6.12 kit for Windows 10 builds.")
endif()

qt_standard_project_setup(REQUIRES 6.11)

if(WIN32)
    qt_add_executable(ClipboardHistory WIN32
        src/app/main.cpp
    )
else()
    qt_add_executable(ClipboardHistory
        src/app/main.cpp
    )
endif()

qt_add_qml_module(ClipboardHistory
    URI ClipboardHistory
    VERSION 1.0
    QML_FILES
        src/ui/Main.qml
        src/ui/SyncedSettingsWindow.qml
        src/ui/HistorySearchField.qml
        src/ui/GlassStepper.qml
        src/ui/GlassCombo.qml
        src/ui/GlassColorPicker.qml
        src/ui/SettingsActionButton.qml
        src/ui/ThemeCheckBox.qml
        src/ui/SettingsSection.qml
        src/ui/StorageUsageOverview.qml
        src/ui/VectorIcon.qml
        src/ui/PrivacyControls.qml
        src/ui/HistoryImagePreview.qml
        src/ui/LiquidGlassBackground.qml
        src/ui/GlassGradientStudio.qml
        src/ui/LiquidGlassSegmentBar.qml
)

target_sources(ClipboardHistory
    PRIVATE
        src/core/settings/app_paths.h
        src/core/settings/app_paths.cpp
        src/core/settings/storage_snapshot.cpp
        src/core/settings/app_settings.h
        src/core/settings/app_settings.cpp
        src/core/settings/ini_file.cpp
        src/core/logging/PrivacyLogger.cpp
        src/core/history/history_repository.h
        src/core/history/history_repository.cpp
        src/core/history/image_store.h
        src/core/history/image_store.cpp
        src/core/history/history_service.h
        src/core/history/history_service.cpp
        src/core/history/history_worker.h
        src/core/history/history_worker.cpp
        src/core/history/history_task_queue.h
        src/core/history/history_task_queue.cpp
        src/core/history/clipboard_capture.h
        src/core/history/clipboard_capture.cpp
        src/core/history/history_model.h
        src/core/history/history_model.cpp
        src/core/import/legacy_importer.h
        src/core/import/legacy_importer.cpp
)
target_compile_definitions(ClipboardHistory PRIVATE
    $<$<CONFIG:Debug,RelWithDebInfo>:CLIPBOARDHISTORY_DEV_STORAGE>
)

target_link_libraries(ClipboardHistory
    PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Quick
        Qt6::QuickControls2
        Qt6::QuickDialogs2
        Qt6::Sql
)
if(WIN32)
    target_sources(ClipboardHistory PRIVATE
        src/platform/windows/windows_platform_controller.h
        src/platform/windows/windows_platform_controller.cpp
    )
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/resources/app_icon.rc.in"
        "${CMAKE_CURRENT_BINARY_DIR}/app_icon.rc"
        @ONLY
    )
    target_sources(ClipboardHistory PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/app_icon.rc")
    target_include_directories(ClipboardHistory PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/resources")
    target_link_libraries(ClipboardHistory PRIVATE Qt6::Network user32 gdi32 shell32 advapi32 dwmapi)
endif()

target_sources(ClipboardHistory PRIVATE resources/app_icons.qrc)

set_target_properties(ClipboardHistory PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE TRUE
    AUTORCC ON
)

include(CTest)
if(BUILD_TESTING)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test-scratch")
    foreach(test_name IN ITEMS history_repository_test image_store_test history_task_queue_test)
        add_executable(${test_name} "tests/${test_name}.cpp")
        target_include_directories(${test_name} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
        target_link_libraries(${test_name} PRIVATE Qt6::Core Qt6::Gui Qt6::Sql)
        add_test(NAME ${test_name} COMMAND ${test_name})
        set_tests_properties(${test_name} PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test-scratch")
    endforeach()
    target_sources(history_repository_test PRIVATE src/core/history/history_repository.cpp)
    target_sources(image_store_test PRIVATE src/core/history/image_store.cpp)
    target_sources(history_task_queue_test PRIVATE
        src/core/history/history_task_queue.cpp
        src/core/history/history_worker.cpp
        src/core/history/history_service.cpp
        src/core/history/history_repository.cpp
        src/core/history/image_store.cpp
        src/core/import/legacy_importer.cpp)
    set_tests_properties(history_task_queue_test PROPERTIES TIMEOUT 30)

    foreach(test_name IN ITEMS app_settings_test app_paths_test)
        add_executable(${test_name} "tests/${test_name}.cpp"
            src/core/settings/app_settings.cpp src/core/settings/ini_file.cpp)
        target_include_directories(${test_name} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
        target_link_libraries(${test_name} PRIVATE Qt6::Core Qt6::Gui Qt6::Sql)
        add_test(NAME ${test_name} COMMAND ${test_name})
        set_tests_properties(${test_name} PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test-scratch" TIMEOUT 30)
    endforeach()
    target_sources(app_paths_test PRIVATE src/core/settings/app_paths.cpp src/core/settings/storage_snapshot.cpp
        src/core/history/history_repository.cpp src/core/history/image_store.cpp resources/app_icons.qrc
        src/core/history/history_task_queue.cpp src/core/history/history_worker.cpp
        src/core/history/history_service.cpp src/core/import/legacy_importer.cpp)
    set_target_properties(app_paths_test PROPERTIES AUTORCC ON)
    add_test(NAME storage_backup_restore_test COMMAND app_paths_test --backup-restore)
    set_tests_properties(storage_backup_restore_test PROPERTIES
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test-scratch" TIMEOUT 30)

    find_package(Qt6 6.11 REQUIRED COMPONENTS Test)
    add_executable(history_search_field_test tests/history_search_field_test.cpp)
    target_link_libraries(history_search_field_test PRIVATE Qt6::Quick Qt6::Test)
    target_compile_definitions(history_search_field_test PRIVATE
        SEARCH_FIELD_QML="${CMAKE_CURRENT_SOURCE_DIR}/src/ui/HistorySearchField.qml")
    add_test(NAME history_search_field_test COMMAND history_search_field_test)
    set_tests_properties(history_search_field_test PROPERTIES TIMEOUT 20)

    add_executable(window_size_sync_test tests/window_size_sync_test.cpp)
    target_link_libraries(window_size_sync_test PRIVATE Qt6::Quick)
    target_compile_definitions(window_size_sync_test PRIVATE
        SETTINGS_WINDOW_QML="${CMAKE_CURRENT_SOURCE_DIR}/src/ui/SyncedSettingsWindow.qml")
    add_test(NAME window_size_sync_test COMMAND window_size_sync_test)
    set_tests_properties(window_size_sync_test PROPERTIES TIMEOUT 20)

    add_executable(history_image_preview_test tests/history_image_preview_test.cpp
        src/core/history/image_store.cpp)
    target_include_directories(history_image_preview_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(history_image_preview_test PRIVATE Qt6::Quick)
    target_compile_definitions(history_image_preview_test PRIVATE
        HISTORY_PREVIEW_QML="${CMAKE_CURRENT_SOURCE_DIR}/src/ui/HistoryImagePreview.qml")
    if(WIN32)
        target_link_libraries(history_image_preview_test PRIVATE psapi)
    endif()
    add_test(NAME history_image_preview_test COMMAND history_image_preview_test)
    add_test(NAME history_image_preview_hidpi_test COMMAND history_image_preview_test)
    set_tests_properties(history_image_preview_test history_image_preview_hidpi_test PROPERTIES
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test-scratch" TIMEOUT 45)
    set_tests_properties(history_image_preview_hidpi_test PROPERTIES ENVIRONMENT "HISTORY_PREVIEW_TEST_SCALE=2")
endif()

# Standalone synthetic benchmark: never links clipboard capture or app startup.
if(BUILD_TESTING AND WIN32)
    add_executable(isolated_benchmark tools/isolated_benchmark.cpp
        src/core/history/history_repository.cpp src/core/history/image_store.cpp)
    target_include_directories(isolated_benchmark PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    target_link_libraries(isolated_benchmark PRIVATE Qt6::Core Qt6::Gui Qt6::Sql Qt6::Quick psapi)
    target_compile_definitions(isolated_benchmark PRIVATE BENCHMARK_BUILD_TYPE="${CMAKE_BUILD_TYPE}")
    add_test(NAME isolated_benchmark_smoke COMMAND isolated_benchmark --smoke)
    set_tests_properties(isolated_benchmark_smoke PROPERTIES TIMEOUT 60 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

if(BUILD_TESTING)
 add_executable(storage_limits_test tests/storage_limits_test.cpp src/core/history/history_service.cpp src/core/history/history_repository.cpp src/core/history/image_store.cpp src/core/import/legacy_importer.cpp)
 target_include_directories(storage_limits_test PRIVATE src)
 target_link_libraries(storage_limits_test PRIVATE Qt6::Quick Qt6::Sql)
 add_test(NAME storage_limits_test COMMAND storage_limits_test)
 set_tests_properties(storage_limits_test PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test-scratch" TIMEOUT 45)
endif()
