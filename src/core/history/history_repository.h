#pragma once

#include <QSqlDatabase>
#include <QString>
#include <QStringList>
#include <QVector>

#include <optional>

class QThread;

namespace ClipboardHistory::Core {

enum class RepositoryError {
    None,
    WrongThread,
    InvalidArgument,
    AlreadyInitialized,
    NotInitialized,
    NotFound,
    OpenFailed,
    SqlError,
    LegacySourceChanged,
    UnsupportedSchemaVersion,
    Cancelled
};

struct RepositoryStatus {
    RepositoryError error = RepositoryError::None;

    explicit operator bool() const { return error == RepositoryError::None; }
};

struct NewHistoryEntry {
    QString kind;
    QString content;
    QString imageRef;
    qint64 createdAtMsUtc = 0;
};

struct HistoryEntry : NewHistoryEntry {
    qint64 id = 0;
    qint64 usageCount = 1;
    bool favorite = false;
    QString note;
};

struct HistoryPage {
    RepositoryStatus status;
    QVector<HistoryEntry> entries;
};

struct HistoryPreview : NewHistoryEntry {
    qint64 id = 0;
    qint64 usageCount = 1;
    bool truncated = false;
    bool favorite = false;
    QString note;
    QStringList sourcePaths;
    bool sourceMissing = false;
};

struct HistoryPageCursor {
    qint64 createdAtMsUtc;
    qint64 id;
};

struct HistoryPreviewPage {
    RepositoryStatus status;
    QVector<HistoryPreview> entries;
    qint64 totalCount = -1;
};

struct LegacyImportRecordResult {
    RepositoryStatus status;
    qint64 historyId = 0;
    bool inserted = false;
};

class HistoryRepository final {
public:
    static constexpr int schemaVersion() { return 6; }
    enum class OpenMode { CreateIfMissing, Existing };
    explicit HistoryRepository(QString databaseFilePath, OpenMode mode = OpenMode::CreateIfMissing);
    ~HistoryRepository();

    HistoryRepository(const HistoryRepository&) = delete;
    HistoryRepository& operator=(const HistoryRepository&) = delete;

    RepositoryStatus initialize();
    RepositoryStatus compact();
    RepositoryStatus insert(const NewHistoryEntry& entry, qint64& id);
    RepositoryStatus recordOrIncrement(const NewHistoryEntry& entry, qint64& id, bool& incremented);
    LegacyImportRecordResult importLegacyEntry(const QString &sourcePath,
                                               const QString &sourceSha256,
                                               qint64 sourceRowId,
                                               const NewHistoryEntry &entry);
    RepositoryStatus hasImageReference(const QString &imageRef, bool &inUse);
    RepositoryStatus get(qint64 id, HistoryEntry& entry);
    RepositoryStatus update(qint64 id, const NewHistoryEntry& entry);
    RepositoryStatus setFavorite(qint64 id, bool favorite);
    RepositoryStatus setNote(qint64 id, const QString &note);
    static constexpr int maxNoteLength() { return 2000; }
    HistoryPage page(qint64 offset, qint64 limit);
    HistoryPreviewPage previewPage(qint64 offset, qint64 limit,
                                   const QString &search = {}, const QString &kind = {},
                                   bool includeTotalCount = false,
                                   std::optional<HistoryPageCursor> after = std::nullopt);
    RepositoryStatus remove(qint64 id, QString *orphanImageRef = nullptr);
    RepositoryStatus clear(QStringList *orphanImageRefs = nullptr);
    RepositoryStatus removeExpired(qint64 cutoffMsUtc, int limit, qint64 &removedCount,
                                   QStringList &orphanImageRefs);
    RepositoryStatus enforceRetention(qint64 cutoffMsUtc, qint64 maximumEntries, int limit,
                                      qint64 &removedCount, QStringList &orphanImageRefs);

private:
    RepositoryStatus checkThread() const;
    void closeConnection();
    bool readTotalCount(qint64 &count);

    QString m_databaseFilePath;
    OpenMode m_openMode;
    QString m_connectionName;
    QThread* m_ownerThread;
    QSqlDatabase m_database;
    qint64 m_cachedCount = -1;
    qint64 m_countDataVersion = -1;
    qint64 m_countTotalChanges = -1;
};

} // namespace ClipboardHistory::Core
