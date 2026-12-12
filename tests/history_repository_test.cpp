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
    return 0;
}
