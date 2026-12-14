#include "windows_platform_controller.h"
#include "../../core/settings/app_settings.h"
#include "app_icon.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <dwmapi.h>

#include <QClipboard>
#include <QColor>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QCursor>
#include <QScreen>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocalSocket>
#include <QProcess>
#include <QThread>
#include <QSettings>
#include <QTimer>
#include <QUrl>
#include <QWindow>

#include <string>

namespace ClipboardHistory::Platform::Windows {
namespace {

constexpr UINT trayCallbackMessage = WM_APP + 17;
constexpr UINT trayShowCommand = 101;
constexpr UINT trayPauseCommand = 102;
constexpr UINT trayQuitCommand = 103;
constexpr UINT traySettingsCommand = 104;
constexpr UINT trayPinCommand = 105;
constexpr UINT hotkeyIdFirst = 0xC101;
constexpr UINT hotkeyIdSecond = 0xC102;
constexpr wchar_t trayWindowClassName[] = L"ClipboardHistory.TrayWindow";

UINT taskbarCreatedMessage()
{
    static const UINT msg = RegisterWindowMessageW(L"TaskbarCreated");
    return msg;
}
#ifdef CLIPBOARDHISTORY_TESTING
constexpr wchar_t autoStartRegistryKey[] = L"Software\\ClipboardHistory\\Testing\\Run";
#else
constexpr wchar_t autoStartRegistryKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
#endif
constexpr wchar_t autoStartValueName[] = L"ClipboardHistory";

bool mapVirtualKey(Qt::Key key, UINT *virtualKey)
{
    const int value = static_cast<int>(key);
    if ((value >= static_cast<int>(Qt::Key_A) && value <= static_cast<int>(Qt::Key_Z))
        || (value >= static_cast<int>(Qt::Key_0) && value <= static_cast<int>(Qt::Key_9))) {
        *virtualKey = static_cast<UINT>(value);
        return true;
    }
    if (value >= static_cast<int>(Qt::Key_F1) && value <= static_cast<int>(Qt::Key_F24)) {
        *virtualKey = VK_F1 + static_cast<UINT>(value - static_cast<int>(Qt::Key_F1));
        return true;
    }

    switch (key) {
    case Qt::Key_Space: *virtualKey = VK_SPACE; return true;
    case Qt::Key_Tab: *virtualKey = VK_TAB; return true;
    case Qt::Key_Return: *virtualKey = VK_RETURN; return true;
    case Qt::Key_Enter: *virtualKey = VK_RETURN; return true;
    case Qt::Key_Escape: *virtualKey = VK_ESCAPE; return true;
    case Qt::Key_Insert: *virtualKey = VK_INSERT; return true;
    case Qt::Key_Delete: *virtualKey = VK_DELETE; return true;
    case Qt::Key_Home: *virtualKey = VK_HOME; return true;
    case Qt::Key_End: *virtualKey = VK_END; return true;
    case Qt::Key_PageUp: *virtualKey = VK_PRIOR; return true;
    case Qt::Key_PageDown: *virtualKey = VK_NEXT; return true;
    case Qt::Key_Left: *virtualKey = VK_LEFT; return true;
    case Qt::Key_Up: *virtualKey = VK_UP; return true;
    case Qt::Key_Right: *virtualKey = VK_RIGHT; return true;
    case Qt::Key_Down: *virtualKey = VK_DOWN; return true;
    default: return false;
    }
}

bool parseHotkey(const QString &text, UINT *modifiers, UINT *virtualKey)
{
    QKeyCombination combination;
    if (!Core::parseGlobalHotkey(text, &combination))
        return false;
    if (text.trimmed().isEmpty())
        return true;

    const auto keyModifiers = combination.keyboardModifiers();
    UINT nativeModifiers = MOD_NOREPEAT;
    if (keyModifiers & Qt::ControlModifier) nativeModifiers |= MOD_CONTROL;
    if (keyModifiers & Qt::AltModifier) nativeModifiers |= MOD_ALT;
    if (keyModifiers & Qt::ShiftModifier) nativeModifiers |= MOD_SHIFT;
    if (keyModifiers & Qt::MetaModifier) nativeModifiers |= MOD_WIN;
    if (!mapVirtualKey(combination.key(), virtualKey))
        return false;

    *modifiers = nativeModifiers;
    return true;
}

LRESULT CALLBACK trayWindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    auto *controller = reinterpret_cast<WindowsPlatformController *>(
        GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        const auto *create = reinterpret_cast<const CREATESTRUCTW *>(lParam);
        controller = static_cast<WindowsPlatformController *>(create->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(controller));
    }
    if (controller) {
        if (message == WM_HOTKEY) {
            controller->processTrayMessage(message, static_cast<quintptr>(wParam));
            return 0;
        }
        if (message == trayCallbackMessage) {
            controller->processTrayMessage(message, static_cast<quintptr>(lParam));
            return 0;
        }
        if (message == WM_COMMAND) {
            controller->processTrayMessage(message, LOWORD(wParam));
            return 0;
        }
        if (taskbarCreatedMessage() != 0 && message == taskbarCreatedMessage()) {
            controller->processTrayMessage(message, 0);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

} // namespace

WindowsPlatformController::WindowsPlatformController(bool systemStartupAllowed, QObject *parent)
    : QObject(parent), m_systemStartupAllowed(systemStartupAllowed)
{
    connect(&m_server, &QLocalServer::newConnection,
            this, &WindowsPlatformController::acceptConnections);
}

WindowsPlatformController::~WindowsPlatformController()
{
    if (m_trayWindow) {
        const HWND hwnd = static_cast<HWND>(m_trayWindow);
        if (m_hotkeyId)
            UnregisterHotKey(hwnd, m_hotkeyId);
        NOTIFYICONDATAW icon{};
        icon.cbSize = sizeof(icon);
        icon.hWnd = hwnd;
        icon.uID = 1;
        Shell_NotifyIconW(NIM_DELETE, &icon);
        DestroyWindow(hwnd);
    }
    if (m_server.isListening()) {
        m_server.close();
        QLocalServer::removeServer(m_serverName);
    }
    if (m_instanceMutex)
        CloseHandle(static_cast<HANDLE>(m_instanceMutex));
}

WindowsPlatformController::InstanceResult
WindowsPlatformController::acquireSingleInstance(const QString &instanceKey, const QString &lockDirectory)
{
    if (instanceKey.trimmed().isEmpty() || lockDirectory.trimmed().isEmpty()) {
        setError(QStringLiteral("单实例标识不能为空"));
        return InstanceResult::Error;
    }
    const QString keyHash = QString::fromLatin1(QCryptographicHash::hash(
        instanceKey.toUtf8(), QCryptographicHash::Sha256).toHex());
    m_serverName = QStringLiteral("ClipboardHistory-%1").arg(keyHash);
    const QString lockName = QStringLiteral("ClipboardHistory-%1.lock").arg(keyHash);
    const std::wstring mutexName = (QStringLiteral("Local\\ClipboardHistory-%1").arg(keyHash)).toStdWString();
    HANDLE mutex = CreateMutexW(nullptr, FALSE, mutexName.c_str());
    if (!mutex) {
        setError(QStringLiteral("无法创建单实例互斥对象（Windows 错误码 %1）").arg(GetLastError()));
        return InstanceResult::Error;
    }
    m_instanceMutex = mutex;
    const bool alreadyRunning = GetLastError() == ERROR_ALREADY_EXISTS;
    const QString canonicalLockDirectory = QFileInfo(lockDirectory).canonicalFilePath();
    if (canonicalLockDirectory.isEmpty()) {
        setError(QStringLiteral("单实例锁目录不可用"));
        return InstanceResult::Error;
    }
    if (alreadyRunning) {
        if (forwardActivationRequest())
            return InstanceResult::Forwarded;
        setError(QStringLiteral("已有应用实例，但无法转发激活请求"));
        return InstanceResult::Error;
    }

    m_instanceLock = std::make_unique<QLockFile>(QDir(canonicalLockDirectory).filePath(lockName));
    m_instanceLock->setStaleLockTime(0);
    if (m_instanceLock->tryLock(0)) {
        QLocalServer::removeServer(m_serverName);
        if (m_server.listen(m_serverName))
            return InstanceResult::Primary;
        setError(QStringLiteral("无法建立单实例服务：%1").arg(m_server.errorString()));
        m_instanceLock.reset();
        CloseHandle(mutex);
        m_instanceMutex = nullptr;
        return InstanceResult::Error;
    }
    setError(QStringLiteral("已有实例占用数据目录，无法建立单实例服务"));
    CloseHandle(mutex);
    m_instanceMutex = nullptr;
    return InstanceResult::Error;
}

bool WindowsPlatformController::forwardActivationRequest()
{
    QLocalSocket socket;
    for (int attempt = 0; attempt < 10 && socket.state() == QLocalSocket::UnconnectedState; ++attempt) {
        socket.connectToServer(m_serverName);
        if (socket.waitForConnected(100))
            break;
        socket.abort();
        QThread::msleep(50);
    }
    if (socket.state() == QLocalSocket::ConnectedState) {
        socket.write("show\n");
        const bool forwarded = socket.waitForBytesWritten(1000);
        socket.disconnectFromServer();
        if (forwarded)
            return true;
    }
    return false;
}

bool WindowsPlatformController::animationsEnabled() const
{
    BOOL enabled = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0);
    return enabled;
}

// Called only when the user releases the eyedropper. Read a single pixel.
QString WindowsPlatformController::pickCursorColor() const
{
    POINT cursor{};
    if (!GetCursorPos(&cursor))
        return {};
    const auto dc = GetDC(nullptr);
    if (!dc)
        return {};
    const auto pixel = GetPixel(dc, cursor.x, cursor.y);
    ReleaseDC(nullptr, dc);
    if (pixel == CLR_INVALID)
        return {};
    return QColor(GetRValue(pixel), GetGValue(pixel), GetBValue(pixel)).name();
}

bool WindowsPlatformController::enableGlass(QObject *target, bool dark)
{
    auto *window = qobject_cast<QWindow *>(target);
    if (!window || !window->isVisible() || QGuiApplication::platformName() != QStringLiteral("windows"))
        return false;

    const HWND hwnd = reinterpret_cast<HWND>(window->winId());
    // Numeric DWMWA values keep builds compatible with older MinGW headers.
    constexpr DWORD immersiveDarkMode = 20, cornerPreference = 33, systemBackdropType = 38;
    const BOOL useDarkMode = dark;
    const int roundCorners = 2;
    const int transientWindow = 3; // DWMSBT_TRANSIENTWINDOW (desktop acrylic)
    DwmSetWindowAttribute(hwnd, immersiveDarkMode, &useDarkMode, sizeof(useDarkMode));
    DwmSetWindowAttribute(hwnd, cornerPreference, &roundCorners, sizeof(roundCorners));
    HIGHCONTRASTW contrast{};
    contrast.cbSize = sizeof(contrast);
    const bool highContrast = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0)
                              && (contrast.dwFlags & HCF_HIGHCONTRASTON);
    const QSettings personalization(
        QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize"),
        QSettings::NativeFormat);
    const bool transparent = !highContrast
        && personalization.value(QStringLiteral("EnableTransparency"), true).toBool();

