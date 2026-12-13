#include "clipboard_capture.h"

#include <QClipboard>
#include <QFileInfo>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif
#include <QDir>
#include <QMimeData>
#include <QStringList>
#include <QThread>
#include <QUrl>
#include <QtEndian>

#include <algorithm>

namespace ClipboardHistory::Core {
namespace {

bool isSensitive(const QMimeData &mimeData)
{
    for (const QString &format : mimeData.formats()) {
        const QString lowerFormat = format.toLower();
        if (lowerFormat.contains(QStringLiteral("excludeclipboardcontentfrommonitorprocessing"))
            || lowerFormat.contains(QStringLiteral("x-kde-passwordmanagerhint"))) {
            return true;
        }

        if (lowerFormat.contains(QStringLiteral("canincludeinclipboardhistory"))) {
            const QByteArray value = mimeData.data(format);
            if (value.size() != qsizetype(sizeof(quint32))
                || qFromLittleEndian<quint32>(
                       reinterpret_cast<const uchar *>(value.constData())) != 1) {
                return true;
            }
        }
    }
    return false;
}

bool isWebUrl(const QUrl &url)
{
    return url.isValid()
        && (url.scheme().compare(QStringLiteral("http"), Qt::CaseInsensitive) == 0
            || url.scheme().compare(QStringLiteral("https"), Qt::CaseInsensitive) == 0);
}

bool fitsSnapshotBudget(const QString &text)
{
    return text.size() <= ClipboardCapture::maxSnapshotBytes() / qsizetype(sizeof(QChar));
}

ClipboardCapture::Snapshot failure(ClipboardCapture::Error error)
{
    return {{}, error};
}

} // namespace

ClipboardCapture::ClipboardCapture(QClipboard *clipboard, HistoryTaskQueue *queue,
                                   QObject *parent)
    : QObject(parent),
      m_clipboard(clipboard),
      m_queue(queue)
{
    m_resumeTimer.setSingleShot(true);
    connect(&m_resumeTimer, &QTimer::timeout, this, [this] { setPaused(false); });
    Q_ASSERT(m_clipboard);
    Q_ASSERT(m_queue);

    connect(m_clipboard, &QClipboard::dataChanged,
            this, &ClipboardCapture::onClipboardChanged);
    connect(m_queue, &HistoryTaskQueue::initialized,
            this, &ClipboardCapture::onQueueInitialized);
    connect(m_queue, &HistoryTaskQueue::recordCompleted,
            this, &ClipboardCapture::onRecordCompleted);
}

ClipboardCapture::Snapshot ClipboardCapture::snapshot(const QMimeData &mimeData)
{
    if (isSensitive(mimeData))
        return failure(Error::Sensitive);

    if (mimeData.hasImage()) {
        const QImage image = qvariant_cast<QImage>(mimeData.imageData());
        if (image.isNull())
            return failure(Error::InvalidData);
        if (image.sizeInBytes() > maxSnapshotBytes())
            return failure(Error::TooLarge);
        return {{QStringLiteral("image"), {}, image}, Error::None};
    }

    if (mimeData.hasUrls()) {
        const QList<QUrl> urls = mimeData.urls();
        if (urls.isEmpty())
            return failure(Error::InvalidData);
        if (urls.size() > 256)
            return failure(Error::TooLarge);

        const bool allLocal = std::all_of(urls.cbegin(), urls.cend(),
                                          [](const QUrl &url) { return url.isLocalFile(); });
        const bool allWeb = std::all_of(urls.cbegin(), urls.cend(), isWebUrl);
        if (!allLocal && !allWeb)
            return failure(Error::Unsupported);

        QStringList entries;
        entries.reserve(urls.size());
        qsizetype totalUnits = 0;
        const qsizetype maxUnits = maxSnapshotBytes() / qsizetype(sizeof(QChar));
        for (const QUrl &url : urls) {
            const QString entry = allLocal ? QDir::toNativeSeparators(url.toLocalFile())
                                           : url.toString(QUrl::FullyEncoded);
            const qsizetype unitsWithSeparator = entry.size() + (entries.isEmpty() ? 0 : 1);
            if (unitsWithSeparator > maxUnits - totalUnits)
                return failure(Error::TooLarge);
            totalUnits += unitsWithSeparator;
            entries.append(entry);
        }

        const QString content = entries.join(QLatin1Char('\n'));
        return {{allLocal ? QStringLiteral("path") : QStringLiteral("link"), content, {}},
                Error::None};
    }

    if (mimeData.hasText()) {
        const QString content = mimeData.text();
        if (content.isEmpty())
            return failure(Error::Empty);
        if (!fitsSnapshotBudget(content))
            return failure(Error::TooLarge);

        const QUrl url(content.trimmed());
        if (content == content.trimmed() && isWebUrl(url))
            return {{QStringLiteral("link"), url.toString(QUrl::FullyEncoded), {}}, Error::None};
        return {{QStringLiteral("text"), content, {}}, Error::None};
    }

    return failure(mimeData.formats().isEmpty() ? Error::Empty : Error::Unsupported);
}

void ClipboardCapture::onClipboardChanged()
{
    captureCurrentClipboard();
}

void ClipboardCapture::onQueueInitialized(const HistoryServiceStatus &status)
{
    m_queueReady = static_cast<bool>(status);
    if (!status)
        emit initializationFailed(status);
    else
        captureCurrentClipboard();
}

void ClipboardCapture::onRecordCompleted(const HistoryRecordResult &result)
{
    if (!result.status)
        emit recordFailed(result);
}

void ClipboardCapture::setPaused(bool paused)
{
    m_resumeTimer.stop();
    if (m_paused == paused)
        return;
    m_paused = paused;
    emit pausedChanged();
}

void ClipboardCapture::pauseFor(int minutes)
{
    if (minutes < 1 || minutes > 1440) return;
    setPaused(true);
    m_resumeTimer.start(minutes * 60000);
}

void ClipboardCapture::togglePaused()
{
    setPaused(!m_paused);
}

void ClipboardCapture::captureCurrentClipboard()
{
    Q_ASSERT(QThread::currentThread() == thread());
    if (!m_queueReady || m_paused || m_clipboard->ownsClipboard())
        return;

#ifdef Q_OS_WIN
    if (!m_excludedApps.trimmed().isEmpty()) {
        DWORD pid = 0;
        const HWND owner = GetClipboardOwner();
        if (!owner || !GetWindowThreadProcessId(owner, &pid) || !pid) return;
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!process) return;
        wchar_t path[32768];
        DWORD length = 32768;
        const bool identified = QueryFullProcessImageNameW(process, 0, path, &length);
        CloseHandle(process);
        if (!identified || owner != GetClipboardOwner()) return;
        const auto exe = QFileInfo(QString::fromWCharArray(path, length)).fileName();
        for (const auto &name : m_excludedApps.split(';', Qt::SkipEmptyParts))
            if (name.trimmed().compare(exe, Qt::CaseInsensitive) == 0) return;
    }
#endif
    const QMimeData *mimeData = m_clipboard->mimeData(QClipboard::Clipboard);
    if (!mimeData)
        return;

    const Snapshot result = snapshot(*mimeData);
    if (!result) {
        if (result.error != Error::Empty)
            emit captureRejected(result.error);
        return;
    }

    const HistoryTaskQueue::SubmitResult submission = m_queue->submit(result.capture);
    if (submission != HistoryTaskQueue::SubmitResult::Accepted)
        emit submissionRejected(submission);
}

} // namespace ClipboardHistory::Core
