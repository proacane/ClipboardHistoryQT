#include "core/history/history_repository.h"
#include <QCoreApplication>
#include <QDir>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <cstdio>
using namespace ClipboardHistory::Core;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); return 1; } } while (false)
int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryDir directory(QDir::current().filePath(QStringLiteral("repository-XXXXXX")));
    CHECK(directory.isValid());
    const QString databasePath = directory.filePath(QStringLiteral("history.sqlite"));
    {
        HistoryRepository repository(databasePath);
        qint64 id = 0;
        CHECK(repository.insert({QStringLiteral("text"), QStringLiteral("before init"), {}, 1}, id).error == RepositoryError::NotInitialized);
        CHECK(repository.initialize());
        CHECK(repository.initialize().error == RepositoryError::AlreadyInitialized);
        CHECK(repository.insert({QStringLiteral("text"), QStringLiteral("中文测试"), {}, 100}, id));
        CHECK(id > 0);
        HistoryEntry found;
        CHECK(repository.get(id, found));
        CHECK(found.content == QStringLiteral("中文测试"));
        CHECK(found.usageCount == 1);
        CHECK(repository.setFavorite(id, true));
        CHECK(repository.setNote(id, QStringLiteral("备注")));
        bool incremented = false;
        qint64 repeatedId = 0;
        CHECK(repository.recordOrIncrement({QStringLiteral("text"), QStringLiteral("中文测试"), {}, 101}, repeatedId, incremented));
        CHECK(incremented && repeatedId == id);
        CHECK(repository.get(id, found));
        CHECK(found.usageCount == 2 && found.favorite && found.note == QStringLiteral("备注"));
        const auto page = repository.page(0, 10);
        CHECK(page.status && page.entries.size() == 1 && page.entries[0].id == id);
        CHECK(repository.page(-1, 10).status.error == RepositoryError::InvalidArgument);
        CHECK(repository.remove(id));
        CHECK(repository.get(id, found).error == RepositoryError::NotFound);
    }
    CHECK(QDir(directory.path()).entryList({QStringLiteral("*.sqlite")}, QDir::Files).size() == 1);
    {
        HistoryRepository reopened(databasePath);
        CHECK(reopened.initialize());
        CHECK(reopened.page(0, 10).entries.isEmpty());
    }
    {
        const auto path = directory.filePath(QStringLiteral("filters.sqlite"));
        HistoryRepository repository(path);
        CHECK(repository.initialize());
        qint64 newest = 0;
        QString embeddedNul = QStringLiteral("before");
        embeddedNul += QChar(u'\0');
        embeddedNul += QStringLiteral("AbC_%中文");
        CHECK(repository.insert({QStringLiteral("text"), embeddedNul, {}, 30}, newest));
        qint64 tied = 0;
        CHECK(repository.insert({QStringLiteral("path"), QStringLiteral("AbC_%中文\nX"), {}, 30}, tied));
        qint64 old = 0;
        CHECK(repository.insert({QStringLiteral("favorite"), QStringLiteral("abc \\ é 🙂"), {}, 10}, old));
        CHECK(repository.setFavorite(tied, true));
        CHECK(repository.setNote(tied, QStringLiteral("not searchable")));
        const auto byNote = repository.previewPage(0, 10, QStringLiteral("is:favorite type:path note:SEARCH"));
        CHECK(byNote.status && byNote.entries.size() == 1 && byNote.entries.first().id == tied);
        CHECK(repository.previewPage(0, 10, QStringLiteral("type:image")).entries.isEmpty());
        CHECK(repository.previewPage(0, 10, QStringLiteral("literal:type:path")).entries.isEmpty());
        const auto deep = repository.previewPage(1, 2, {}, {}, true);
        CHECK(deep.status && deep.totalCount == 3 && deep.entries.size() == 2);
        CHECK(deep.entries[0].id == newest && deep.entries[1].id == old);
        const auto next = repository.previewPage(0, 2, {}, {}, false, HistoryPageCursor{30, tied});
        CHECK(next.status && next.entries.size() == 2);
        CHECK(next.entries[0].id == newest && next.entries[1].id == old);
        const auto filteredNext = repository.previewPage(0, 2, QStringLiteral("ABC"), {}, false,
                                                         HistoryPageCursor{30, tied});
        CHECK(filteredNext.status && filteredNext.entries.size() == 2);
        CHECK(filteredNext.entries[0].id == newest && filteredNext.entries[1].id == old);
        const auto afterEnd = repository.previewPage(0, 2, {}, {}, false, HistoryPageCursor{10, old});
        CHECK(afterEnd.status && afterEnd.entries.isEmpty());
        CHECK(repository.previewPage(1, 2, {}, {}, false, HistoryPageCursor{30, tied}).status.error ==
              RepositoryError::InvalidArgument);
        const auto match = repository.previewPage(0, 20, QStringLiteral("aBc_%中文"));
        CHECK(match.status && match.entries.size() == 2);
        CHECK(match.entries[0].id == tied && match.entries[1].id == newest);
        CHECK(match.entries[0].sourcePaths == (QStringList{QStringLiteral("AbC_%中文"), QStringLiteral("X")}));
        const auto favorite = repository.previewPage(0, 20, {}, QStringLiteral("favorite"), true);
        CHECK(favorite.status && favorite.totalCount == 3 && favorite.entries.size() == 2);
        CHECK(favorite.entries[0].id == tied && favorite.entries[1].id == old);
        const auto pathOnly = repository.previewPage(0, 20, {}, QStringLiteral("path"));
        CHECK(pathOnly.status && pathOnly.entries.size() == 1 && pathOnly.entries[0].id == tied);
        for (const auto &term : {QStringLiteral("É"), QStringLiteral("not searchable"),
                                 QStringLiteral("a%c"), QStringLiteral("a_c")}) {
            const auto absent = repository.previewPage(0, 20, term);
            CHECK(absent.status && absent.entries.isEmpty());
        }
        const auto backslash = repository.previewPage(0, 20, QStringLiteral("\\"));
        CHECK(backslash.status && backslash.entries.size() == 1 && backslash.entries[0].id == old);
        const auto nul = repository.previewPage(0, 20, QString(1, QChar(u'\0')) + QStringLiteral("ABC"));
        CHECK(nul.status && nul.entries.size() == 1 && nul.entries[0].id == newest);

        HistoryRepository other(path);
        CHECK(other.initialize());
        qint64 otherId = 0;
        CHECK(other.insert({QStringLiteral("text"), QStringLiteral("another connection"), {}, 20}, otherId));
        const auto externalWrite = repository.previewPage(0, 20, {}, {}, true);
        CHECK(externalWrite.status && externalWrite.totalCount == 4);
        CHECK(repository.remove(otherId));
        const auto localWrite = repository.previewPage(0, 20, {}, {}, true);
        CHECK(localWrite.status && localWrite.totalCount == 3);
    }
    return 0;
}