    // Qt's frameless alpha windows use WS_EX_LAYERED. The system backdrop can
    // report success but draw an almost solid tint on these windows. Request a
    // low-tint acrylic surface when the optional composition entry point exists.
    struct AccentPolicy { int state; DWORD flags; DWORD tint; int animation; };
    struct AttributeData { int attribute; void *value; SIZE_T size; };
    using SetComposition = BOOL (WINAPI *)(HWND, AttributeData *);
    static const auto compose = reinterpret_cast<SetComposition>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetWindowCompositionAttribute"));
    if (compose) {
        constexpr int acrylicBlur = 4, accentPolicy = 19;
        AccentPolicy policy{transparent ? acrylicBlur : 0, 0, dark ? 0x11000000u : 0x11ffffffu, 0};
        AttributeData data{accentPolicy, &policy, sizeof(policy)};
        if (compose(hwnd, &data) && transparent)
            return true;
    }
    if (!transparent)
        return false;
    if (FAILED(DwmSetWindowAttribute(hwnd, systemBackdropType, &transientWindow, sizeof(transientWindow))))
        return false;
    const MARGINS fullFrame{-1, -1, -1, -1};
    return SUCCEEDED(DwmExtendFrameIntoClientArea(hwnd, &fullFrame));
}

bool WindowsPlatformController::setWindow(QWindow *window)
{
    m_window = window;
    if (!window) {
        setError(QStringLiteral("托盘初始化失败：主窗口为空"));
        return false;
    }
    connect(window, &QWindow::activeChanged, this, [this] {
        if (m_window && !m_window->isActive())
            rememberForegroundWindow();
    });
    return createTrayWindow();
}

bool WindowsPlatformController::createTrayWindow()
{
    if (m_trayWindow)
        return true;

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = trayWindowProc;
    windowClass.hInstance = GetModuleHandleW(nullptr);
    windowClass.lpszClassName = trayWindowClassName;
    if (!RegisterClassExW(&windowClass) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        setError(QStringLiteral("托盘窗口初始化失败（Windows 错误码 %1）").arg(GetLastError()));
        setTrayAvailable(false);
        return false;
    }

    HWND hwnd = CreateWindowExW(WS_EX_TOOLWINDOW, trayWindowClassName, L"Clipboard History",
                                WS_POPUP, 0, 0, 0, 0, nullptr, nullptr,
                                GetModuleHandleW(nullptr), this);
    if (!hwnd) {
        setError(QStringLiteral("托盘窗口创建失败（Windows 错误码 %1）").arg(GetLastError()));
        setTrayAvailable(false);
        return false;
    }

    NOTIFYICONDATAW icon{};
    icon.cbSize = sizeof(icon);
    icon.hWnd = hwnd;
    icon.uID = 1;
    icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    icon.uCallbackMessage = trayCallbackMessage;
    icon.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_CLIPBOARD_HISTORY));
    if (!icon.hIcon)
        icon.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wcscpy_s(icon.szTip, m_capturePaused ? L"剪切板历史（已暂停监听）" : L"剪切板历史");
    if (!Shell_NotifyIconW(NIM_ADD, &icon)) {
        const DWORD error = GetLastError();
        DestroyWindow(hwnd);
        setError(QStringLiteral("系统托盘不可用（Windows 错误码 %1）").arg(error));
        setTrayAvailable(false);
        return false;
    }
    m_trayWindow = hwnd;
    setTrayAvailable(true);
    return true;
}

