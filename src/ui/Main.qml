import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window
import QtQuick.Shapes
import QtQuick.Dialogs


ApplicationWindow {
    id: window

    width: 600
    height: 660
    minimumWidth: resolutionLocked ? lockedWindowWidth : minimumWindowWidth
    maximumWidth: resolutionLocked ? lockedWindowWidth : maximumAllowedWindowWidth
    minimumHeight: resolutionLocked ? lockedWindowHeight : minimumWindowHeight
    maximumHeight: resolutionLocked ? lockedWindowHeight : maximumAllowedWindowHeight
    visible: !(Qt.platform.os === "windows" && Qt.application.arguments.indexOf("--startup") !== -1)
    flags: Qt.Window | Qt.FramelessWindowHint | (window.alwaysOnTop ? Qt.WindowStaysOnTopHint : 0)
    title: "剪切板历史"
    font.family: "Microsoft YaHei UI"
    font.pixelSize: 13
    color: "transparent"
    palette.window: window.page
    palette.windowText: window.textMain
    palette.base: window.inputSurface
    palette.alternateBase: window.rowSurface
    palette.text: window.textMain
    palette.button: window.tileSurface
    palette.buttonText: window.textMain
    palette.highlight: window.accent
    palette.highlightedText: window.onAccent
    palette.mid: window.line
    palette.placeholderText: window.textMuted
    onClosing: function(close) {
        window.commitPendingDelete()
        if (Qt.platform.os === "windows") {
            close.accepted = false
            window.requestClose()
        }
    }
    onActiveChanged: {
        if (!active && window.autoHideOnBlur && !window.alwaysOnTop
                && Qt.platform.os === "windows" && windowsPlatform.trayAvailable
                && !hotkeyErrorDialog.visible && !closeChoiceDialog.visible
                && !entryContextMenu.visible && !noteEditorDialog.visible
                && !(deleteDialogLoader.item && deleteDialogLoader.item.visible)
                && !(clearDialogLoader.item && clearDialogLoader.item.visible)
                && !(importDialogLoader.item && importDialogLoader.item.visible)) {
            window.commitPendingDelete()
            windowsPlatform.hideToTray()
        }
    }


    property string storageError: ""
    property bool storageErrorIsFailure: false
    property string pendingStorageDirectory: appPaths.currentDataDirectory
    property bool settingsPageVisible: false
    property bool pendingHotkeySettings: false
    onSettingsPageVisibleChanged: {
        if (settingsPageVisible) settingsPageLoader.active = true
        else {
            window.pendingHotkeySettings = false
            window.cancelHotkeyCapture()
        }
    }
    property string historyMessage: ""
    property string selectedCategory: "全部"
    property string hotkeyDraft: "Ctrl+Shift+V"
    property bool hotkeyCaptureActive: false
    property string legacyDatabasePath: ""
    property var expandedEntryId: 0
    property string imageMetadata: ""
    onExpandedEntryIdChanged: imageMetadata = ""
    property string expandedEntryText: ""
    property bool expandedEntryLoadFailed: false
    readonly property int windowSizeWidth: appSettings.windowSizeWidth
    readonly property int windowSizeHeight: appSettings.windowSizeHeight
    readonly property bool resolutionLocked: appSettings.resolutionLocked
    readonly property bool alwaysOnTop: appSettings.alwaysOnTop
    readonly property bool autoHideOnBlur: appSettings.autoHideOnBlur
    readonly property bool doubleClickToPaste: appSettings.doubleClickToPaste
    property bool suppressNextAutoPaste: false
    property var pendingDeleteEntryId: 0
    property bool geometryReady: false
    readonly property bool compactLayout: width < 540
    readonly property int minimumWindowWidth: 440
    readonly property int minimumWindowHeight: 460
    readonly property int maximumAllowedWindowWidth: Math.max(minimumWindowWidth,
        Math.min(3840, Screen.desktopAvailableWidth > 0 ? Screen.desktopAvailableWidth : 3840))
    readonly property int maximumAllowedWindowHeight: Math.max(minimumWindowHeight,
        Math.min(2160, Screen.desktopAvailableHeight > 0 ? Screen.desktopAvailableHeight : 2160))
    readonly property int lockedWindowWidth: Math.max(minimumWindowWidth,
        Math.min(maximumAllowedWindowWidth, windowSizeWidth))
    readonly property int lockedWindowHeight: Math.max(minimumWindowHeight,
        Math.min(maximumAllowedWindowHeight, windowSizeHeight))
    onWidthChanged: if (geometryReady && !resolutionLocked) windowSizeSaveTimer.restart()
    onHeightChanged: if (geometryReady && !resolutionLocked) windowSizeSaveTimer.restart()

    function showStatusMessage(message) {
        window.historyMessage = message
        if (message.length > 0)
            statusMessageTimer.restart()
        else
            statusMessageTimer.stop()
    }

    function commitPendingDelete() {
        pendingDeleteTimer.stop()
        if (window.pendingDeleteEntryId > 0) {
            const targetId = window.pendingDeleteEntryId
            window.pendingDeleteEntryId = 0
            historyModel.removeItemById(targetId)
        }
    }

    function undoPendingDelete() {
        pendingDeleteTimer.stop()
        if (window.pendingDeleteEntryId > 0) {
            window.pendingDeleteEntryId = 0
            window.showStatusMessage("已撤销删除。")
        }
    }

    function quickDelete(entryId, isFavorite) {
        if (isFavorite) {
            window.requestDelete(entryId)
            return
        }
        window.commitPendingDelete()
        if (window.expandedEntryId === entryId) {
            window.expandedEntryId = 0
            window.expandedEntryText = ""
            window.expandedEntryLoadFailed = false
        }
        window.pendingDeleteEntryId = entryId
        pendingDeleteTimer.restart()
    }

    function triggerCopyAt(index, copyOnly, plainText) {
        if (index < 0 || index >= clipList.count)
            return
        clipList.currentIndex = index
        window.suppressNextAutoPaste = !!copyOnly
        historyModel.copyItem(index, !!plainText)
    }

    function focusHistoryOnActivate() {
        window.settingsPageVisible = false
        clipList.currentIndex = 0
        clipList.positionViewAtBeginning()
        Qt.callLater(function() {
            searchField.forceActiveFocus()
            searchField.selectAll()
        })
    }

    function performClose(action) {
        window.commitPendingDelete()
        window.saveWindowResolution()
        if (action === "tray" && windowsPlatform.trayAvailable)
            windowsPlatform.hideToTray()
        else
            windowsPlatform.quit()
    }

    function requestClose() {
        window.commitPendingDelete()
        window.saveWindowResolution()
        if (Qt.platform.os !== "windows") {
            window.close()
            return
        }
        if (appSettings.closeAction !== "tray" && appSettings.closeAction !== "exit") {
            rememberCloseChoice.checked = false
            closeChoiceDialog.open()
        } else {
            window.performClose(appSettings.closeAction)
        }
    }

    function saveWindowResolution() {
        windowSizeSaveTimer.stop()
        if (!resolutionLocked) {
            appSettings.windowSizeWidth = Math.round(window.width)
            appSettings.windowSizeHeight = Math.round(window.height)
        }
    }

    function toggleEntry(entryId, kind) {
        if (window.expandedEntryId === entryId) {
            window.expandedEntryId = 0
            window.expandedEntryText = ""
            window.expandedEntryLoadFailed = false
            return
        }
        window.expandedEntryId = entryId
        window.expandedEntryText = ""
        window.expandedEntryLoadFailed = false
        if (kind !== "图片")
            historyModel.loadEntry(entryId)
        Qt.callLater(function() {
            if (window.expandedEntryId === entryId && clipList.currentItem && clipList.currentItem.entryId === entryId)
                clipList.positionViewAtIndex(clipList.currentIndex, ListView.Contain)
        })
    }

    function copySucceeded(message) {
        const copyOnly = window.suppressNextAutoPaste
        window.suppressNextAutoPaste = false
        if (appSettings.copyToast) {
            copyNotice.message = copyOnly ? "已仅复制到剪贴板。" : message
            copyNotice.show()
            noticeTimer.restart()
        }
        if (!copyOnly && Qt.platform.os === "windows" && appSettings.autoPasteIntoPreviousWindow
                && !windowsPlatform.pasteToPreviousWindow())
        {
            copyNotice.hide()
            window.showStatusMessage("已复制到剪贴板，但未能自动粘贴。")
        }
    }

    Window {
        id: copyNotice
        property string message
        transientParent: null
        flags: Qt.ToolTip | Qt.FramelessWindowHint | Qt.WindowDoesNotAcceptFocus | Qt.WindowTransparentForInput | Qt.WindowStaysOnTopHint
        color: "transparent"
        width: noticeText.implicitWidth + 36
        height: 38
        x: window.x + (window.width - width) / 2
        y: window.y + window.height - height - 48
        Rectangle {
            anchors.fill: parent
            radius: 18
            color: window.surface
            border.color: window.line
            Text {
                id: noticeText
                anchors.centerIn: parent
                text: copyNotice.message
                color: window.textMain
                font.pixelSize: 12
            }
        }
        Timer { id: noticeTimer; interval: 2000; onTriggered: copyNotice.hide() }
    }

    function refreshFilteredHistory() {
        window.commitPendingDelete()
        const kinds = { "文本": "text", "链接": "link", "文件": "path", "图片": "image", "收藏": "favorite" }
        clipList.currentIndex = 0
        historyModel.setFilter(searchField.text, kinds[selectedCategory] || "")
    }

    function openSettings() {
        window.pendingStorageDirectory = appPaths.pendingDataDirectory.length > 0
                ? appPaths.pendingDataDirectory : appPaths.currentDataDirectory
        window.storageError = ""
        if (!settingsWindow.initialPositionSet) {
            settingsWindow.x = Math.round(window.x + (window.width - settingsWindow.width) / 2)
            settingsWindow.y = Math.round(window.y + (window.height - settingsWindow.height) / 2)
            settingsWindow.initialPositionSet = true
        }
        window.settingsPageVisible = true
        if (settingsWindow.visibility === Window.Minimized) settingsWindow.showNormal()
        if (Qt.platform.os === "windows" && windowsPlatform.trayAvailable)
            windowsPlatform.hideToTray()
        settingsWindow.raise()
        settingsWindow.requestActivate()
    }

    function openClearDialog() {
        clearDialogLoader.active = true
        clearDialogLoader.item.open()
    }

    function openNoteEditor(entryId, currentNote) {
        noteEditorDialog.entryId = entryId
        noteEditorDialog.initialNote = currentNote || ""
        noteEditorDialog.open()
    }

    function kindIconName(kind) {
        const names = { "文本": "text", "链接": "link", "文件": "file", "图片": "image" }
        return names[kind] || "text"
    }

    function kindAccent(kind) {
        if (window.glassLight)
            return ({ "文本": "#047857", "链接": "#0369A1", "文件": "#7C3AED", "图片": "#B45309" })[kind] || window.accent
        return ({ "文本": "#49baff", "链接": "#38BDF8", "文件": "#A78BFA", "图片": "#F59E0B" })[kind] || window.accent
    }

    function kindTint(kind) {
        return Qt.alpha(window.kindAccent(kind), 0.14)
    }

    function capturedKeyName(key) {
        if ((key >= Qt.Key_A && key <= Qt.Key_Z) || (key >= Qt.Key_0 && key <= Qt.Key_9))
            return String.fromCharCode(key)
        if (key >= Qt.Key_F1 && key <= Qt.Key_F24)
            return "F" + (key - Qt.Key_F1 + 1)
        const names = {
            [Qt.Key_Space]: "Space", [Qt.Key_Tab]: "Tab", [Qt.Key_Return]: "Return",
            [Qt.Key_Enter]: "Enter", [Qt.Key_Escape]: "Esc", [Qt.Key_Insert]: "Ins",
            [Qt.Key_Delete]: "Del", [Qt.Key_Home]: "Home", [Qt.Key_End]: "End",
            [Qt.Key_PageUp]: "PgUp", [Qt.Key_PageDown]: "PgDown", [Qt.Key_Left]: "Left",
            [Qt.Key_Up]: "Up", [Qt.Key_Right]: "Right", [Qt.Key_Down]: "Down"
        }
        return names[key] || ""
    }

    function showHotkeyFailure(sequence, reason, detail) {
        window.historyMessage = reason
        hotkeyErrorDialog.failedSequence = sequence
        hotkeyErrorDialog.failureReason = reason
        hotkeyErrorDialog.recoveryDetail = detail
        // Startup may hide the window after tray initialization; open after that completes.
        Qt.callLater(function() {
            if (!window.visible && !window.settingsPageVisible && Qt.platform.os === "windows")
                windowsPlatform.showWindow()
            hotkeyErrorDialog.open()
        })
    }

    function failCapturedHotkey(sequence, reason) {
        const previous = window.hotkeyDraft
        const restored = windowsPlatform.globalHotkey === previous
                || windowsPlatform.setGlobalHotkey(previous)
        const detail = restored
                ? (previous.length > 0 ? "继续使用原快捷键：" + previous : "当前未启用全局快捷键，可通过托盘显示窗口。")
                : "原快捷键“" + previous + "”也无法恢复：" + windowsPlatform.lastError
        window.hotkeyCaptureActive = false
        settingsPageLoader.item.hotkeyControl.focus = false
        window.showHotkeyFailure(sequence, reason, detail)
    }

    function openHotkeySettings() {
        window.pendingHotkeySettings = true
        window.openSettings()
        if (settingsPageLoader.status === Loader.Ready)
            Qt.callLater(settingsPageLoader.item.focusHotkeySettings)
    }

    function requestDelete(entryId) {
        deleteDialogLoader.active = true
        deleteDialogLoader.item.entryId = entryId
        deleteDialogLoader.item.open()
    }

    function openImportDialog() {
        importDialogLoader.active = true
        importDialogLoader.item.open()
    }

    function applyCapturedHotkey(key, modifiers) {
        if ([Qt.Key_Control, Qt.Key_Shift, Qt.Key_Alt, Qt.Key_Meta, Qt.Key_AltGr].indexOf(key) >= 0)
            return
        const keyName = window.capturedKeyName(key)
        if (keyName.length === 0) {
            window.failCapturedHotkey("", "该按键不受支持，请按字母、数字、F1–F24 或方向/编辑键。")
            return
        }
        const parts = []
        if (modifiers & Qt.ControlModifier) parts.push("Ctrl")
        if (modifiers & Qt.AltModifier) parts.push("Alt")
        if (modifiers & Qt.ShiftModifier) parts.push("Shift")
        if (modifiers & Qt.MetaModifier) parts.push("Meta")
        if (parts.length === 0) {
            window.failCapturedHotkey(keyName, "全局快捷键至少需要一个 Ctrl、Alt、Shift 或 Windows 修饰键。")
            return
        }
        parts.push(keyName)
        const sequence = parts.join("+")
        if (windowsPlatform.setGlobalHotkey(sequence)) {
            appSettings.globalHotkey = windowsPlatform.globalHotkey
            if (appSettings.globalHotkey !== windowsPlatform.globalHotkey) {
                window.failCapturedHotkey(sequence, "无法保存快捷键设置。")
                return
            }
            window.hotkeyDraft = windowsPlatform.globalHotkey
            window.hotkeyCaptureActive = false
            settingsPageLoader.item.hotkeyControl.focus = false
            window.historyMessage = "全局快捷键已更新。"
        } else {
            window.failCapturedHotkey(sequence, windowsPlatform.lastError)
        }
    }

    function beginHotkeyCapture() {
        if (!settingsPageLoader.item) {
            window.openHotkeySettings()
            return
        }
        window.hotkeyDraft = appSettings.globalHotkey
        window.hotkeyCaptureActive = true
        if (windowsPlatform.globalHotkey.length > 0 && !windowsPlatform.setGlobalHotkey("")) {
            window.hotkeyCaptureActive = false
            window.showHotkeyFailure(window.hotkeyDraft, windowsPlatform.lastError,
                "无法开始录制快捷键，请重试。")
            return
        }
        settingsPageLoader.item.hotkeyControl.forceActiveFocus()
    }

    function cancelHotkeyCapture() {
        if (!window.hotkeyCaptureActive)
            return
        const previous = window.hotkeyDraft
        const restored = windowsPlatform.globalHotkey === previous
                || windowsPlatform.setGlobalHotkey(previous)
        window.hotkeyCaptureActive = false
        if (!restored)
            window.showHotkeyFailure(previous, windowsPlatform.lastError,
                "取消录制后未能恢复原快捷键，可通过托盘显示窗口并重新设置。")
    }

    function applyStartWithWindows(enabled) {
        if (!windowsPlatform.setAutoStartEnabled(enabled)) {
            window.historyMessage = windowsPlatform.lastError
            return false
        }
        appSettings.startWithWindows = enabled
        if (appSettings.startWithWindows !== enabled) {
            if (!windowsPlatform.setAutoStartEnabled(appSettings.startWithWindows))
                window.showStatusMessage(windowsPlatform.lastError)
            return false
        }
        window.historyMessage = enabled ? "已启用 Windows 开机启动。" : "已关闭 Windows 开机启动。"
        return true
    }

    readonly property bool glassLight: appSettings.glassTextMode === "light"
    readonly property color page: appSettings.glassBaseColor
    readonly property color surface: glassLight ? "#f7f9fd" : "#202838"
    readonly property color sidebarSurface: glassLight ? "#40ffffff" : "#20000000"
    readonly property color cardSurface: glassLight ? "#70ffffff" : "#0fffffff"
    readonly property color rowSurface: "transparent"
    readonly property color line: glassLight ? "#200f172a" : "#19ffffff"
    readonly property color textMain: glassLight ? "#111827" : "#f1f5fc"
    readonly property color textMuted: glassLight ? "#475569" : "#b0bbcc"
    readonly property color accent: glassLight ? "#2563eb" : "#509cff"
    readonly property color selectedRow: Qt.alpha(accent, glassLight ? 0.13 : 0.22)
    readonly property color inputSurface: glassLight ? "#d9ffffff" : "#6309111c"
    readonly property color tileSurface: glassLight ? "#85ffffff" : "#14ffffff"
    readonly property color tagSurface: glassLight ? "#160f172a" : "#1cffffff"
    readonly property color dangerColor: glassLight ? "#B62338" : "#FF9198"
    readonly property color dangerSurface: glassLight ? "#FFE2E4" : "#492431"
    readonly property color favoriteColor: glassLight ? "#A35C00" : "#FFD16A"
    readonly property color onAccent: Qt.rgba(1, 1, 1, 1)
    property var glassPreviewValues: ({})

    component WindowGlass: LiquidGlassBackground {
        objectName: "glassMaterial"
        required property var host
        readonly property bool dark: !window.glassLight
        anchors.fill: parent
        baseColor: appSettings.glassBaseColor
        primaryColor: appSettings.glassPrimaryColor
        blendColor: appSettings.glassBlendColor
        strength: window.glassPreviewValues.glassGradientStrength ?? appSettings.glassGradientStrength
        angle: window.glassPreviewValues.glassGradientAngle ?? appSettings.glassGradientAngle
        opacityPercent: window.glassPreviewValues.glassOpacity ?? appSettings.glassOpacity
        function refresh() {
            backdropActive = Qt.platform.os === "windows" && host.visible
                    && windowsPlatform.enableGlass(host, dark)
        }
        Component.onCompleted: Qt.callLater(refresh)
        onDarkChanged: Qt.callLater(refresh)
        Connections {
            target: host
            function onVisibleChanged() { Qt.callLater(refresh) }
            function onFlagsChanged() { Qt.callLater(refresh) }
        }
    }

    Connections {
        target: appSettings
        function onWriteFailed(message) { window.showStatusMessage(message) }
    }

    Component.onCompleted: {
        window.width = window.lockedWindowWidth
        window.height = window.lockedWindowHeight
        window.geometryReady = true
        windowSizeSaveTimer.stop()

        if (Qt.platform.os === "windows") {
            window.hotkeyDraft = appSettings.globalHotkey
            if (appPaths.allowsSystemStartup && appSettings.startWithWindows
                    && !windowsPlatform.setAutoStartEnabled(true))
                window.historyMessage = windowsPlatform.lastError
        }
    }

    Connections {
        target: Qt.platform.os === "windows" ? windowsPlatform : null
        function onActivationRequested() {
            window.focusHistoryOnActivate()
        }
        function onSettingsRequested() {
            window.openSettings()
        }
        function onPinToggleRequested() {
            const onTop = !window.alwaysOnTop
            appSettings.alwaysOnTop = onTop
            if (window.alwaysOnTop === onTop)
                window.showStatusMessage(onTop ? "窗口已置顶。" : "已取消窗口置顶。")
        }
        function onLastErrorChanged() {
            if (windowsPlatform.lastError.length > 0)
                window.showStatusMessage(windowsPlatform.lastError)
        }
        function onGlobalHotkeyChanged() {
            if (!window.hotkeyCaptureActive)
                window.hotkeyDraft = windowsPlatform.globalHotkey
        }
        function onTrayAvailableChanged() {
            if (windowsPlatform.trayAvailable && !window.hotkeyCaptureActive) {
                const sequence = window.hotkeyDraft
                if (!windowsPlatform.setGlobalHotkey(sequence))
                    window.showHotkeyFailure(sequence, windowsPlatform.lastError,
                        "启动时未能启用快捷键，可修改组合键；暂时可通过托盘显示窗口。")
            }
        }
    }

    Connections {
        target: historyModel
        function onImageMetadataReady(id, description) {
            if (window.expandedEntryId === id)
                window.imageMetadata = description
        }
        function onCopyFailed() {
            window.suppressNextAutoPaste = false
            window.showStatusMessage("复制失败，请重试。")
        }
        function onCopySourceMissing() {
            window.suppressNextAutoPaste = false
            window.showStatusMessage("源文件已不存在，无法复制到剪贴板。")
        }
        function onCopyContentReady(kind, content) { window.copySucceeded("已复制到剪贴板。") }
        function onCopyImageReady(image) { window.copySucceeded("已复制图片到剪贴板。") }
        function onEntryContentLoaded(entryId, kind, content) {
            if (window.expandedEntryId === entryId)
                window.expandedEntryText = content
        }
        function onEntryContentLoadFailed(entryId) {
            if (window.expandedEntryId === entryId)
                window.expandedEntryLoadFailed = true
        }
        function onRetentionFailed() { window.showStatusMessage("自动清理失败，将在下一次检查时重试。") }
        function onRetentionCompleted(removedCount, cleanupPending) {
            window.showStatusMessage("已自动清理 " + removedCount + " 条非收藏记录。"
                    + (cleanupPending ? "部分图片文件未能清理。" : ""))
        }
        function onMutationFailed() { window.showStatusMessage("操作失败，请重试。") }
        function onMutationCompleted(cleanupPending) {
            window.showStatusMessage(cleanupPending ? "记录已更新，但有图片文件未能清理。" : "历史记录已更新。")
        }
        function onNoteSaveFinished(id, success) {
            window.showStatusMessage(success ? "备注已保存。" : "备注保存失败，请重试。")
        }
        function onLegacyImportFailed() { window.showStatusMessage("旧历史导入失败，请检查数据库和 images 文件夹。") }
        function onLegacyImportCompleted(importedRows, alreadyImportedRows, skippedRows, cleanupPending) {
            window.showStatusMessage("导入完成：新增 " + importedRows + " 条，已存在 "
                    + alreadyImportedRows + " 条，跳过 " + skippedRows + " 条"
                    + (cleanupPending ? "；有图片文件未能清理。" : "。"))
        }
    }

    Connections {
        target: clipboardCapture
        function onRecordFailed(result) { window.showStatusMessage("保存剪贴板内容失败。") }
        function onInitializationFailed(status) { window.showStatusMessage("历史数据库初始化失败。") }
    }

    Timer {
        id: windowSizeSaveTimer
        interval: 250
        repeat: false
        onTriggered: window.saveWindowResolution()
    }

    Timer {
        id: statusMessageTimer
        interval: 3500
        repeat: false
        onTriggered: window.historyMessage = ""
    }

    Timer {
        id: pendingDeleteTimer
        interval: 4500
        repeat: false
        onTriggered: window.commitPendingDelete()
    }

    Shortcut {
        sequence: "Ctrl+F"
        enabled: !window.settingsPageVisible && !window.hotkeyCaptureActive
        onActivated: {
            searchField.forceActiveFocus()
            searchField.selectAll()
        }
    }

    Shortcut {
        sequence: "Ctrl+,"
        enabled: !window.hotkeyCaptureActive
        onActivated: window.settingsPageVisible ? (window.settingsPageVisible = false) : window.openSettings()
    }

    Shortcut {
        sequence: "Escape"
        enabled: !window.hotkeyCaptureActive
                 && !hotkeyErrorDialog.visible && !closeChoiceDialog.visible
                 && !entryContextMenu.visible && !noteEditorDialog.visible
                 && !(deleteDialogLoader.item && deleteDialogLoader.item.visible)
                 && !(clearDialogLoader.item && clearDialogLoader.item.visible)
                 && !(importDialogLoader.item && importDialogLoader.item.visible)
        onActivated: {
            if (window.settingsPageVisible) {
                window.settingsPageVisible = false
                return
            }
            if (searchField.text.length > 0) {
                searchField.text = ""
                window.refreshFilteredHistory()
                return
            }
            if (window.expandedEntryId !== 0) {
                window.expandedEntryId = 0
                window.expandedEntryText = ""
                window.expandedEntryLoadFailed = false
                return
            }
            if (Qt.platform.os === "windows" && windowsPlatform.trayAvailable) {
                window.commitPendingDelete()
                windowsPlatform.hideToTray()
            }
        }
    }

    Shortcut { sequence: "Alt+1"; enabled: !window.settingsPageVisible && !window.hotkeyCaptureActive; onActivated: window.triggerCopyAt(0, false) }
    Shortcut { sequence: "Alt+2"; enabled: !window.settingsPageVisible && !window.hotkeyCaptureActive; onActivated: window.triggerCopyAt(1, false) }
    Shortcut { sequence: "Alt+3"; enabled: !window.settingsPageVisible && !window.hotkeyCaptureActive; onActivated: window.triggerCopyAt(2, false) }
    Shortcut { sequence: "Alt+4"; enabled: !window.settingsPageVisible && !window.hotkeyCaptureActive; onActivated: window.triggerCopyAt(3, false) }
    Shortcut { sequence: "Alt+5"; enabled: !window.settingsPageVisible && !window.hotkeyCaptureActive; onActivated: window.triggerCopyAt(4, false) }
    Shortcut { sequence: "Alt+6"; enabled: !window.settingsPageVisible && !window.hotkeyCaptureActive; onActivated: window.triggerCopyAt(5, false) }
    Shortcut { sequence: "Alt+7"; enabled: !window.settingsPageVisible && !window.hotkeyCaptureActive; onActivated: window.triggerCopyAt(6, false) }
    Shortcut { sequence: "Alt+8"; enabled: !window.settingsPageVisible && !window.hotkeyCaptureActive; onActivated: window.triggerCopyAt(7, false) }
    Shortcut { sequence: "Alt+9"; enabled: !window.settingsPageVisible && !window.hotkeyCaptureActive; onActivated: window.triggerCopyAt(8, false) }

    Menu {
        id: entryContextMenu
        objectName: "entryContextMenu"
        property int targetIndex: -1
        property var targetEntryId: 0
        property string targetKind: ""
        property string targetText: ""
        property url targetImageUrl: ""
        property string targetNote: ""
        property bool targetFavorite: false
        property bool targetCanExpand: false
        property bool targetExpanded: false
        property bool targetSourceMissing: false

        background: Rectangle {
            implicitWidth: 196
            radius: 10
            color: window.surface
            border.color: window.line
        }

        component ContextMenuItem: MenuItem {
            id: ctxItem
            implicitHeight: 34
            contentItem: Text {
                text: ctxItem.text
                color: ctxItem.enabled ? (ctxItem.highlighted ? window.accent : window.textMain) : window.textMuted
                font.pixelSize: 12
                verticalAlignment: Text.AlignVCenter
                leftPadding: 10
                rightPadding: 10
            }
            background: Rectangle {
                radius: 6
                color: ctxItem.highlighted ? window.selectedRow : "transparent"
            }
        }

        ContextMenuItem {
            text: appSettings.autoPasteIntoPreviousWindow ? "复制并粘贴　(Enter)" : "复制到剪贴板　(Enter)"
            enabled: !entryContextMenu.targetSourceMissing
            onTriggered: window.triggerCopyAt(entryContextMenu.targetIndex, false)
        }
        ContextMenuItem {
            text: "仅复制到剪贴板　(Shift+Enter)"
            visible: appSettings.autoPasteIntoPreviousWindow
            height: visible ? implicitHeight : 0
            enabled: !entryContextMenu.targetSourceMissing
            onTriggered: window.triggerCopyAt(entryContextMenu.targetIndex, true)
        }
        ContextMenuItem {
            text: entryContextMenu.targetExpanded ? "收起完整内容　(Space)" : "展开完整内容　(Space)"
            visible: entryContextMenu.targetCanExpand || entryContextMenu.targetExpanded
            height: visible ? implicitHeight : 0
            onTriggered: window.toggleEntry(entryContextMenu.targetEntryId, entryContextMenu.targetKind)
        }
        ContextMenuItem {
            text: "在浏览器中打开"
            visible: entryContextMenu.targetKind === "链接" && Qt.platform.os === "windows"
            height: visible ? implicitHeight : 0
            onTriggered: {
                if (!windowsPlatform.openExternalLink(entryContextMenu.targetText))
                    window.showStatusMessage("无法打开该链接。")
            }
        }
        ContextMenuItem {
            text: "用默认软件打开图片"
            visible: entryContextMenu.targetKind === "图片" && Qt.platform.os === "windows"
            height: visible ? implicitHeight : 0
            onTriggered: {
                if (!windowsPlatform.openImageInDefaultApp(entryContextMenu.targetImageUrl))
                    window.showStatusMessage("图片文件不存在或无法打开。")
            }
        }
        ContextMenuItem {
            text: "在资源管理器中显示"
            visible: entryContextMenu.targetKind === "文件" && !entryContextMenu.targetSourceMissing && Qt.platform.os === "windows"
            height: visible ? implicitHeight : 0
            onTriggered: {
                if (!windowsPlatform.revealFileInExplorer(entryContextMenu.targetText))
                    window.showStatusMessage("无法在资源管理器中定位该文件。")
            }
        }
        ContextMenuItem {
            text: "仅复制路径文本"
            visible: entryContextMenu.targetKind === "文件" && Qt.platform.os === "windows"
            height: visible ? implicitHeight : 0
            onTriggered: {
                if (windowsPlatform.copyPlainText(entryContextMenu.targetText))
                    window.showStatusMessage("已复制文件路径文本。")
            }
        }
        ContextMenuItem {
            text: entryContextMenu.targetNote.length > 0 ? "编辑备注　(F2)" : "添加备注　(F2)"
            onTriggered: window.openNoteEditor(entryContextMenu.targetEntryId, entryContextMenu.targetNote)
        }
        ContextMenuItem {
            text: entryContextMenu.targetFavorite ? "取消收藏" : "加入收藏"
            onTriggered: historyModel.setFavorite(entryContextMenu.targetIndex, !entryContextMenu.targetFavorite)
        }
        ContextMenuItem {
            text: "删除此记录　(Del)"
            onTriggered: window.quickDelete(entryContextMenu.targetEntryId, entryContextMenu.targetFavorite)
        }
    }

    Item {
        id: contentArea
        anchors.fill: parent
    }

    WindowGlass { host: window; z: -1 }
    MouseArea {
        z: 1
        width: parent.width
        y: 5
        height: 7
        Accessible.name: "拖动窗口"
        onPressed: window.startSystemMove()
    }

    ColumnLayout {
        id: historyPage
        x: contentArea.x
        y: contentArea.y
        width: contentArea.width
        height: contentArea.height
        spacing: 0


        Rectangle {
            visible: clipboardCapture.paused
            Layout.fillWidth: true
            Layout.preferredHeight: visible ? 34 : 0
            color: Qt.rgba(window.favoriteColor.r, window.favoriteColor.g, window.favoriteColor.b, 0.14)
            Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; height: 1; color: window.line }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                spacing: 8
                Text {
                    Layout.fillWidth: true
                    text: "剪贴板监听已暂停，新复制的内容不会被记录。"
                    color: window.textMain
                    font.pixelSize: 11
                    elide: Text.ElideRight
                }
                ToolButton {
                    implicitHeight: 24
                    padding: 6
                    contentItem: Text {
                        text: "恢复监听"
                        color: window.accent
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                    }
                    background: Rectangle {
                        radius: 6
                        color: parent.hovered ? window.selectedRow : "transparent"
                    }
                    onClicked: {
                        clipboardCapture.setPaused(false)
                        window.showStatusMessage("已恢复剪贴板监听。")
                    }
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 13
            Layout.rightMargin: 13
            Layout.bottomMargin: 7
            spacing: 0

            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 49
                spacing: 3
            TextField {
                id: searchField
                readonly property string syntaxHint: {
                    const match = /^(note:|literal:|(?:type:(?:text|link|path|image)|is:favorite)(?= |$))/i.exec(text.trim())
                    return match ? match[1] : ""
                }
                Layout.fillWidth: true
                Layout.preferredHeight: 40
                placeholderText: "搜索历史、note:备注、type:image、is:favorite…"
                onTextEdited: searchTimer.restart()
                leftPadding: 26
                rightPadding: syntaxHint.length > 0 ? 116 : 34
                font.pixelSize: 13
                color: window.textMain
                placeholderTextColor: window.textMuted
                selectionColor: window.accent
                selectedTextColor: window.onAccent
                Accessible.name: "搜索历史记录"
                Keys.onDownPressed: {
                    if (clipList.count > 0) {
                        clipList.forceActiveFocus()
                        if (clipList.currentIndex < 0)
                            clipList.currentIndex = 0
                        else if (clipList.currentIndex + 1 < clipList.count)
                            clipList.currentIndex += 1
                    }
                }
                Keys.onReturnPressed: function(event) {
                    if (clipList.count > 0)
                        window.triggerCopyAt(clipList.currentIndex >= 0 ? clipList.currentIndex : 0,
                                             (event.modifiers & Qt.ShiftModifier) !== 0, (event.modifiers & Qt.ControlModifier) !== 0)
                }
                Keys.onEnterPressed: function(event) {
                    if (clipList.count > 0)
                        window.triggerCopyAt(clipList.currentIndex >= 0 ? clipList.currentIndex : 0,
                                             (event.modifiers & Qt.ShiftModifier) !== 0, (event.modifiers & Qt.ControlModifier) !== 0)
                }
                Keys.onEscapePressed: {
                    if (text.length > 0) {
                        text = ""
                        window.refreshFilteredHistory()
                    } else if (Qt.platform.os === "windows" && windowsPlatform.trayAvailable) {
                        window.commitPendingDelete()
                        windowsPlatform.hideToTray()
                    }
                }
                background: Rectangle {
                    color: "transparent"
                    VectorIcon {
                        anchors.left: parent.left
                        anchors.leftMargin: 1
                        anchors.verticalCenter: parent.verticalCenter
                        iconName: "search"
                        iconSize: 15
                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -5
                            cursorShape: Qt.SizeAllCursor
                            onPressed: window.startSystemMove()
                        }
                        iconColor: searchField.activeFocus ? window.accent : window.textMuted
                    }
                    ToolButton {
                        visible: searchField.text.length > 0
                        anchors.right: parent.right
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        implicitWidth: 24
                        implicitHeight: 24
                        padding: 0
                        Accessible.name: "清空搜索关键词"
                        contentItem: Item {
                            VectorIcon {
                                anchors.centerIn: parent
                                iconName: "close"
                                iconSize: 12
                                iconColor: parent.parent.hovered ? window.textMain : window.textMuted
                            }
                        }
                        background: Rectangle {
                            radius: 6
                            color: parent.hovered ? window.tileSurface : "transparent"
                        }
                        onClicked: {
                            searchField.text = ""
                            window.refreshFilteredHistory()
                            searchField.forceActiveFocus()
                        }
                    }
                    Rectangle {
                        visible: searchField.syntaxHint.length > 0
                        anchors.right: parent.right
                        anchors.rightMargin: searchField.text.length > 0 ? 36 : 8
                        anchors.verticalCenter: parent.verticalCenter
                        width: syntaxText.implicitWidth + 12
                        height: 20
                        radius: 6
                        color: window.selectedRow
                        Text {
                            id: syntaxText
                            anchors.centerIn: parent
                            text: searchField.syntaxHint
                            font.pixelSize: 10
                            color: window.accent
                        }
                    }

                }
            }
            Rectangle { Layout.preferredWidth: 1; Layout.preferredHeight: 28; color: window.line }
            Repeater {
                model: ["pause", "pin", "settings", "close"]
                delegate: ToolButton {
                    required property string modelData
                    Layout.preferredWidth: 28
                    Layout.preferredHeight: 28
                    padding: 0
                    Accessible.name: modelData === "pause" ? (clipboardCapture.paused ? "恢复监听" : "暂停监听")
                                     : modelData === "pin" ? "切换置顶" : modelData === "settings" ? "设置" : "关闭"
                    ToolTip.visible: hovered
                    ToolTip.text: Accessible.name
                    contentItem: Item {
                      VectorIcon {
                        anchors.centerIn: parent
                        iconName: modelData === "pause" && clipboardCapture.paused ? "play" : modelData
                        iconSize: 14
                        iconColor: modelData === "pin" && window.alwaysOnTop ? window.accent : window.textMuted
                      }
                    }
                    background: Rectangle { radius: 7; color: parent.hovered || (modelData === "pin" && window.alwaysOnTop) ? window.selectedRow : "transparent" }
                    onClicked: {
                        if (modelData === "pause") clipboardCapture.setPaused(!clipboardCapture.paused)
                        else if (modelData === "pin") appSettings.alwaysOnTop = !appSettings.alwaysOnTop
                        else if (modelData === "settings") window.openSettings()
                        else window.requestClose()
                    }
                }
            }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: -12
                Layout.rightMargin: -12
                Layout.preferredHeight: 1
                color: window.line
            }
            LiquidGlassSegmentBar {
                Layout.topMargin: 8
                Layout.fillWidth: true
                Layout.preferredHeight: 35
                themeTokens: window
                currentCategory: window.selectedCategory
                onCategorySelected: function(category) {
                    window.selectedCategory = category
                    window.refreshFilteredHistory()
                }
            }


        }


        Timer {
            id: searchTimer
            interval: 180
            repeat: false
            onTriggered: window.refreshFilteredHistory()
        }

        ListView {
            id: clipList
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: historyModel
            cacheBuffer: 0 // Avoid cancelling incubating offscreen delegates after a filter reset.
            leftMargin: 9
            rightMargin: 9
            Layout.topMargin: 2
            Layout.bottomMargin: 0
            spacing: 0
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
            WheelHandler {
                target: null
                enabled: !clipList.currentItem || !clipList.currentItem.innerScrollHovered
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onWheel: function(event) {
                    const delta = event.pixelDelta.y !== 0 ? event.pixelDelta.y : event.angleDelta.y / 2
                    const minimum = clipList.originY - clipList.topMargin
                    const maximum = Math.max(minimum,
                        clipList.originY + clipList.contentHeight - clipList.height + clipList.bottomMargin)
                    clipList.cancelFlick()
                    clipList.contentY = Math.max(minimum, Math.min(maximum, clipList.contentY - delta))
                    event.accepted = true
                }
            }
            keyNavigationEnabled: true
            Keys.onUpPressed: function(event) {
                if (currentIndex <= 0) {
                    searchField.forceActiveFocus()
                    event.accepted = true
                } else {
                    decrementCurrentIndex()
                    event.accepted = true
                }
            }
            Keys.onReturnPressed: function(event) {
                window.triggerCopyAt(currentIndex, (event.modifiers & Qt.ShiftModifier) !== 0, (event.modifiers & Qt.ControlModifier) !== 0)
            }
            Keys.onEnterPressed: function(event) {
                window.triggerCopyAt(currentIndex, (event.modifiers & Qt.ShiftModifier) !== 0, (event.modifiers & Qt.ControlModifier) !== 0)
            }
            Keys.onSpacePressed: {
                if (currentItem && (currentItem.canExpand || currentItem.expanded))
                    window.toggleEntry(currentItem.entryId, currentItem.kind)
            }
            Keys.onDeletePressed: {
                if (currentItem)
                    window.quickDelete(currentItem.entryId, currentItem.favorite)
            }
            Keys.onPressed: function(event) {
                if (event.key === Qt.Key_F2 && currentItem) {
                    event.accepted = true
                    window.openNoteEditor(currentItem.entryId, currentItem.note)
                }
            }

            delegate: Rectangle {
                id: entryCard
                required property string clipText
                required property string kind
                required property url imageUrl
                required property string time
                required property string uses
                required property string symbol
                required property bool favorite
                required property bool expandable
                required property bool sourceMissing
                required property string note
                required property int index
                required property var entryId

                readonly property bool expanded: window.expandedEntryId === entryId
                readonly property bool innerScrollHovered: expanded && (kind === "图片"
                    ? imageHover.hovered && imageScroll.interactive
                    : textHover.hovered && expandedText.implicitHeight > expandedTextScroll.height)
                readonly property bool expandedImage: expanded && kind === "图片"
                onExpandedImageChanged: if (expandedImage) historyModel.requestImageMetadata(entryId, imageUrl)
                readonly property bool canExpand: kind === "图片"
                    ? imagePreview.status === Image.Ready && (imagePreview.tallPreview || imagePreview.implicitWidth > imagePreview.width || imagePreview.implicitHeight > previewLimit)
                    : expandable || entryTitle.truncated || clipText.includes("\n")
                readonly property int previewLimit: imagePreview.tallPreview ? 96 : 86
                readonly property bool showActions: !compactRow || cardHover.hovered || entryCard.ListView.isCurrentItem
                readonly property int actionSpace: 134
                readonly property bool compactRow: !expanded
                readonly property bool pendingRemoved: window.pendingDeleteEntryId === entryId

                visible: !pendingRemoved
                width: clipList.width - clipList.leftMargin - clipList.rightMargin
                height: pendingRemoved ? 0 : Math.max(entryLayout.implicitHeight, compactRow ? 26 : 0) + 18
                color: "transparent"
                border.color: "transparent"
                Accessible.role: Accessible.Button
                Accessible.name: "复制 " + kind + "：" + clipText
                focus: ListView.isCurrentItem

                Rectangle {
                    anchors.fill: parent
                    radius: 10
                    color: entryCard.ListView.isCurrentItem ? window.selectedRow
                           : cardHover.hovered ? window.tileSurface : "transparent"
                    border.color: entryCard.ListView.isCurrentItem ? Qt.alpha(window.accent, 0.40)
                                  : cardHover.hovered ? window.line : "transparent"
                }
                Rectangle {
                    visible: !entryCard.showActions
                    anchors.left: parent.left
                    anchors.leftMargin: 43
                    anchors.right: parent.right
                    anchors.rightMargin: 12
                    anchors.bottom: parent.bottom
                    height: 1
                    color: window.line
                }
                Rectangle {
                    visible: kind === "图片"
                    x: 11; y: 10
                    width: 22; height: 22; radius: 6
                    color: window.kindTint(kind)
                    VectorIcon {
                        anchors.centerIn: parent
                        iconName: "image"
                        iconSize: 14
                        iconColor: window.kindAccent(kind)
                    }
                }

                HoverHandler { id: cardHover }

                TapHandler {
                    acceptedButtons: Qt.LeftButton
                    onTapped: {
                        clipList.currentIndex = index
                        if (!appSettings.doubleClickToPaste && (!expanded || kind === "图片"))
                            window.triggerCopyAt(index, false)
                    }
                    onDoubleTapped: {
                        clipList.currentIndex = index
                        if (appSettings.doubleClickToPaste && (!expanded || kind === "图片"))
                            window.triggerCopyAt(index, false)
                    }
                }

                function openContextMenu(localPoint) {
                    clipList.currentIndex = index
                    entryContextMenu.targetIndex = index
                    entryContextMenu.targetEntryId = entryId
                    entryContextMenu.targetKind = kind
                    entryContextMenu.targetText = clipText
                    entryContextMenu.targetImageUrl = imageUrl
                    entryContextMenu.targetNote = note
                    entryContextMenu.targetFavorite = favorite
                    entryContextMenu.targetCanExpand = canExpand
                    entryContextMenu.targetExpanded = expanded
                    entryContextMenu.targetSourceMissing = sourceMissing
                    const position = entryCard.mapToItem(window.contentItem,
                        localPoint ? localPoint.x : entryCard.width / 2,
                        localPoint ? localPoint.y : entryCard.height / 2)
                    entryContextMenu.x = Math.max(0, Math.min(position.x, window.width - 196))
                    entryContextMenu.y = Math.max(0, Math.min(position.y, window.height - entryContextMenu.implicitHeight))
                    entryContextMenu.popup()
                }

                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.RightButton
                    onClicked: function(mouse) { entryCard.openContextMenu(Qt.point(mouse.x, mouse.y)) }
                }

                ColumnLayout {
                    id: entryLayout
                    anchors.fill: parent
                    anchors.leftMargin: 11
                    anchors.rightMargin: entryCard.compactRow ? entryCard.actionSpace : 11
                    anchors.topMargin: 9
                    anchors.bottomMargin: 9
                    spacing: 4

                    RowLayout {
                        id: entryHeader
                        visible: !expanded && kind !== "图片"
                        Layout.fillWidth: true
                        spacing: 10

                        Rectangle {
                            Layout.preferredWidth: 22
                            Layout.preferredHeight: 22
                            Layout.alignment: Qt.AlignVCenter
                            Layout.topMargin: 1
                            radius: 6
                            color: window.kindTint(kind)
                            VectorIcon {
                                anchors.centerIn: parent
                                iconName: window.kindIconName(kind)
                                iconSize: 14
                                iconColor: window.kindAccent(kind)
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 3
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6
                                Text {
                                    id: entryTitle
                                    Layout.fillWidth: true
                                    text: clipText
                                    textFormat: Text.PlainText
                                    color: window.textMain
                                    font.pixelSize: 13
                                    font.family: kind === "文件" || kind === "链接" ? "Consolas" : window.font.family
                                    font.weight: Font.DemiBold
                                    wrapMode: Text.NoWrap
                                    elide: Text.ElideRight
                                    maximumLineCount: 1
                                }

                            }
                            RowLayout {
                                visible: uses.length > 0 || sourceMissing
                                spacing: 8
                                Text {
                                    visible: uses.length > 0
                                    text: uses
                                    color: window.textMuted
                                    font.pixelSize: 11
                                }
                                Text {
                                    visible: sourceMissing
                                    text: "源文件已不存在"
                                    color: window.dangerColor
                                    font.pixelSize: 11
                                    Accessible.role: Accessible.AlertMessage
                                }
                            }
                        }
                    }

                    RowLayout {
                        visible: expanded && kind !== "图片"
                        Layout.fillWidth: true
                        spacing: 10
                        Rectangle {
                            Layout.preferredWidth: 22
                            Layout.preferredHeight: 22
                            Layout.alignment: Qt.AlignTop
                            radius: 6
                            color: window.kindTint(kind)
                            VectorIcon {
                                anchors.centerIn: parent
                                iconName: window.kindIconName(kind)
                                iconSize: 14
                                iconColor: window.kindAccent(kind)
                            }
                            TapHandler {
                                onTapped: window.triggerCopyAt(index, false)
                            }
                        }
                        ScrollView {
                            id: expandedTextScroll
                            HoverHandler { id: textHover }
                            objectName: "expandedTextScroll"
                            Layout.fillWidth: true
                            Layout.preferredHeight: Math.min(300, Math.max(48, expandedText.implicitHeight))
                            clip: true
                            padding: 0
                            rightPadding: 12
                            contentWidth: availableWidth
                            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                            ScrollBar.vertical.policy: ScrollBar.AsNeeded
                            background: null
                            TapHandler {
                                acceptedButtons: Qt.RightButton
                                onTapped: entryCard.openContextMenu(
                                    expandedTextScroll.mapToItem(entryCard, point.position.x, point.position.y))
                            }
                            Text {
                                id: expandedText
                                objectName: "expandedText"
                                width: expandedTextScroll.availableWidth
                                padding: 0
                                text: window.expandedEntryLoadFailed ? "完整内容读取失败，请收起后重试。" :
                                      (window.expandedEntryText.length > 0 ? window.expandedEntryText : "正在加载完整内容…")
                                textFormat: Text.PlainText
                                color: entryTitle.color
                                font: entryTitle.font
                                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                                Accessible.role: Accessible.StaticText
                                TapHandler {
                                    acceptedButtons: Qt.LeftButton
                                    onTapped: {
                                        clipList.currentIndex = index
                                        if (!appSettings.doubleClickToPaste)
                                            window.triggerCopyAt(index, false)
                                    }
                                    onDoubleTapped: {
                                        clipList.currentIndex = index
                                        if (appSettings.doubleClickToPaste)
                                            window.triggerCopyAt(index, false)
                                    }
                                }
                            }
                        }
                    }

                    Item {
                        id: imagePreviewArea
                        visible: kind === "图片"
                        Layout.fillWidth: true
                        Layout.leftMargin: 32
                        Layout.preferredHeight: imagePreview.status === Image.Error ? 44 : expanded && imagePreview.status === Image.Ready
                            ? Math.min(340, imagePreview.implicitHeight + 16) : entryCard.previewLimit
                        clip: true
                        Rectangle {
                            anchors.fill: parent
                            visible: expanded
                            radius: 9
                            color: window.glassLight ? Qt.rgba(0.06, 0.09, 0.16, 0.045) : Qt.rgba(0, 0, 0, 0.34)
                        }
                        Flickable {
                            id: imageScroll
                            HoverHandler { id: imageHover }
                            interactive: entryCard.expanded && contentHeight > height
                            ScrollBar.vertical: ScrollBar { policy: imageScroll.interactive ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
                            anchors.fill: parent
                            anchors.margins: expanded ? 8 : 0
                            contentWidth: width
                            contentHeight: expanded ? imagePreview.implicitHeight : height
                            boundsBehavior: Flickable.StopAtBounds
                            clip: true
                        Image {
                            anchors.fill: imagePreview
                            visible: expanded && imagePreview.status === Image.Ready
                            fillMode: Image.Tile
                            source: "data:image/svg+xml," + encodeURIComponent('<svg xmlns="http://www.w3.org/2000/svg" width="14" height="14"><path fill="#888" d="M0 0h14v14H0z"/><path fill="#bbb" d="M0 0h7v7H0zM7 7h7v7H7z"/></svg>')
                        }
                        HistoryImagePreview {
                            id: imagePreview
                            width: expanded ? imageScroll.width : Math.min(imageScroll.width, tallPreview ? 196 :
                                Math.round(entryCard.previewLimit * implicitWidth / Math.max(1, implicitHeight)))
                            height: expanded ? undefined : entryCard.previewLimit
                            expanded: entryCard.expanded
                            imageFile: imageUrl
                            glassPreview: true
                            onStatusChanged: if (status === Image.Error) window.showStatusMessage("图片文件已丢失，无法预览。")
                        }
                        }
                        Rectangle {
                            visible: !expanded && imagePreview.status === Image.Ready
                                     && imagePreview.tallPreview
                            anchors.left: parent.left
                            width: imagePreview.width
                            anchors.bottom: parent.bottom
                            height: 24
                            gradient: Gradient {
                                GradientStop { position: 0; color: "transparent" }
                                GradientStop { position: 1; color: "#B3000000" }
                            }
                            ToolButton {
                                anchors.fill: parent
                                background: Item {}
                                Accessible.name: "展开长图"
                                onClicked: {
                                    clipList.currentIndex = index
                                    window.toggleEntry(entryId, kind)
                                }
                            }
                            Text {
                                anchors.centerIn: parent
                                text: "长图 · 展开"
                                color: "white"
                                font.pixelSize: 11
                            }
                        }
                        Text {
                            anchors.centerIn: parent
                            visible: imagePreview.status === Image.Error
                            text: "图片文件已丢失，无法预览。"
                            color: window.textMuted
                            font.pixelSize: 11
                        }
                    }

                    Rectangle {
                        id: notePreviewBanner
                        visible: note.length > 0
                        Layout.leftMargin: 32
                        Layout.maximumWidth: Math.max(1, entryLayout.width - 36)
                        implicitWidth: notePreviewRow.implicitWidth + 16
                        implicitHeight: notePreviewRow.implicitHeight + 4
                        radius: 5
                        color: noteBannerHover.hovered ? window.tagSurface : window.cardSurface
                        border.color: window.line
                        RowLayout {
                            id: notePreviewRow
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            anchors.topMargin: 2
                            anchors.bottomMargin: 2
                            spacing: 4
                            VectorIcon {
                                Layout.alignment: Qt.AlignTop
                                Layout.topMargin: 2
                                iconName: "note"
                                iconSize: 12
                                iconColor: noteBannerHover.hovered ? window.accent : window.textMuted
                            }
                            Text {
                                Layout.fillWidth: true
                                text: note
                                color: noteBannerHover.hovered ? window.textMain : window.textMuted
                                font.pixelSize: 11
                                wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                                maximumLineCount: expanded ? 12 : 1
                                elide: Text.ElideRight
                            }
                        }
                        HoverHandler {
                            id: noteBannerHover
                            cursorShape: Qt.PointingHandCursor
                        }
                        TapHandler {
                            onTapped: window.openNoteEditor(entryId, note)
                        }
                    }

                    Item {
                        Layout.fillWidth: true
                        id: footerArea
                        Rectangle {
                            parent: entryCard
                            visible: entryCard.compactRow && opacity > 0
                            opacity: entryCard.showActions ? 1 : 0
                            Behavior on opacity { NumberAnimation { duration: 100 } }
                            anchors.right: parent.right
                            anchors.rightMargin: 37
                            y: 7
                            width: 82
                            height: 28
                            radius: 8
                            color: window.tagSurface
                            border.color: window.line
                            z: 1
                        }
                        visible: !entryCard.compactRow
                        Layout.preferredHeight: 26
                        RowLayout {
                            anchors.left: parent.left
                            width: Math.max(0, footerArea.width - rowTools.width - 6)
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 6
                            Rectangle {
                                visible: expanded
                                Layout.preferredWidth: footerKindLabel.implicitWidth + 12
                                height: 18
                                radius: 5
                                color: window.kindTint(kind)
                                Text {
                                    id: footerKindLabel
                                    anchors.centerIn: parent
                                    text: kind
                                    color: window.kindAccent(kind)
                                    font.pixelSize: 10
                                }
                            }
                            Text {
                                visible: uses.length > 0 && expanded && !window.compactLayout
                                text: uses
                                color: window.textMuted
                                font.pixelSize: 10
                            }
                            Text {
                                visible: expanded && kind === "图片" && window.imageMetadata.length > 0
                                Layout.maximumWidth: Math.max(64, footerArea.width - rowTools.width - 98)
                                elide: Text.ElideRight
                                text: window.imageMetadata
                                color: window.textMuted
                                font.pixelSize: 10
                            }
                            Text {
                                visible: sourceMissing && expanded
                                text: "源文件已不存在"
                                elide: Text.ElideRight
                                color: window.dangerColor
                                font.pixelSize: 10
                                Accessible.role: Accessible.AlertMessage
                            }
                            Item { Layout.fillWidth: true }
                        }
                        RowLayout {
                            parent: entryCard.compactRow ? entryCard : footerArea
                            anchors.right: parent.right
                            anchors.rightMargin: entryCard.compactRow ? (inlineExpandButton.visible ? 10 : 36) : 0
                            anchors.top: entryCard.compactRow ? parent.top : undefined
                            anchors.topMargin: 9
                            anchors.verticalCenter: entryCard.compactRow ? undefined : parent.verticalCenter
                            id: rowTools
                            z: 2
                            spacing: 2
                            Text {
                                visible: !entryCard.compactRow || !(cardHover.hovered || entryCard.ListView.isCurrentItem)
                                text: time
                                color: window.textMuted
                                font.pixelSize: 11
                                Layout.rightMargin: 4
                            }
                            ToolButton {
                                visible: kind === "链接" && Qt.platform.os === "windows" && expanded
                                implicitWidth: 24
                                implicitHeight: 24
                                ToolTip.visible: hovered
                                ToolTip.delay: 400
                                ToolTip.text: "在浏览器中打开"
                                Accessible.name: "在浏览器中打开链接"
                                contentItem: Item {
                                    VectorIcon {
                                        anchors.centerIn: parent
                                        iconName: "external"
                                        iconSize: 13
                                        iconColor: parent.parent.hovered ? window.accent : window.textMuted
                                    }
                                }
                                background: Rectangle { radius: 6; color: parent.hovered ? window.tagSurface : "transparent" }
                                onClicked: {
                                    if (!windowsPlatform.openExternalLink(clipText))
                                        window.showStatusMessage("无法打开该链接。")
                                }
                            }
                            ToolButton {
                                visible: kind === "文件" && !sourceMissing && Qt.platform.os === "windows" && expanded
                                implicitWidth: 24
                                implicitHeight: 24
                                ToolTip.visible: hovered
                                ToolTip.delay: 400
                                ToolTip.text: "在资源管理器中显示"
                                Accessible.name: "在资源管理器中显示文件"
                                contentItem: Item {
                                    VectorIcon {
                                        anchors.centerIn: parent
                                        iconName: "folder"
                                        iconSize: 13
                                        iconColor: parent.parent.hovered ? window.accent : window.textMuted
                                    }
                                }
                                background: Rectangle { radius: 6; color: parent.hovered ? window.tagSurface : "transparent" }
                                onClicked: {
                                    if (!windowsPlatform.revealFileInExplorer(clipText))
                                        window.showStatusMessage("无法在资源管理器中定位该文件。")
                                }
                            }
                            ToolButton {
                                visible: appSettings.autoPasteIntoPreviousWindow && !sourceMissing && expanded
                                implicitWidth: 24
                                implicitHeight: 24
                                ToolTip.visible: hovered
                                ToolTip.delay: 400
                                ToolTip.text: "仅复制到剪贴板 (Shift+Enter)"
                                Accessible.name: "仅复制到剪贴板"
                                contentItem: Item {
                                    VectorIcon {
                                        anchors.centerIn: parent
                                        iconName: "copy"
                                        iconSize: 13
                                        iconColor: parent.parent.hovered ? window.accent : window.textMuted
                                    }
                                }
                                background: Rectangle { radius: 6; color: parent.hovered ? window.tagSurface : "transparent" }
                                onClicked: window.triggerCopyAt(index, true)
                            }
                            ToolButton {
                                id: noteButton
                                visible: entryCard.showActions
                                ToolTip.visible: hovered
                                ToolTip.delay: 400
                                ToolTip.text: note.length > 0 ? "编辑备注 (F2)" : "添加备注 (F2)"
                                Accessible.name: note.length > 0 ? "编辑备注" : "添加备注"
                                implicitWidth: 24
                                implicitHeight: 24
                                contentItem: Item {
                                    VectorIcon {
                                        anchors.centerIn: parent
                                        iconName: "note"
                                        iconSize: 13
                                        iconColor: note.length > 0 ? window.accent : (noteButton.hovered ? window.textMain : window.textMuted)
                                    }
                                }
                                background: Rectangle { radius: 6; color: noteButton.hovered ? window.tagSurface : "transparent" }
                                onClicked: window.openNoteEditor(entryId, note)
                            }
                            ToolButton {
                                id: favoriteButton
                                visible: favorite || cardHover.hovered || entryCard.ListView.isCurrentItem
                                ToolTip.visible: hovered
                                ToolTip.delay: 400
                                ToolTip.text: favorite ? "取消收藏" : "收藏"
                                Accessible.name: favorite ? "取消收藏" : "收藏"
                                implicitWidth: 24
                                implicitHeight: 24
                                contentItem: Item {
                                    VectorIcon {
                                        anchors.centerIn: parent
                                        iconName: "star"
                                        iconSize: 13
                                        iconColor: favorite ? window.favoriteColor : (favoriteButton.hovered ? window.textMain : window.textMuted)
                                        filled: favorite
                                    }
                                }
                                background: Rectangle { radius: 6; color: favoriteButton.hovered ? window.tagSurface : "transparent" }
                                onClicked: historyModel.setFavorite(index, !favorite)
                            }
                            ToolButton {
                                id: deleteButton
                                visible: entryCard.showActions
                                ToolTip.visible: hovered
                                ToolTip.delay: 400
                                ToolTip.text: favorite ? "删除收藏记录（需确认）" : "删除记录 (Del)"
                                Accessible.name: "删除此记录"
                                implicitWidth: 24
                                implicitHeight: 24
                                contentItem: Item {
                                    VectorIcon {
                                        anchors.centerIn: parent
                                        iconName: "trash"
                                        iconSize: 13
                                        iconColor: deleteButton.hovered ? window.dangerColor : window.textMuted
                                    }
                                }
                                background: Rectangle { radius: 6; color: deleteButton.hovered ? window.dangerSurface : "transparent" }
                                onClicked: window.quickDelete(entryId, favorite)
                            }
                            ToolButton {
                                id: inlineExpandButton
                                visible: expanded || canExpand
                                implicitWidth: 24
                                implicitHeight: 24
                                ToolTip.visible: hovered
                                ToolTip.delay: 400
                                ToolTip.text: expanded ? "收起完整内容" : "展开完整内容"
                                Accessible.name: ToolTip.text
                                contentItem: Text {
                                    text: "⌄"
                                    rotation: expanded ? 180 : 0
                                    bottomPadding: 5
                                    color: inlineExpandButton.hovered ? window.accent : window.textMuted
                                    font.pixelSize: 13
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                                background: Rectangle {
                                    radius: 4
                                    color: inlineExpandButton.hovered ? window.tagSurface : "transparent"
                                }
                                onClicked: {
                                    clipList.currentIndex = index
                                    window.toggleEntry(entryId, kind)
                                }
                            }

                        }
                    }
                }
            }

            footer: Item {
                width: clipList.width
                height: historyModel.loading || historyModel.hasError || clipList.count === 0 ? 56 : 1
                Text {
                    anchors.centerIn: parent
                    text: historyModel.hasError ? "读取历史记录失败" : historyModel.loading ? "正在加载…" :
                          (searchField.text.length > 0 || window.selectedCategory !== "全部" ? "没有匹配记录" : "暂无剪贴板记录")
                    color: window.textMuted
                    font.pixelSize: 12
                    visible: clipList.count === 0
                }
            }
        }

        Rectangle {
            z: 2
            visible: window.pendingDeleteEntryId > 0
            Layout.fillWidth: true
            Layout.preferredHeight: visible ? 36 : 0
            color: window.surface
            Rectangle { anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; height: 1; color: window.line }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                spacing: 10
                Text {
                    Layout.fillWidth: true
                    text: "已删除 1 条记录"
                    color: window.textMain
                    font.pixelSize: 11
                }
                ToolButton {
                    implicitHeight: 24
                    padding: 8
                    contentItem: Text {
                        text: "撤销"
                        color: window.accent
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                    }
                    background: Rectangle {
                        radius: 6
                        color: parent.hovered ? window.selectedRow : "transparent"
                    }
                    onClicked: window.undoPendingDelete()
                }
            }
        }

        StatusStrip { Layout.fillWidth: true; Layout.preferredHeight: 34 }
    }

    component StatusStrip: Rectangle {
        property bool settings: false
        color: window.sidebarSurface
        bottomLeftRadius: 16
        bottomRightRadius: 16
        Rectangle { width: parent.width; height: 1; color: window.line }
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 15
            anchors.rightMargin: 15
            spacing: 6
            Rectangle {
                width: 7; height: 7; radius: 4
                color: clipboardCapture.paused ? window.favoriteColor : "#34d66b"
            }
            Text {
                Layout.fillWidth: true
                text: historyModel.totalCount < 0 ? "正在读取…" : "共 " + historyModel.totalCount + " 条"
                color: window.textMuted
                font.pixelSize: 11
                elide: Text.ElideRight
            }
            Text {
                visible: !settings && text.length > 0
                Layout.maximumWidth: parent.width * 0.72
                text: window.historyMessage
                color: window.textMain
                font.pixelSize: 11
                elide: Text.ElideRight
            }
            Repeater {
                model: settings ? [["Esc", "关闭设置"]] : window.historyMessage.length ? [] :
                       [["↵", appSettings.autoPasteIntoPreviousWindow ? "粘贴" : "复制"],
                        ["⇧↵", "仅复制"], ["Space", "展开"], ["F2", "备注"]]
                delegate: Row {
                    required property var modelData
                    required property int index
                    visible: index !== 1 || (appSettings.autoPasteIntoPreviousWindow && window.width > 480)
                    spacing: 4
                    Rectangle {
                        width: keyLabel.implicitWidth + 10; height: 18; radius: 4
                        color: window.cardSurface
                        border.color: window.line
                        Text {
                            id: keyLabel
                            anchors.centerIn: parent
                            text: modelData[0]
                            color: window.textMuted
                            font.family: "Consolas"
                            font.pixelSize: 11
                        }
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData[1]
                        color: window.textMuted
                        font.pixelSize: 11
                    }
                }
            }
        }
    }

    Dialog {
        id: hotkeyErrorDialog
        parent: window.settingsPageVisible ? settingsWindow.contentItem : window.contentItem
        property string failedSequence: ""
        property string failureReason: ""
        property string recoveryDetail: ""
        width: Math.min((window.settingsPageVisible ? settingsWindow.width : window.width) - 48, 480)
        anchors.centerIn: parent
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape
        title: "快捷键无法启用"
        background: Rectangle { color: window.surface; border.color: window.line; radius: 10 }
        header: Label {
            text: hotkeyErrorDialog.title
            color: window.textMain
            font.pixelSize: 14
            font.weight: Font.DemiBold
            padding: 16
        }
        contentItem: ColumnLayout {
            spacing: 12
            Text {
                Layout.fillWidth: true
                visible: hotkeyErrorDialog.failedSequence.length > 0
                text: "快捷键：" + hotkeyErrorDialog.failedSequence
                color: window.textMain
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
            Text {
                Layout.fillWidth: true
                text: hotkeyErrorDialog.failureReason
                color: window.dangerColor
                font.pixelSize: 12
                wrapMode: Text.Wrap
                Accessible.role: Accessible.AlertMessage
            }
            Text {
                Layout.fillWidth: true
                text: hotkeyErrorDialog.recoveryDetail
                color: window.textMuted
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
        }
        footer: RowLayout {
            spacing: 8
            Item { Layout.fillWidth: true }
            SettingsActionButton {
                themeTokens: window
                text: "知道了"
                onClicked: hotkeyErrorDialog.close()
            }
            SettingsActionButton {
                id: changeFailedHotkeyButton
                themeTokens: window
                text: "修改快捷键"
                primaryAction: true
                onClicked: {
                    hotkeyErrorDialog.close()
                    window.openHotkeySettings()
                }
            }
        }
    }

    FileDialog {
        id: legacyDatabaseDialog
        parentWindow: settingsWindow
        title: "选择旧版数据库"
        fileMode: FileDialog.OpenFile
        nameFilters: ["SQLite 数据库 (*.db *.sqlite *.sqlite3)", "所有文件 (*)"]
        onAccepted: {
            const path = appPaths.localFilePath(selectedFile)
            if (path.length > 0)
                window.legacyDatabasePath = path
        }
    }


    Dialog {
        id: noteEditorDialog
        property var entryId: 0
        property string initialNote: ""
        width: Math.min(window.width - 44, 420)
        anchors.centerIn: parent
        modal: true
        padding: 0
        onOpened: {
            noteEditorField.text = initialNote
            noteEditorField.forceActiveFocus()
            noteEditorField.cursorPosition = noteEditorField.length
        }
        Overlay.modal: Rectangle {
            color: Qt.rgba(0, 0, 0, window.glassLight ? 0.28 : 0.52)
        }
        background: Rectangle {
            color: window.surface
            border.color: window.line
            border.width: 1
            radius: 12
        }
        contentItem: ColumnLayout {
            spacing: 0

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 18
                Layout.rightMargin: 12
                Layout.topMargin: 14
                Layout.bottomMargin: 10
                spacing: 8
                VectorIcon {
                    iconName: "note"
                    iconSize: 15
                    iconColor: window.accent
                }
                Text {
                    Layout.fillWidth: true
                    text: noteEditorDialog.initialNote.length > 0 ? "编辑备注" : "添加备注"
                    color: window.textMain
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }
                ToolButton {
                    implicitWidth: 28
                    implicitHeight: 28
                    Accessible.name: "关闭备注窗口"
                    contentItem: Item {
                        VectorIcon {
                            anchors.centerIn: parent
                            iconName: "close"
                            iconSize: 13
                            iconColor: parent.parent.hovered ? window.textMain : window.textMuted
                        }
                    }
                    background: Rectangle {
                        radius: 6
                        color: parent.hovered ? window.tileSurface : "transparent"
                    }
                    onClicked: noteEditorDialog.reject()
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 18
                Layout.rightMargin: 18
                Layout.bottomMargin: 12
                spacing: 8

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 116
                    radius: 9
                    color: window.inputSurface
                    border.color: noteEditorField.activeFocus ? window.accent : window.line
                    border.width: noteEditorField.activeFocus ? 1.5 : 1

                    ScrollView {
                        anchors.fill: parent
                        anchors.margins: 2
                        clip: true
                        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                        ScrollBar.vertical.policy: ScrollBar.AsNeeded
                        background: null
                        TextArea {
                            id: noteEditorField
                            placeholderText: "写点备忘说明，方便日后搜索和识别…"
                            color: window.textMain
                            placeholderTextColor: window.textMuted
                            selectionColor: window.accent
                            selectedTextColor: window.onAccent
                            font.pixelSize: 13
                            wrapMode: TextArea.Wrap
                            padding: 10
                            background: null
                            onTextChanged: {
                                if (text.length > 2000)
                                    text = text.slice(0, 2000)
                            }
                            Keys.onPressed: function(event) {
                                if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
                                        && (event.modifiers & Qt.ControlModifier)) {
                                    event.accepted = true
                                    if (historyModel.setNoteById(noteEditorDialog.entryId, noteEditorField.text.trim()))
                                        noteEditorDialog.accept()
                                }
                            }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        text: "Ctrl+Enter 快速保存"
                        color: window.textMuted
                        font.pixelSize: 11
                    }
                    Item { Layout.fillWidth: true }
                    Text {
                        text: noteEditorField.text.length + " / 2000"
                        color: noteEditorField.text.length > 1800 ? window.dangerColor : window.textMuted
                        font.pixelSize: 11
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: window.line
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 18
                Layout.rightMargin: 18
                Layout.topMargin: 12
                Layout.bottomMargin: 14
                spacing: 8

                ToolButton {
                    visible: noteEditorDialog.initialNote.length > 0
                    implicitHeight: 32
                    leftPadding: 10
                    rightPadding: 10
                    contentItem: Text {
                        text: "清空备注"
                        color: parent.hovered ? window.dangerColor : window.textMuted
                        font.pixelSize: 12
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        radius: 7
                        color: parent.hovered ? window.dangerSurface : "transparent"
                    }
                    onClicked: {
                        if (historyModel.setNoteById(noteEditorDialog.entryId, ""))
                            noteEditorDialog.accept()
                    }
                }

                Item { Layout.fillWidth: true }

                SettingsActionButton {
                    implicitWidth: 74
                    implicitHeight: 32
                    themeTokens: window
                    text: "取消"
                    onClicked: noteEditorDialog.reject()
                }
                SettingsActionButton {
                    implicitWidth: 78
                    implicitHeight: 32
                    themeTokens: window
                    text: "保存"
                    primaryAction: true
                    onClicked: {
                        if (historyModel.setNoteById(noteEditorDialog.entryId, noteEditorField.text.trim()))
                            noteEditorDialog.accept()
                    }
                }
            }
        }
    }


    FolderDialog {
        id: storageFolderDialog
        parentWindow: settingsWindow
        title: "选择数据存储文件夹"
        currentFolder: appPaths.currentDataDirectoryUrl
        onAccepted: {
            const selectedPath = appPaths.localFilePath(selectedFolder)
            if (selectedPath.length > 0) {
                window.pendingStorageDirectory = selectedPath
                window.storageError = ""
            }
        }
    }

    FolderDialog {
        id: backupFolderDialog
        parentWindow: settingsWindow
        title: "选择备份保存位置"
        onAccepted: {
            window.storageError = "正在生成备份，请稍候…"
            window.storageErrorIsFailure = false
            const folder = selectedFolder
            Qt.callLater(function() {
                const result = appPaths.createBackup(folder)
                window.storageErrorIsFailure = !result.ok
                window.storageError = result.ok ? "备份已保存至：" + result.path : result.error
            })
        }
    }

    FolderDialog {
        id: restoreFolderDialog
        parentWindow: settingsWindow
        title: "选择包含校验清单的备份文件夹"
        onAccepted: {
            restoreConfirmDialog.backupFolder = selectedFolder
            restoreConfirmDialog.open()
        }
    }

    Dialog {
        id: restoreConfirmDialog
        parent: settingsWindow.contentItem
        anchors.centerIn: parent
        width: Math.min(settingsWindow.width - 48, 440)
        modal: true
        title: "从备份恢复？"
        property url backupFolder
        background: Rectangle { color: window.surface; border.color: window.line; radius: 10 }
        header: Label {
            text: restoreConfirmDialog.title
            color: window.textMain
            font.pixelSize: 14
            font.weight: Font.DemiBold
            padding: 16
            bottomPadding: 4
        }
        contentItem: Text {
            text: "程序将验证备份并保存为独立档案。下次启动时切换，当前历史和备份原件都会保留。恢复档案中的自动清理、开机启动和自动粘贴偏好会设为关闭。"
            color: window.textMuted
            font.pixelSize: 12
            padding: 16
            topPadding: 8
            wrapMode: Text.Wrap
        }
        footer: RowLayout {
            spacing: 8
            Item { Layout.fillWidth: true }
            SettingsActionButton {
                themeTokens: window
                text: "取消"
                onClicked: restoreConfirmDialog.reject()
            }
            SettingsActionButton {
                themeTokens: window
                text: "验证并安排恢复"
                primaryAction: true
                onClicked: restoreConfirmDialog.accept()
            }
        }
        onAccepted: {
            window.storageError = "正在验证并复制备份，请稍候…"
            window.storageErrorIsFailure = false
            const folder = backupFolder
            Qt.callLater(function() {
                const result = appPaths.scheduleRestore(folder)
                window.storageErrorIsFailure = !result.ok
                window.storageError = result.ok ? "恢复已安排。退出程序后重新打开即可切换档案。" : result.error
            })
        }
    }

    Loader {
        id: deleteDialogLoader
        active: false
        sourceComponent: Dialog {
        id: deleteDialog
        parent: window.contentItem
        width: Math.min(window.width - 48, 440)
        property var entryId: 0
        anchors.centerIn: parent
        modal: true
        title: "删除记录？"
        onAccepted: historyModel.removeItemById(entryId)
        background: Rectangle { color: window.surface; border.color: window.line; radius: 10 }
        header: Label {
            text: deleteDialog.title
            color: window.textMain
            font.pixelSize: 14
            font.weight: Font.DemiBold
            padding: 16
            bottomPadding: 4
        }
        contentItem: Text {
            text: "此操作会永久删除选中的剪贴板历史记录。"
            color: window.textMuted
            font.pixelSize: 12
            padding: 16
            topPadding: 8
            wrapMode: Text.Wrap
        }
        footer: RowLayout {
            spacing: 8
            Item { Layout.fillWidth: true }
            SettingsActionButton {
                themeTokens: window
                text: "取消"
                onClicked: deleteDialog.reject()
            }
            SettingsActionButton {
                themeTokens: window
                text: "确认删除"
                primaryAction: true
                onClicked: deleteDialog.accept()
            }
        }
    }

    }

    Loader {
        id: clearDialogLoader
        active: false
        sourceComponent: Dialog {
        id: clearDialog
        parent: settingsWindow.contentItem
        width: Math.min(settingsWindow.width - 48, 440)
        anchors.centerIn: parent
        modal: true
        title: "清空全部历史记录？"
        onAccepted: historyModel.clearHistory()
        background: Rectangle { color: window.surface; border.color: window.line; radius: 10 }
        header: Label {
            text: clearDialog.title
            color: window.textMain
            font.pixelSize: 14
            font.weight: Font.DemiBold
            padding: 16
            bottomPadding: 4
        }
        contentItem: Text {
            text: "将删除全部历史记录及不再引用的图片文件，此操作不可恢复。"
            color: window.textMuted
            font.pixelSize: 12
            padding: 16
            topPadding: 8
            wrapMode: Text.Wrap
        }
        footer: RowLayout {
            spacing: 8
            Item { Layout.fillWidth: true }
            SettingsActionButton {
                themeTokens: window
                text: "取消"
                onClicked: clearDialog.reject()
            }
            SettingsActionButton {
                themeTokens: window
                text: "确认清空"
                primaryAction: true
                onClicked: clearDialog.accept()
            }
        }
    }

    }

    Loader {
        id: importDialogLoader
        active: false
        sourceComponent: Dialog {
        id: importDialog
        parent: settingsWindow.contentItem
        width: Math.min(settingsWindow.width - 48, 460)
        anchors.centerIn: parent
        modal: true
        title: "导入旧版历史？"
        onAccepted: historyModel.importLegacyDatabase(window.legacyDatabasePath)
        background: Rectangle { color: window.surface; border.color: window.line; radius: 10 }
        header: Label {
            text: importDialog.title
            color: window.textMain
            font.pixelSize: 14
            font.weight: Font.DemiBold
            padding: 16
            bottomPadding: 4
        }
        contentItem: Text {
            text: "程序会读取所选 SQLite 数据库及其同级 images 文件夹，将可识别记录导入当前历史。旧文件不会被修改。重复运行会跳过已导入记录。"
            color: window.textMuted
            font.pixelSize: 12
            padding: 16
            topPadding: 8
            wrapMode: Text.Wrap
        }
        footer: RowLayout {
            spacing: 8
            Item { Layout.fillWidth: true }
            SettingsActionButton {
                themeTokens: window
                text: "取消"
                onClicked: importDialog.reject()
            }
            SettingsActionButton {
                themeTokens: window
                text: "开始导入"
                primaryAction: true
                onClicked: importDialog.accept()
            }
        }
    }

    }

    Dialog {
        id: closeChoiceDialog
        anchors.centerIn: parent
        modal: true
        title: "关闭剪切板历史"
        closePolicy: Popup.NoAutoClose
        background: Rectangle { color: window.surface; border.color: window.line; radius: 10 }
        contentItem: ColumnLayout {
            spacing: 12
            Text {
                Layout.fillWidth: true
                text: "选择关闭方式：保存到托盘后，程序会继续在后台监听剪贴板。"
                color: window.textMain
                wrapMode: Text.Wrap
            }
            ThemeCheckBox {
                id: rememberCloseChoice
                themeTokens: window
                text: "记住此选择，可在设置中更改"
                Accessible.name: text
            }
            RowLayout {
                Layout.fillWidth: true
                SettingsActionButton {
                    Layout.fillWidth: true
                    themeTokens: window
                    text: "保存到托盘"
                    primaryAction: true
                    enabled: windowsPlatform.trayAvailable
                    Accessible.name: "保存到系统托盘并继续监听"
                    onClicked: {
                        if (rememberCloseChoice.checked)
                            appSettings.closeAction = "tray"
                        closeChoiceDialog.close()
                        window.performClose("tray")
                    }
                }
                SettingsActionButton {
                    Layout.fillWidth: true
                    themeTokens: window
                    text: "直接退出"
                    Accessible.name: "退出程序"
                    onClicked: {
                        if (rememberCloseChoice.checked)
                            appSettings.closeAction = "exit"
                        closeChoiceDialog.close()
                        window.performClose("exit")
                    }
                }
            }
            SettingsActionButton {
                Layout.alignment: Qt.AlignRight
                themeTokens: window
                text: "取消"
                onClicked: closeChoiceDialog.close()
            }
        }
    }

    component ResizeEdges: Item {
        required property var host
        anchors.fill: parent
        z: 5
        MouseArea { z: 1; anchors.left: parent.left; width: 5; height: parent.height - 10; y: 5; cursorShape: Qt.SizeHorCursor; onPressed: host.startSystemResize(Qt.LeftEdge) }
        MouseArea { z: 1; anchors.right: parent.right; width: 5; height: parent.height - 10; y: 5; cursorShape: Qt.SizeHorCursor; onPressed: host.startSystemResize(Qt.RightEdge) }
        MouseArea { z: 1; anchors.top: parent.top; height: 5; width: parent.width - 10; x: 5; cursorShape: Qt.SizeVerCursor; onPressed: host.startSystemResize(Qt.TopEdge) }
        MouseArea { z: 1; anchors.bottom: parent.bottom; height: 5; width: parent.width - 10; x: 5; cursorShape: Qt.SizeVerCursor; onPressed: host.startSystemResize(Qt.BottomEdge) }
        MouseArea { z: 1; anchors.left: parent.left; anchors.top: parent.top; width: 10; height: 10; cursorShape: Qt.SizeFDiagCursor; onPressed: host.startSystemResize(Qt.LeftEdge | Qt.TopEdge) }
        MouseArea { z: 1; anchors.right: parent.right; anchors.top: parent.top; width: 10; height: 10; cursorShape: Qt.SizeBDiagCursor; onPressed: host.startSystemResize(Qt.RightEdge | Qt.TopEdge) }
        MouseArea { z: 1; anchors.left: parent.left; anchors.bottom: parent.bottom; width: 10; height: 10; cursorShape: Qt.SizeBDiagCursor; onPressed: host.startSystemResize(Qt.LeftEdge | Qt.BottomEdge) }
        MouseArea { z: 1; anchors.right: parent.right; anchors.bottom: parent.bottom; width: 10; height: 10; cursorShape: Qt.SizeFDiagCursor; onPressed: host.startSystemResize(Qt.RightEdge | Qt.BottomEdge) }
    }
    ResizeEdges { host: window; enabled: !window.resolutionLocked }

    Window {
        id: settingsWindow
        objectName: "settingsWindow"
        property bool initialPositionSet: false
        title: "剪贴板历史 · 偏好设置"
        width: 600
        height: 660
        minimumWidth: 440
        minimumHeight: 460
        color: "transparent"
        flags: Qt.Window | Qt.FramelessWindowHint
        WindowGlass { host: settingsWindow }
        ResizeEdges { host: settingsWindow }
        StatusStrip {
            settings: true
            anchors.bottom: parent.bottom
            width: parent.width
            height: 34
        }
        transientParent: null
        visible: window.settingsPageVisible
        onClosing: function(close) {
            close.accepted = false
            window.settingsPageVisible = false
        }
        Shortcut {
            sequence: "Escape"
            enabled: !window.hotkeyCaptureActive && !hotkeyErrorDialog.visible && !restoreConfirmDialog.visible
                     && !(clearDialogLoader.item && clearDialogLoader.item.visible)
                     && !(importDialogLoader.item && importDialogLoader.item.visible)
            onActivated: window.settingsPageVisible = false
        }
        Shortcut {
            sequence: "Ctrl+,"
            onActivated: window.settingsPageVisible = false
        }
        Rectangle {
            id: settingsHeader
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: 49
            color: "transparent"
            MouseArea { anchors.fill: parent; onPressed: settingsWindow.startSystemMove() }
            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: 1
                color: window.line
            }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 22
                anchors.rightMargin: 22
                spacing: 12
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text {
                        text: "偏好设置"
                        color: window.textMain
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                        Accessible.role: Accessible.Heading
                    }
                    Text {
                        Layout.fillWidth: true
                        text: window.historyMessage.length > 0 ? window.historyMessage : "外观即时保存，清理规则需点击应用"
                        color: window.historyMessage.length > 0 ? window.accent : window.textMuted
                        font.pixelSize: 11
                        elide: Text.ElideRight
                    }
                }
                SettingsActionButton {
                    themeTokens: window
                    text: "返回列表"
                    implicitWidth: 78; implicitHeight: 30
                    Accessible.name: "关闭设置并打开历史窗口"
                    onClicked: {
                        window.settingsPageVisible = false
                        if (Qt.platform.os === "windows")
                            windowsPlatform.showWindow()
                        else
                            window.show()
                    }
                }
            }
        }
        Text {
            anchors.centerIn: settingsPageLoader
            visible: settingsPageLoader.status === Loader.Loading
            text: "正在加载设置…"
            color: window.textMuted
        }

    Loader {
        id: settingsPageLoader
        active: false
        asynchronous: true
        onLoaded: {
            if (window.pendingHotkeySettings) Qt.callLater(item.focusHotkeySettings)
        }
        anchors.top: settingsHeader.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 34
        sourceComponent: Item {
        id: settingsPage
        property alias hotkeyControl: hotkeyCaptureButton
        property string activeSection: "glass"
        objectName: "settingsWorkbench"
        onActiveSectionChanged: {
            window.cancelHotkeyCapture()
            settingsScroll.contentItem.contentY = 0
        }
        function focusHotkeySettings() {
            if (!window.settingsPageVisible || !window.pendingHotkeySettings) return
            window.pendingHotkeySettings = false
            settingsPage.activeSection = "privacy"
            const flickable = settingsScroll.contentItem
            const position = hotkeySection.mapToItem(flickable.contentItem, 0, 0)
            flickable.contentY = Math.max(0, Math.min(position.y - 20,
                flickable.contentHeight - flickable.height))
            window.beginHotkeyCapture()
        }




        Rectangle {
            visible: settingsWindow.width > 540
            width: 156
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            color: window.sidebarSurface
            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 8
                spacing: 6
                Repeater {
                    model: [{id:"glass",name:"液态玻璃配色"}, {id:"general",name:"窗口与交互"},
                            {id:"privacy",name:"快捷键与隐私"}, {id:"storage",name:"清理与存储"}]
                    delegate: Button {
                        required property var modelData
                        Layout.fillWidth: true
                        text: modelData.name
                        highlighted: settingsPage.activeSection === modelData.id
                        required property int index
                        implicitHeight: 32
                        background: Rectangle {
                            radius: 9
                            color: parent.highlighted ? window.selectedRow : parent.hovered ? window.tileSurface : "transparent"
                            border.color: parent.visualFocus ? window.accent : "transparent"
                        }
                        contentItem: Row {
                            spacing: 8
                            VectorIcon {
                                anchors.verticalCenter: parent.verticalCenter
                                iconName: ["palette","window","keyboard","database"][index]
                                iconSize: 15
                                iconColor: highlighted ? window.accent : window.textMuted
                            }
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: modelData.name
                                color: window.textMain
                                font.pixelSize: 12
                                font.bold: highlighted
                            }
                        }
                        onClicked: settingsPage.activeSection = modelData.id
                    }
                }
                Item { Layout.fillHeight: true }
            }
        }
        RowLayout {
            visible: settingsWindow.width <= 540
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 40
            spacing: 4
            Repeater {
                model: [{id:"glass",name:"配色"}, {id:"general",name:"窗口"},
                        {id:"privacy",name:"隐私"}, {id:"storage",name:"存储"}]
                delegate: Button {
                    required property var modelData
                    Layout.fillWidth: true
                    text: modelData.name
                    highlighted: settingsPage.activeSection === modelData.id
                        required property int index
                        implicitHeight: 38
                        background: Rectangle {
                            radius: 9
                            color: parent.highlighted ? window.selectedRow : parent.hovered ? window.tileSurface : "transparent"
                            border.color: parent.visualFocus ? window.accent : "transparent"
                        }
                        contentItem: Row {
                            spacing: 8
                            VectorIcon {
                                anchors.verticalCenter: parent.verticalCenter
                                iconName: ["palette","window","keyboard","database"][index]
                                iconSize: 15
                                iconColor: highlighted ? window.accent : window.textMuted
                            }
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: modelData.name
                                color: window.textMain
                                font.pixelSize: 12
                                font.bold: highlighted
                            }
                        }
                    onClicked: settingsPage.activeSection = modelData.id
                }
            }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.leftMargin: settingsWindow.width > 540 ? 156 : 0
            anchors.topMargin: settingsWindow.width <= 540 ? 40 : 0
            spacing: 0

            ScrollView {
                id: settingsScroll
                objectName: "settingsScroll"
                Layout.fillWidth: true
                Layout.fillHeight: true
                padding: 14
                clip: true

                ColumnLayout {
                    width: settingsScroll.availableWidth
                    spacing: 14

            SettingsSection {
                Layout.fillWidth: true
                visible: settingsPage.activeSection === "general" && Qt.platform.os === "windows"
                heading: "窗口与托盘"
                description: "关闭行为和系统启动方式"
                iconText: "window"
                iconColor: window.accent
                surfaceColor: window.cardSurface
                borderColor: window.line
                titleColor: window.textMain
                subtitleColor: window.textMuted

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 16
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 3
                        Text { text: "关闭历史窗口时"; color: window.textMain; font.pixelSize: 12; font.weight: Font.Medium }
                        Text {
                            Layout.fillWidth: true
                            text: "选择隐藏到托盘后，程序会继续在后台监听。"
                            color: window.textMuted
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                        }
                    }
                    ComboBox {
                        id: closeActionCombo
                        Layout.preferredWidth: 190
                        Layout.preferredHeight: 38
                        model: ["每次询问", "保存到托盘", "直接退出"]
                        currentIndex: appSettings.closeAction === "tray" ? 1 : appSettings.closeAction === "exit" ? 2 : 0
                        Accessible.name: "右上角关闭按钮行为"
                        onActivated: appSettings.closeAction = ["ask", "tray", "exit"][currentIndex]
                        background: Rectangle {
                            radius: 7
                            color: closeActionCombo.down ? window.selectedRow : window.inputSurface
                            border.color: closeActionCombo.activeFocus ? window.accent : window.line
                        }
                        contentItem: Text {
                            leftPadding: 12
                            rightPadding: 30
                            text: closeActionCombo.displayText
                            color: window.textMain
                            font.pixelSize: 11
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                        }
                        indicator: Text {
                            x: closeActionCombo.width - width - 11
                            y: (closeActionCombo.height - height) / 2
                            text: closeActionCombo.popup.visible ? "⌃" : "⌄"
                            color: window.accent
                            font.family: "Segoe UI Symbol"
                            font.pixelSize: 16
                        }
                        delegate: ItemDelegate {
                            id: closeActionDelegate
                            required property int index
                            required property string modelData
                            width: closeActionCombo.width
                            height: 36
                            highlighted: closeActionCombo.highlightedIndex === index
                            background: Rectangle {
                                radius: 5
                                color: parent.highlighted ? window.selectedRow : "transparent"
                            }
                            contentItem: Text {
                                text: modelData
                                leftPadding: 10
                                color: closeActionDelegate.highlighted ? window.accent : window.textMain
                                font.pixelSize: 11
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                        popup: Popup {
                            y: closeActionCombo.height + 4
                            width: closeActionCombo.width
                            implicitHeight: Math.min(contentItem.implicitHeight + 8, 132)
                            padding: 4
                            contentItem: ListView {
                                clip: true
                                implicitHeight: contentHeight
                                model: closeActionCombo.popup.visible ? closeActionCombo.delegateModel : null
                                currentIndex: closeActionCombo.highlightedIndex
                                boundsBehavior: Flickable.StopAtBounds
                            }
                            background: Rectangle {
                                radius: 8
                                color: window.surface
                                border.color: window.line
                            }
                        }
                    }
                }
                Rectangle { Layout.fillWidth: true; height: 1; color: window.line }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 16
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 3
                        Text { text: "开机自动启动"; color: window.textMain; font.pixelSize: 12; font.weight: Font.Medium }
                        Text {
                            Layout.fillWidth: true
                            text: "登录 Windows 后启动并隐藏到托盘。"
                            color: window.textMuted
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                        }
                    }
                    ThemeCheckBox {
                        id: startWithWindowsCheckBox
                        objectName: "startWithWindowsCheckBox"
                        themeTokens: window
                        text: "启用"
                        checked: appPaths.allowsSystemStartup && appSettings.startWithWindows
                        enabled: appPaths.allowsSystemStartup
                        Accessible.name: "登录 Windows 后启动并隐藏到托盘"
                        onClicked: {
                            if (!window.applyStartWithWindows(checked))
                                checked = Qt.binding(() => appPaths.allowsSystemStartup && appSettings.startWithWindows)
                        }
                    }
                }
                Text {
                    Layout.fillWidth: true
                    text: appPaths.allowsSystemStartup
                          ? "托盘不可用时窗口会显示。启动项只含程序路径和启动参数；配置与历史数据仍保存在软件数据目录。"
                          : "调试和测试模式使用独立存储，无法启用开机启动。"
                    color: window.textMuted
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }
                Rectangle { Layout.fillWidth: true; height: 1; color: window.line }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 16
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 3
                        Text { text: "失焦自动隐藏"; color: window.textMain; font.pixelSize: 12; font.weight: Font.Medium }
                        Text {
                            Layout.fillWidth: true
                            text: "点击其他应用窗口时自动隐藏到托盘；开启窗口置顶时不触发。"
                            color: window.textMuted
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                        }
                    }
                    ThemeCheckBox {
                        id: autoHideOnBlurCheckBox
                        themeTokens: window
                        text: "启用"
                        checked: window.autoHideOnBlur
                        Accessible.name: "窗口失去焦点时自动隐藏到托盘"
                        onToggled: {
                            appSettings.autoHideOnBlur = checked
                        }
                    }
                }
                ThemeCheckBox {
                    themeTokens: window
                    text: "历史窗口置顶"
                    checked: window.alwaysOnTop
                    onClicked: appSettings.alwaysOnTop = checked
                }
            }

            SettingsSection {
                Layout.fillWidth: true
                visible: settingsPage.activeSection === "general"
                heading: "复制与粘贴"
                description: "控制鼠标操作与复制反馈"
                iconText: "copy"
                iconColor: window.accent
                surfaceColor: window.cardSurface
                borderColor: window.line
                titleColor: window.textMain
                subtitleColor: window.textMuted
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 16
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 3
                            Text { text: "复制后自动粘贴"; color: window.textMain; font.pixelSize: 12; font.weight: Font.Medium }
                            Text {
                                Layout.fillWidth: true
                                text: "向上一个窗口发送 Ctrl+V，可能替换其中已选中的内容。"
                                color: window.textMuted
                                font.pixelSize: 11
                                wrapMode: Text.Wrap
                            }
                        }
                        ThemeCheckBox {
                            themeTokens: window
                            text: "启用"
                            checked: appSettings.autoPasteIntoPreviousWindow
                            Accessible.name: "复制后自动粘贴到上一个窗口"
                            onToggled: appSettings.autoPasteIntoPreviousWindow = checked
                        }
                    }
                    Rectangle { Layout.fillWidth: true; height: 1; color: window.line }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 16
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 3
                            Text { text: "双击记录再复制粘贴"; color: window.textMain; font.pixelSize: 12; font.weight: Font.Medium }
                            Text {
                                Layout.fillWidth: true
                                text: "开启后单击卡片仅选中，双击或按 Enter 才复制粘贴，减少误触。"
                                color: window.textMuted
                                font.pixelSize: 11
                                wrapMode: Text.Wrap
                            }
                        }
                        ThemeCheckBox {
                            id: doubleClickPasteCheckBox
                            themeTokens: window
                            text: "启用"
                            checked: window.doubleClickToPaste
                            Accessible.name: "双击记录再复制粘贴"
                            onToggled: {
                                appSettings.doubleClickToPaste = checked
                            }
                        }
                    }
                }
                ThemeCheckBox {
                    themeTokens: window
                    text: "显示复制结果轻提示"
                    checked: appSettings.copyToast
                    onClicked: appSettings.copyToast = checked
                }
            }

            SettingsSection {
                Layout.fillWidth: true
                visible: settingsPage.activeSection === "general"
                heading: "窗口尺寸"
                description: "Qt 逻辑像素：宽度 " + window.minimumWindowWidth + "–" + window.maximumAllowedWindowWidth
                              + " px，高度 " + window.minimumWindowHeight + "–"
                              + window.maximumAllowedWindowHeight + " px；未锁定时拖动窗口会自动记录尺寸"
                iconText: "resize"
                iconColor: window.accent
                surfaceColor: window.cardSurface
                borderColor: window.line
                titleColor: window.textMain
                subtitleColor: window.textMuted

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 14
                    Item {
                        Layout.preferredWidth: 158
                        Layout.preferredHeight: 84
                        readonly property real previewScale: Math.min(145 / Math.max(1, window.width),
                                                                       68 / Math.max(1, window.height))
                        Rectangle {
                            anchors.centerIn: parent
                            width: Math.max(28, window.width * parent.previewScale)
                            height: Math.max(28, window.height * parent.previewScale)
                            radius: 5
                            color: window.inputSurface
                            border.color: window.accent
                            Rectangle {
                                anchors.top: parent.top
                                anchors.left: parent.left
                                anchors.right: parent.right
                                height: 8
                                radius: 4
                                color: window.tagSurface
                            }
                            Rectangle {
                                anchors.fill: parent
                                anchors.margins: 10
                                anchors.topMargin: 15
                                color: window.selectedRow
                                opacity: 0.7
                            }
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        Text {
                            text: Math.round(window.width) + " × " + Math.round(window.height) + " px"
                            color: window.textMain
                            font.pixelSize: 14
                            font.bold: true
                        }
                        Text {
                            text: window.resolutionLocked ? "尺寸已锁定" : "拖动窗口可调整，尺寸会自动保存"
                            color: window.textMuted
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                            Layout.fillWidth: true
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    Text {
                        text: "宽"
                        color: window.textMain
                        font.pixelSize: 11
                    }
                    SpinBox {
                        id: windowWidthSpinBox
                        Layout.preferredWidth: 132
                        Layout.preferredHeight: 36
                        from: window.minimumWindowWidth
                        to: window.maximumAllowedWindowWidth
                        stepSize: 10
                        editable: true
                        leftPadding: 8
                        rightPadding: 24
                        enabled: !window.resolutionLocked
                        Accessible.name: "窗口宽度，像素"
                        onValueModified: window.width = value
                        Binding {
                            target: windowWidthSpinBox
                            property: "value"
                            value: window.width
                            when: !windowWidthSpinBox.activeFocus
                        }
                        contentItem: TextInput {
                            text: windowWidthSpinBox.displayText
                            color: window.textMain
                            selectionColor: window.accent
                            selectedTextColor: window.onAccent
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            readOnly: !windowWidthSpinBox.editable
                            validator: windowWidthSpinBox.validator
                            inputMethodHints: Qt.ImhDigitsOnly
                        }
                        up.indicator: Rectangle {
                            implicitWidth: 18
                            implicitHeight: 14
                            x: parent.width - width - 4
                            y: 4
                            radius: 3
                            color: windowWidthSpinBox.hovered ? window.tileSurface : "transparent"
                            Text {
                                anchors.centerIn: parent
                                text: "⌃"
                                color: window.textMuted
                                font.pixelSize: 10
                            }
                        }
                        down.indicator: Rectangle {
                            implicitWidth: 18
                            implicitHeight: 14
                            x: parent.width - width - 4
                            y: parent.height - height - 4
                            radius: 3
                            color: windowWidthSpinBox.hovered ? window.tileSurface : "transparent"
                            Text {
                                anchors.centerIn: parent
                                text: "⌄"
                                color: window.textMuted
                                font.pixelSize: 10
                            }
                        }
                        background: Rectangle {
                            radius: 7
                            color: window.inputSurface
                            border.color: windowWidthSpinBox.activeFocus ? window.accent : window.line
                            opacity: windowWidthSpinBox.enabled ? 1 : 0.55
                        }
                    }
                    Text {
                        text: "×"
                        color: window.textMuted
                        font.pixelSize: 14
                    }
                    Text {
                        text: "高"
                        color: window.textMain
                        font.pixelSize: 11
                    }
                    SpinBox {
                        id: windowHeightSpinBox
                        Layout.preferredWidth: 132
                        Layout.preferredHeight: 36
                        from: window.minimumWindowHeight
                        to: window.maximumAllowedWindowHeight
                        stepSize: 10
                        editable: true
                        leftPadding: 8
                        rightPadding: 24
                        enabled: !window.resolutionLocked
                        Accessible.name: "窗口高度，像素"
                        onValueModified: window.height = value
                        Binding {
                            target: windowHeightSpinBox
                            property: "value"
                            value: window.height
                            when: !windowHeightSpinBox.activeFocus
                        }
                        contentItem: TextInput {
                            text: windowHeightSpinBox.displayText
                            color: window.textMain
                            selectionColor: window.accent
                            selectedTextColor: window.onAccent
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            readOnly: !windowHeightSpinBox.editable
                            validator: windowHeightSpinBox.validator
                            inputMethodHints: Qt.ImhDigitsOnly
                        }
                        up.indicator: Rectangle {
                            implicitWidth: 18
                            implicitHeight: 14
                            x: parent.width - width - 4
                            y: 4
                            radius: 3
                            color: windowHeightSpinBox.hovered ? window.tileSurface : "transparent"
                            Text {
                                anchors.centerIn: parent
                                text: "⌃"
                                color: window.textMuted
                                font.pixelSize: 10
                            }
                        }
                        down.indicator: Rectangle {
                            implicitWidth: 18
                            implicitHeight: 14
                            x: parent.width - width - 4
                            y: parent.height - height - 4
                            radius: 3
                            color: windowHeightSpinBox.hovered ? window.tileSurface : "transparent"
                            Text {
                                anchors.centerIn: parent
                                text: "⌄"
                                color: window.textMuted
                                font.pixelSize: 10
                            }
                        }
                        background: Rectangle {
                            radius: 7
                            color: window.inputSurface
                            border.color: windowHeightSpinBox.activeFocus ? window.accent : window.line
                            opacity: windowHeightSpinBox.enabled ? 1 : 0.55
                        }
                    }
                    Item { Layout.fillWidth: true }
                    ThemeCheckBox {
                        id: resolutionLockCheckBox
                        themeTokens: window
                        text: "锁定分辨率"
                        checked: window.resolutionLocked
                        Accessible.name: "锁定窗口分辨率，禁止拖拽调整大小"
                        onToggled: {
                            windowSizeSaveTimer.stop()
                            appSettings.windowSizeWidth = window.width
                            appSettings.windowSizeHeight = window.height
                            appSettings.resolutionLocked = checked
                        }
                    }
                }
            }

            GlassGradientStudio {
                Layout.fillWidth: true
                visible: settingsPage.activeSection === "glass"
                settings: appSettings
                themeTokens: window
            }


            SettingsSection {
                Layout.fillWidth: true
                visible: settingsPage.activeSection === "privacy" && Qt.platform.os === "windows"
                heading: "全局快捷键"
                description: "录制呼出历史窗口的组合键"
                iconText: "keyboard"
                iconColor: window.accent
                surfaceColor: window.cardSurface
                borderColor: window.line
                titleColor: window.textMain
                subtitleColor: window.textMuted
                ColumnLayout {
                    id: hotkeySection
                    Layout.fillWidth: true
                    spacing: 8
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 16
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 3
                            Text { text: "唤醒面板"; color: window.textMain; font.pixelSize: 12; font.weight: Font.Medium }
                            Text {
                                Layout.fillWidth: true
                                text: window.hotkeyCaptureActive ? "按下至少包含一个 Ctrl、Alt、Shift 或 Windows 键的组合。" : "点击当前快捷键后，直接按下要录制的组合键。"
                                color: window.textMuted
                                font.pixelSize: 11
                                wrapMode: Text.Wrap
                            }
                        }
                        Button {
                            id: hotkeyCaptureButton
                            Layout.preferredWidth: 190
                            activeFocusOnTab: true
                            text: window.hotkeyCaptureActive ? "请按下组合键…（Esc 取消）" :
                                  (appSettings.globalHotkey.length > 0 ? appSettings.globalHotkey : "尚未设置")
                            Accessible.name: window.hotkeyCaptureActive ? "正在录制全局快捷键，按 Escape 取消" :
                                             "当前全局快捷键：" + text + "，点击后录制"
                            onClicked: window.beginHotkeyCapture()
                            onActiveFocusChanged: if (!activeFocus) window.cancelHotkeyCapture()
                            Keys.onPressed: function(event) {
                                if (!window.hotkeyCaptureActive)
                                    return
                                event.accepted = true
                                if (event.key === Qt.Key_Escape) {
                                    window.cancelHotkeyCapture()
                                    return
                                }
                                window.applyCapturedHotkey(event.key, event.modifiers)
                            }
                            background: Rectangle {
                                radius: 5
                                color: hotkeyCaptureButton.activeFocus ? window.tileSurface : window.inputSurface
                                border.color: window.hotkeyCaptureActive ? window.accent : window.line
                            }
                            contentItem: Text {
                                text: hotkeyCaptureButton.text
                                color: window.hotkeyCaptureActive ? window.accent : window.textMain
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                font.pixelSize: 12
                            }
                        }
                    }
                }
            }

            SettingsSection {
                Layout.fillWidth: true
                id: retentionSection
                visible: settingsPage.activeSection === "storage"
                heading: "定时删除"
                description: "保留近期非收藏记录，收藏始终保留"
                iconText: "clock"
                iconColor: window.accent
                surfaceColor: window.cardSurface
                borderColor: window.line
                titleColor: window.textMain
                subtitleColor: window.textMuted
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 12
                    ThemeCheckBox {
                        id: retentionEnabled
                        themeTokens: window
                        text: "启用自动删除过期记录"
                        checked: appSettings.retentionHours > 0
                        Accessible.name: text
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12
                        Text { text: "保留最近"; color: window.textMain }
                        SpinBox {
                            id: retentionDuration
                            Layout.preferredWidth: 140
                            enabled: retentionEnabled.checked
                            from: 1
                            to: retentionUnit.currentIndex === 1 ? 3650 : 87600
                            value: appSettings.retentionHours > 0
                                   ? (retentionUnit.currentIndex === 1 ? appSettings.retentionHours / 24
                                                                       : appSettings.retentionHours) : 30
                            editable: true
                            palette.text: window.textMain
                            palette.buttonText: window.textMain
                            palette.button: window.inputSurface
                            palette.base: window.inputSurface
                            palette.highlight: window.accent
                            Accessible.name: "非收藏历史保留时长"
                            background: Rectangle { radius: 5; color: window.inputSurface; border.color: parent.activeFocus ? window.accent : window.line }
                        }
                        ComboBox {
                            id: retentionUnit
                            Layout.preferredWidth: 90
                            enabled: retentionEnabled.checked
                            model: ["小时", "天"]
                            currentIndex: appSettings.retentionHours === 0 || appSettings.retentionHours % 24 === 0 ? 1 : 0
                            palette.text: window.textMain
                            palette.buttonText: window.textMain
                            palette.button: window.inputSurface
                            palette.base: window.surface
                            palette.highlight: window.accent
                            Accessible.name: "保留时长单位"
                            background: Rectangle { radius: 5; color: window.inputSurface; border.color: parent.activeFocus ? window.accent : window.line }
                        }
                        Item { Layout.fillWidth: true }
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "按最近一次采集时间计算；相同内容再次采集会续期。启用或修改期限后立即检查，运行期间每分钟检查一次。删除不可恢复，文件记录的源文件不会被删除。"
                        color: window.textMuted
                        font.pixelSize: 11
                        wrapMode: Text.Wrap
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12
                        Text {
                            Layout.fillWidth: true
                            text: appSettings.retentionHours > 0
                                  ? "当前：保留最近 " + appSettings.retentionHours + " 小时的非收藏记录"
                                  : "当前：永久保留，不自动删除"
                            color: window.textMuted
                            wrapMode: Text.Wrap
                            font.pixelSize: 11
                        }
                        SettingsActionButton {
                            id: applyRetentionButton
                            themeTokens: window
                            text: "应用保留设置"
                            primaryAction: (retentionEnabled.checked
                                            ? retentionDuration.value * (retentionUnit.currentIndex === 1 ? 24 : 1)
                                            : 0) !== appSettings.retentionHours
                            Accessible.name: text
                            onClicked: {
                                const hours = retentionEnabled.checked
                                        ? retentionDuration.value * (retentionUnit.currentIndex === 1 ? 24 : 1) : 0
                                appSettings.retentionHours = hours
                                if (appSettings.retentionHours !== hours)
                                    return
                                window.showStatusMessage(appSettings.retentionHours > 0
                                        ? "保留设置已生效，过期的非收藏记录将自动删除。" : "已关闭定时删除，历史将永久保留。")
                            }
                        }
                    }
                }
            }

            SettingsSection {
                id: maximumEntriesSection
                Layout.fillWidth: true
                visible: settingsPage.activeSection === "storage"
                heading: "总条目数量上限"
                description: "默认无限制，开启后清理最旧的非收藏记录"
                iconText: "layers"
                iconColor: window.accent
                surfaceColor: window.cardSurface
                borderColor: window.line
                titleColor: window.textMain
                subtitleColor: window.textMuted
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 12
                    ThemeCheckBox {
                        id: maximumEntriesEnabled
                        themeTokens: window
                        text: "启用总条目数量上限"
                        checked: appSettings.maximumEntries > 0
                        Accessible.name: text
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12
                        Text { text: "最多保存"; color: window.textMain }
                        SpinBox {
                            id: maximumEntriesValue
                            Layout.preferredWidth: 160
                            enabled: maximumEntriesEnabled.checked
                            from: 1
                            to: 2147483647
                            value: appSettings.maximumEntries > 0 ? appSettings.maximumEntries : 10000
                            editable: true
                            palette.text: window.textMain
                            palette.buttonText: window.textMain
                            palette.button: window.inputSurface
                            palette.base: window.inputSurface
                            palette.highlight: window.accent
                            Accessible.name: "历史总条目数量上限"
                            background: Rectangle { radius: 5; color: window.inputSurface; border.color: parent.activeFocus ? window.accent : window.line }
                        }
                        Text { text: "条"; color: window.textMain }
                        Item { Layout.fillWidth: true }
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "总数包含收藏。启用或修改后检查，采集新记录后继续检查；超过上限时从最旧的非收藏记录开始删除。收藏始终保留，若收藏数超过上限，实际总数仍会超过上限。删除不可恢复。"
                        color: window.textMuted
                        font.pixelSize: 11
                        wrapMode: Text.Wrap
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12
                        Text {
                            Layout.fillWidth: true
                            text: appSettings.maximumEntries > 0
                                  ? "当前：最多 " + appSettings.maximumEntries + " 条，收藏受保护"
                                  : "当前：无数量上限"
                            color: window.textMuted
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                        }
                        SettingsActionButton {
                            id: applyMaximumEntriesButton
                            themeTokens: window
                            text: "应用数量上限"
                            primaryAction: (maximumEntriesEnabled.checked ? maximumEntriesValue.value : 0)
                                           !== appSettings.maximumEntries
                            Accessible.name: text
                            onClicked: {
                                const count = maximumEntriesEnabled.checked ? maximumEntriesValue.value : 0
                                appSettings.maximumEntries = count
                                if (appSettings.maximumEntries !== count)
                                    return
                                window.showStatusMessage(appSettings.maximumEntries > 0
                                        ? "数量上限已生效，超限的非收藏记录将自动清理。" : "已关闭数量上限。")
                            }
                        }
                    }
                }
            }

            SettingsSection {
                Layout.fillWidth: true
                visible: settingsPage.activeSection === "privacy"
                heading: "剪贴板隐私"
                description: "暂停期间不记录，恢复时不补录"
                iconText: "pause"
                iconColor: window.accent
                surfaceColor: window.cardSurface
                borderColor: window.line
                titleColor: window.textMain
                subtitleColor: window.textMuted
                PrivacyControls {
                    Layout.fillWidth: true
                    capture: clipboardCapture
                    themeTokens: window
                    preferences: appSettings
                    foreground: window.textMain
                }
            }

            SettingsSection {
                Layout.fillWidth: true
                visible: settingsPage.activeSection === "storage"
                heading: "数据存储"
                description: "管理历史、主题、备份与数据目录"
                iconText: "database"
                iconColor: window.accent
                surfaceColor: window.cardSurface
                borderColor: window.line
                titleColor: window.textMain
                subtitleColor: window.textMuted
                ColumnLayout {
                    id: storageSection
                    Layout.fillWidth: true
                    spacing: 8
                    property var usage: ({})
                    function refreshUsage() { usage = appPaths.storageUsage() }
                    function mib(bytes) { return (Number(bytes || 0) / 1048576).toFixed(2) + " MiB" }
                    Timer {
                        interval: 5000
                        running: storageSection.visible && settingsWindow.visible
                        triggeredOnStart: true
                        repeat: true
                        onTriggered: storageSection.refreshUsage()
                    }
                    StorageUsageOverview {
                        Layout.fillWidth: true
                        usage: storageSection.usage
                        textColor: window.textMain
                        mutedColor: window.textMuted
                        trackColor: window.tagSurface
                        databaseColor: window.accent
                        imageColor: window.favoriteColor
                        cacheColor: window.kindAccent("文件")
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "历史容量软上限（MiB，0 为关闭）"
                        color: window.textMain
                        font.pixelSize: 12
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        SpinBox {
                            id: storageLimitInput
                            from: 0
                            to: 1048576
                            editable: true
                            value: appSettings.maximumStorageMiB
                            Accessible.name: "历史容量软上限，MiB"
                        }
                        SettingsActionButton {
                            themeTokens: window
                            text: "应用上限"
                            onClicked: {
                                appSettings.maximumStorageMiB = storageLimitInput.value
                                window.showStatusMessage(appSettings.maximumStorageMiB > 0
                                    ? "容量上限已生效，超限时逐批清理最旧的非收藏记录。" : "已关闭容量上限。")
                            }
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "上限针对数据库、日志和历史图片。自动清理始终保留收藏及其图片；收藏或数据库最低开销可能超过上限。缩略图缓存独立限额，可随时重建。备份、主题和其他缓存不计入历史上限。"
                              + (appSettings.maximumStorageMiB > 0 && Number(storageSection.usage.historyBytes || 0) > appSettings.maximumStorageMiB * 1048576
                                 ? "\n当前超出上限：后台正在清理，或剩余内容受收藏保护、文件被占用；请刷新检查。" : "")
                        color: window.textMuted
                        font.pixelSize: 11
                        wrapMode: Text.Wrap
                    }
                    RowLayout {
                        SettingsActionButton {
                            themeTokens: window
                            text: "刷新占用"
                            onClicked: storageSection.refreshUsage()
                        }
                        SettingsActionButton {
                            themeTokens: window
                            text: "清理缩略图缓存"
                            onClicked: {
                                const ok = appPaths.clearThumbnailCache()
                                storageSection.refreshUsage()
                                window.showStatusMessage(ok ? "缩略图缓存已清理，后续预览会自动重建。" : "部分缓存未能清理，请检查目录权限。")
                            }
                        }
                    }
                    Rectangle { Layout.fillWidth: true; height: 1; color: window.line }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 7
                        Text {
                            text: "导入旧版历史"
                            color: window.textMain
                            font.pixelSize: 12
                            font.weight: Font.Medium
                        }
                        Text {
                            Layout.fillWidth: true
                            text: "选择旧项目的 SQLite 数据库；程序会读取同级 images 文件夹。旧数据只读，重复导入可安全重试。"
                            color: window.textMuted
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            TextField {
                                Layout.fillWidth: true
                                readOnly: true
                                text: window.legacyDatabasePath
                                placeholderText: "尚未选择数据库"
                                color: window.textMain
                                placeholderTextColor: window.textMuted
                                Accessible.name: "所选旧版 SQLite 数据库路径"
                                background: Rectangle {
                                    radius: 7
                                    color: window.inputSurface
                                    border.color: parent.activeFocus ? window.accent : window.line
                                }
                            }
                            SettingsActionButton {
                                themeTokens: window
                                text: "选择数据库…"
                                Accessible.name: "选择旧版 SQLite 数据库"
                                onClicked: legacyDatabaseDialog.open()
                            }
                            SettingsActionButton {
                                themeTokens: window
                                text: "导入"
                                primaryAction: true
                                enabled: window.legacyDatabasePath.length > 0
                                onClicked: window.openImportDialog()
                            }
                        }
                    }
                    Rectangle { Layout.fillWidth: true; height: 1; color: window.line }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 7
                        visible: appPaths.allowsDataDirectoryChange
                        Text {
                            text: "备份与恢复"
                            color: window.textMain
                            font.pixelSize: 12
                            font.weight: Font.Medium
                        }
                        Text {
                            Layout.fillWidth: true
                            text: appPaths.pendingRestoreDirectory.length > 0
                                  ? "已安排下次启动时切换到恢复档案。"
                                  : "备份包含历史、图片、偏好和用户主题。备份文件夹未加密，请保存在自己信任的位置。"
                            color: window.textMuted
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            SettingsActionButton {
                                themeTokens: window
                                text: "创建备份…"
                                onClicked: backupFolderDialog.open()
                            }
                            SettingsActionButton {
                                themeTokens: window
                                text: "从备份恢复…"
                                enabled: appPaths.pendingDataDirectory.length === 0
                                         && appPaths.pendingRestoreDirectory.length === 0
                                onClicked: restoreFolderDialog.open()
                            }
                            SettingsActionButton {
                                themeTokens: window
                                text: "取消恢复"
                                visible: appPaths.pendingRestoreDirectory.length > 0
                                onClicked: {
                                    const canceled = appPaths.cancelRestore()
                                    window.storageErrorIsFailure = !canceled
                                    window.storageError = canceled
                                        ? "已取消下次启动时的恢复，已验证的副本仍保留。"
                                        : "无法取消恢复，请检查存储目录的写入权限。"
                                }
                            }
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        visible: appPaths.allowsDataDirectoryChange
                        height: 1
                        color: window.line
                    }
                    Text {
                        Layout.fillWidth: true
                        text: appPaths.allowsDataDirectoryChange
                              ? "选择一个可写的空文件夹。应用后重启，程序会在服务启动前复制数据；原目录保留。"
                              : "调试和测试模式固定使用独立的数据目录。"
                        color: window.textMuted
                        font.pixelSize: 11
                        wrapMode: Text.Wrap
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 52
                        color: window.inputSurface
                        border.color: window.line
                        radius: 5
                        Text {
                            anchors.fill: parent
                            anchors.margins: 9
                            text: window.pendingStorageDirectory
                            color: window.textMain
                            font.pixelSize: 11
                            wrapMode: Text.WrapAnywhere
                            maximumLineCount: 2
                            elide: Text.ElideMiddle
                            verticalAlignment: Text.AlignVCenter
                            Accessible.name: "当前选择的数据文件夹"
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Item { Layout.fillWidth: true }
                        SettingsActionButton {
                            id: storageFolderButton
                            themeTokens: window
                            enabled: appPaths.allowsDataDirectoryChange && appPaths.pendingRestoreDirectory.length === 0
                            text: "选择文件夹…"
                            Accessible.name: "选择数据存储文件夹"
                            onClicked: storageFolderDialog.open()
                        }
                        SettingsActionButton {
                            themeTokens: window
                            text: "取消迁移"
                            visible: appPaths.pendingDataDirectory.length > 0
                            onClicked: {
                                const canceled = appPaths.setDataDirectory(appPaths.currentDataDirectory)
                                window.storageErrorIsFailure = !canceled
                                if (canceled) {
                                    window.pendingStorageDirectory = appPaths.currentDataDirectory
                                    window.storageError = "已取消迁移，继续使用当前目录。"
                                } else {
                                    window.storageError = "无法取消迁移，请检查存储目录的写入权限。"
                                }
                            }
                        }
                        SettingsActionButton {
                            themeTokens: window
                            text: "安排迁移"
                            primaryAction: true
                            Accessible.name: "安排数据目录迁移，在下次启动时应用"
                            enabled: appPaths.allowsDataDirectoryChange
                                     && appPaths.pendingRestoreDirectory.length === 0
                                     && window.pendingStorageDirectory !== (appPaths.pendingDataDirectory.length > 0
                                                                          ? appPaths.pendingDataDirectory
                                                                          : appPaths.currentDataDirectory)
                            onClicked: {
                                if (appPaths.setDataDirectory(window.pendingStorageDirectory)) {
                                    window.storageError = "迁移已安排。重启后切换目录；本次运行继续使用原目录。"
                                    window.storageErrorIsFailure = false
                                } else {
                                    window.storageError = "无法应用：目标需为空且可写，软件存储目录也必须可写。"
                                    window.storageErrorIsFailure = true
                                }
                            }
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: window.storageError.length > 0
                        text: window.storageError
                        color: window.storageErrorIsFailure ? window.dangerColor : window.textMuted
                        font.pixelSize: 11
                        wrapMode: Text.Wrap
                    }
                }
            }
            SettingsSection {
                Layout.fillWidth: true
                visible: settingsPage.activeSection === "storage"
                heading: "危险操作"
                description: "清空后无法撤销"
                iconText: "trash"
                iconColor: window.dangerColor
                surfaceColor: window.cardSurface
                borderColor: window.dangerColor
                titleColor: window.dangerColor
                subtitleColor: window.textMuted
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 16
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 3
                            Text { text: "清空全部历史记录"; color: window.dangerColor; font.pixelSize: 12; font.weight: Font.Medium }
                            Text {
                                Layout.fillWidth: true
                                text: "立即删除全部剪贴板历史（包含收藏）及不再引用的图片文件。"
                                color: window.textMuted
                                font.pixelSize: 11
                                wrapMode: Text.Wrap
                            }
                        }
                        SettingsActionButton {
                            id: clearAllHistoryButton
                            themeTokens: window
                            text: "清空历史…"
                            Accessible.name: "清空全部历史记录"
                            onClicked: window.openClearDialog()
                        }
                    }
            }
            }
        }
    }
    }

    }
    }

}