bool WindowsPlatformController::setGlobalHotkey(const QString &sequence)
{
    UINT modifiers = 0;
    UINT virtualKey = 0;
    if (!parseHotkey(sequence, &modifiers, &virtualKey)) {
        const QString error = QStringLiteral("全局热键格式无效；请使用 Ctrl+Shift+V 形式的单键组合");
        setError(error);
        emit hotkeyRegistrationFailed(error);
        return false;
    }
    if (sequence.trimmed().isEmpty()) {
        if (m_hotkeyId && m_trayWindow)
            UnregisterHotKey(static_cast<HWND>(m_trayWindow), m_hotkeyId);
        m_hotkeyId = 0;
        m_globalHotkey.clear();
        emit globalHotkeyChanged();
        setError({});
        return true;
    }
    if (!m_trayWindow) {
        const QString error = QStringLiteral("全局热键注册失败：Windows 平台窗口尚未初始化");
        setError(error);
        emit hotkeyRegistrationFailed(error);
        return false;
    }

    const UINT nextId = m_hotkeyId == hotkeyIdFirst ? hotkeyIdSecond : hotkeyIdFirst;
    if (!RegisterHotKey(static_cast<HWND>(m_trayWindow), nextId, modifiers, virtualKey)) {
        const DWORD code = GetLastError();
        wchar_t systemMessage[512]{};
        FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                       nullptr, code, 0, systemMessage, 512, nullptr);
        const QString reason = code == ERROR_HOTKEY_ALREADY_REGISTERED
            ? QStringLiteral("该组合键已被其他程序或系统功能占用，请选择其他组合键。")
            : QString::fromWCharArray(systemMessage).trimmed();
        const QString error = QStringLiteral("无法注册快捷键“%1”：%2（Windows 错误码 %3）")
            .arg(sequence.trimmed(), reason.isEmpty() ? QStringLiteral("Windows 未提供具体原因。") : reason)
            .arg(code);
        setError(error);
        emit hotkeyRegistrationFailed(error);
        return false;
    }

    if (m_hotkeyId)
        UnregisterHotKey(static_cast<HWND>(m_trayWindow), m_hotkeyId);
    m_hotkeyId = nextId;
    m_globalHotkey = sequence.trimmed();
    emit globalHotkeyChanged();
    setError({});
    return true;
}

bool WindowsPlatformController::setAutoStartEnabled(bool enabled)
{
    if (!m_systemStartupAllowed) {
        setError(QStringLiteral("调试或测试模式不修改 Windows 开机启动。"));
        return false;
    }
    HKEY runKey = nullptr;
    LONG status = enabled
        ? RegCreateKeyExW(HKEY_CURRENT_USER, autoStartRegistryKey, 0, nullptr, 0,
                          KEY_SET_VALUE, nullptr, &runKey, nullptr)
        : RegOpenKeyExW(HKEY_CURRENT_USER, autoStartRegistryKey, 0, KEY_SET_VALUE, &runKey);
    if (!enabled && status == ERROR_FILE_NOT_FOUND) {
        setError({});
        return true;
    }
    if (status != ERROR_SUCCESS) {
        setError(QStringLiteral("开机启动设置失败（Windows 错误码 %1）").arg(status));
        return false;
    }

    if (enabled) {
        const QString executable = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
        const std::wstring command = QStringLiteral("\"%1\" --startup").arg(executable).toStdWString();
        status = RegSetValueExW(runKey, autoStartValueName, 0, REG_SZ,
                                reinterpret_cast<const BYTE *>(command.c_str()),
                                static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
    } else {
        status = RegDeleteValueW(runKey, autoStartValueName);
        if (status == ERROR_FILE_NOT_FOUND)
            status = ERROR_SUCCESS;
    }
    RegCloseKey(runKey);

    if (status != ERROR_SUCCESS) {
        setError(QStringLiteral("开机启动设置失败（Windows 错误码 %1）").arg(status));
        return false;
    }
    setError({});
    return true;
}

void WindowsPlatformController::keepWindowOnScreen(QObject *target) const
{
    auto *window = qobject_cast<QWindow *>(target);
    if (!window || !window->screen())
        return;
    const QRect area = window->screen()->availableGeometry();
    if (!area.contains(window->geometry())) {
        window->setPosition(qBound(area.x(), window->x(), area.x() + qMax(0, area.width() - window->width())),
                            qBound(area.y(), window->y(), area.y() + qMax(0, area.height() - window->height())));
    }
}

void WindowsPlatformController::centerWindow(QObject *target) const
{
    auto *window = qobject_cast<QWindow *>(target);
    auto *screen = QGuiApplication::screenAt(QCursor::pos());
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    if (!window || !screen)
        return;

    // QScreen and QWindow both use logical pixels, including on mixed-DPI desktops.
    const QRect area = screen->availableGeometry();
    const QSize size = window->size().boundedTo(area.size()).expandedTo(window->minimumSize());
    window->setGeometry(area.x() + qMax(0, (area.width() - size.width()) / 2),
                        area.y() + qMax(0, (area.height() - size.height()) / 2),
                        size.width(), size.height());
}

void WindowsPlatformController::showWindow()
{
    rememberForegroundWindow();
    emit activationRequested();
    if (m_window) {
        if (m_window->visibility() == QWindow::Minimized)
            m_window->showNormal();
        centerWindow(m_window);
        m_window->show();
        m_window->raise();
        m_window->requestActivate();
    }
}

void WindowsPlatformController::rememberForegroundWindow()
{
    const HWND foreground = GetForegroundWindow();
    const HWND appWindow = m_window ? reinterpret_cast<HWND>(m_window->winId()) : nullptr;
    if (foreground && foreground != appWindow && foreground != static_cast<HWND>(m_trayWindow))
        m_previousWindow = foreground;
}

bool WindowsPlatformController::pasteToPreviousWindow()
{
    const HWND target = static_cast<HWND>(m_previousWindow);
    if (!target || !IsWindow(target) || !m_window)
        return false;

    if (!SetForegroundWindow(target) && GetForegroundWindow() != target) {
        setError(QStringLiteral("无法恢复之前的窗口，内容仍已复制到剪贴板。"));
        return false;
    }
    m_window->hide();
    QTimer::singleShot(100, this, [this, target] {
        const auto restoreWindow = [this] {
            if (!m_window)
                return;
            centerWindow(m_window);
            m_window->show();
            m_window->raise();
            m_window->requestActivate();
        };
        if (!IsWindow(target) || GetForegroundWindow() != target) {
            setError(QStringLiteral("无法恢复之前的窗口，内容仍已复制到剪贴板。"));
            restoreWindow();
            return;
        }
        INPUT input[4]{};
        input[0].type = INPUT_KEYBOARD;
        input[0].ki.wVk = VK_CONTROL;
        input[1].type = INPUT_KEYBOARD;
        input[1].ki.wVk = 'V';
        input[2] = input[1];
        input[2].ki.dwFlags = KEYEVENTF_KEYUP;
        input[3] = input[0];
        input[3].ki.dwFlags = KEYEVENTF_KEYUP;
        if (SendInput(4, input, sizeof(INPUT)) != 4) {
            setError(QStringLiteral("自动粘贴失败，内容仍已复制到剪贴板。"));
            restoreWindow();
        } else {
            setError({});
        }
    });
    return true;
}

void WindowsPlatformController::hideToTray()
{
    if (m_window)
        m_window->hide();
}

void WindowsPlatformController::toggleWindow()
{
    if (m_window && m_window->isVisible() && m_window->visibility() != QWindow::Minimized)
        hideToTray();
    else
        showWindow();
}

void WindowsPlatformController::setCapturePaused(bool paused)
{
    if (m_capturePaused == paused)
        return;
    m_capturePaused = paused;
    if (m_trayWindow) {
        NOTIFYICONDATAW icon{};
        icon.cbSize = sizeof(icon);
        icon.hWnd = static_cast<HWND>(m_trayWindow);
        icon.uID = 1;
        icon.uFlags = NIF_TIP;
        wcscpy_s(icon.szTip, m_capturePaused ? L"剪切板历史（已暂停监听）" : L"剪切板历史");
        Shell_NotifyIconW(NIM_MODIFY, &icon);
    }
    emit capturePausedChanged();
}

void WindowsPlatformController::quit()
{
    emit quitRequested();
}

bool WindowsPlatformController::openExternalLink(const QString &urlText)
{
    const QUrl url(urlText.trimmed());
    if (!url.isValid()
        || (url.scheme().compare(QStringLiteral("http"), Qt::CaseInsensitive) != 0
            && url.scheme().compare(QStringLiteral("https"), Qt::CaseInsensitive) != 0)) {
        return false;
    }
    const std::wstring wide = url.toString(QUrl::FullyEncoded).toStdWString();
    const auto result = reinterpret_cast<qintptr>(
        ShellExecuteW(nullptr, L"open", wide.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
    return result > 32;
}

bool WindowsPlatformController::openImageInDefaultApp(const QUrl &imageUrl)
{
    if (!imageUrl.isLocalFile())
        return false;
    const QFileInfo image(imageUrl.toLocalFile());
    if (!image.isFile() || image.suffix().compare(QStringLiteral("png"), Qt::CaseInsensitive) != 0)
        return false;
    const std::wstring path = QDir::toNativeSeparators(image.absoluteFilePath()).toStdWString();
    const auto result = reinterpret_cast<qintptr>(
        ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
    return result > 32;
}

bool WindowsPlatformController::revealFileInExplorer(const QString &filePath)
{
    QString target;
    for (const QString &line : filePath.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const QString trimmed = line.trimmed();
        if (!trimmed.isEmpty() && QFileInfo::exists(trimmed)) {
            target = QDir::toNativeSeparators(trimmed);
            break;
        }
    }
    if (target.isEmpty())
        return false;
    return QProcess::startDetached(QStringLiteral("explorer.exe"),
                                   {QStringLiteral("/select,%1").arg(target)});
}

bool WindowsPlatformController::copyPlainText(const QString &text)
{
    QClipboard *clipboard = QGuiApplication::clipboard();
    if (!clipboard || text.isEmpty())
        return false;
    clipboard->setText(text);
    return true;
}

void WindowsPlatformController::acceptConnections()
{
    while (QLocalSocket *socket = m_server.nextPendingConnection()) {
        QTimer::singleShot(5000, socket, [socket] { socket->abort(); });
        connect(socket, &QLocalSocket::readyRead, this, [this, socket] {
            const QByteArray request = socket->readAll().trimmed();
            if (request == "show")
                showWindow();
            socket->disconnectFromServer();
        });
        connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
    }
}

void WindowsPlatformController::processTrayMessage(quintptr message, quintptr data)
{
    if (taskbarCreatedMessage() != 0 && message == taskbarCreatedMessage()) {
        if (m_trayWindow) {
            NOTIFYICONDATAW icon{};
            icon.cbSize = sizeof(icon);
            icon.hWnd = static_cast<HWND>(m_trayWindow);
            icon.uID = 1;
            icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
            icon.uCallbackMessage = trayCallbackMessage;
            icon.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_CLIPBOARD_HISTORY));
            if (!icon.hIcon)
                icon.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
            wcscpy_s(icon.szTip, m_capturePaused ? L"剪切板历史（已暂停监听）" : L"剪切板历史");
            Shell_NotifyIconW(NIM_ADD, &icon);
        }
        return;
    }

    if (message == WM_HOTKEY) {
        if (data == m_hotkeyId) {
            emit globalHotkeyActivated();
            toggleWindow();
        }
        return;
    }

    if (message == trayCallbackMessage) {
        const UINT event = LOWORD(data);
        if (event == WM_LBUTTONUP)
            toggleWindow();
        if (event == WM_RBUTTONUP || event == WM_CONTEXTMENU) {
            HMENU menu = CreatePopupMenu();
            if (!menu)
                return;
            AppendMenuW(menu, MF_STRING, trayShowCommand, L"显示窗口");
            AppendMenuW(menu, MF_STRING, trayPauseCommand,
                        m_capturePaused ? L"恢复监听" : L"暂停监听");
            const bool pinned = m_window && (m_window->flags() & Qt::WindowStaysOnTopHint);
            AppendMenuW(menu, MF_STRING, trayPinCommand,
                        pinned ? L"取消窗口置顶" : L"窗口置顶");
            AppendMenuW(menu, MF_STRING, traySettingsCommand, L"偏好设置");
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(menu, MF_STRING, trayQuitCommand, L"退出");
            POINT point{};
            GetCursorPos(&point);
            rememberForegroundWindow();
            SetForegroundWindow(static_cast<HWND>(m_trayWindow));
            TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, point.x, point.y, 0,
                           static_cast<HWND>(m_trayWindow), nullptr);
            DestroyMenu(menu);
        }
        return;
    }

    if (message == WM_COMMAND) {
        switch (static_cast<UINT>(data)) {
        case trayShowCommand: showWindow(); break;
        case trayPauseCommand: emit pauseToggleRequested(); break;
        case trayPinCommand: emit pinToggleRequested(); break;
        case traySettingsCommand:
            emit settingsRequested();
            break;
        case trayQuitCommand: quit(); break;
        default: break;
        }
    }
}

void WindowsPlatformController::setError(const QString &error)
{
    if (m_lastError == error)
        return;
    m_lastError = error;
    emit lastErrorChanged();
}

void WindowsPlatformController::setTrayAvailable(bool available)
{
    if (m_trayAvailable == available)
        return;
    m_trayAvailable = available;
    emit trayAvailableChanged();
}

} // namespace ClipboardHistory::Platform::Windows
