#include "core/history/history_task_queue.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTimer>

#include <cstdio>

using namespace ClipboardHistory::Core;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); return 1; } } while (false)

static bool waitForInitialization(HistoryTaskQueue &queue)
{
    QEventLoop loop;
    bool initialized = false;
    QObject::connect(&queue, &HistoryTaskQueue::initialized, &loop, [&](const auto &status) {
        initialized = static_cast<bool>(status);
        loop.quit();
    });
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    loop.exec();
    return initialized;
}

static int testShutdownWithBacklog(const QTemporaryDir &scratch, int rows,
                                   HistoryTaskQueue::ShutdownMode mode)
{
    const auto databasePath = scratch.filePath(QStringLiteral("backlog.sqlite"));
    const auto imagesPath = scratch.filePath(QStringLiteral("images"));
    HistoryTaskQueue queue(databasePath, imagesPath);
    CHECK(waitForInitialization(queue));

    QEventLoop loop;
    int completed = 0;
    int skipped = 0;
    int saved = 0;
    bool stopped = false;
    QObject::connect(&queue, &HistoryTaskQueue::pageReady, &loop, [&](const auto &page) {
        if (page.status && page.entries.isEmpty())
            ++completed;
        else if (page.status.error == RepositoryError::Cancelled)
            ++skipped;
    });
    QObject::connect(&queue, &HistoryTaskQueue::recordCompleted, &loop, [&](const auto &result) {
        if (result.status)
            ++saved;
    });
    QObject::connect(&queue, &HistoryTaskQueue::stopped, &loop, [&] {
        stopped = true;
        loop.quit();
    });

    constexpr int PendingPages = 12;
    QElapsedTimer drain;
    {
        auto lock = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QStringLiteral("fixture"));
        lock.setDatabaseName(databasePath);
        CHECK(lock.open());
        QSqlQuery fixture(lock);
        fixture.prepare(QStringLiteral(
            "WITH RECURSIVE n(x) AS (VALUES(1) UNION ALL SELECT x+1 FROM n WHERE x < :rows) "
            "INSERT INTO history_entries(kind, content, image_ref, created_at_ms_utc, content_hash) "
            "SELECT 'text', printf('合成文本 %d', x), '', x, printf('%064x', x) FROM n"));
        fixture.bindValue(QStringLiteral(":rows"), rows);
        CHECK(fixture.exec());

        // The first accepted write cannot execute until the fixture releases this lock.
        CHECK(fixture.exec(QStringLiteral("BEGIN EXCLUSIVE")));
        bool accepted = queue.submit({QStringLiteral("text"), QStringLiteral("exit first"), {}}) ==
                        HistoryTaskQueue::SubmitResult::Accepted;
        for (int i = 0; i < PendingPages; ++i)
            accepted &= queue.requestPage(0, 50, QStringLiteral("ABSENT-KEY"));
        accepted &= queue.setNote(rows + 1, QStringLiteral("退出时保存"));
        accepted &= queue.submit({QStringLiteral("text"), QStringLiteral("exit last"), {}}) ==
                    HistoryTaskQueue::SubmitResult::Accepted;
        drain.start();
        queue.shutdown(mode);
        CHECK(fixture.exec(QStringLiteral("COMMIT")));
        lock.close();
        CHECK(accepted);
    }
    QSqlDatabase::removeDatabase(QStringLiteral("fixture"));
    QTimer::singleShot(20000, &loop, &QEventLoop::quit);
    loop.exec();
    const double drainMs = drain.nsecsElapsed() / 1e6;
    const bool skip = mode == HistoryTaskQueue::ShutdownMode::SkipPendingPages;
    CHECK(stopped && saved == 2);
    CHECK(skipped == (skip ? PendingPages : 0));
    CHECK(completed == (skip ? 0 : PendingPages));
    HistoryRepository repository(databasePath);
    CHECK(repository.initialize());
    HistoryEntry first, last;
    CHECK(repository.get(rows + 1, first));
    CHECK(first.content == QStringLiteral("exit first") && first.note == QStringLiteral("退出时保存"));
    CHECK(repository.get(rows + 2, last));
    CHECK(last.content == QStringLiteral("exit last"));
    if (rows > 100)
        std::printf("drain_ms=%.3f pages=%d cancelled=%d persisted=%d\n", drainMs, completed, skipped, saved);
    return 0;
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir scratch(QDir::current().filePath(QStringLiteral("queue-XXXXXX")));
    CHECK(scratch.isValid());
    const auto databasePath = scratch.filePath(QStringLiteral("history.sqlite"));
    const auto imagesPath = scratch.filePath(QStringLiteral("images"));
    const auto mode = app.arguments().value(1);
    if (mode == QStringLiteral("--benchmark-drain"))
        return testShutdownWithBacklog(scratch, 50000, HistoryTaskQueue::ShutdownMode::DrainAll);
    if (mode == QStringLiteral("--benchmark-skip"))
        return testShutdownWithBacklog(scratch, 50000, HistoryTaskQueue::ShutdownMode::SkipPendingPages);
    CHECK(mode.isEmpty());
    QImage image(64, 64, QImage::Format_ARGB32);
    image.fill(QColor(18, 84, 121));

    HistoryPageCursor newest{};
    // Destroy without pumping the owner event loop. Accepted writes must still reach disk.
    {
        HistoryTaskQueue queue(databasePath, imagesPath);
        CHECK(waitForInitialization(queue));
        CHECK(queue.submit({QStringLiteral("text"), QStringLiteral("待写入文本"), {}}) ==
              HistoryTaskQueue::SubmitResult::Accepted);
        CHECK(queue.setFavorite(1, true));
        CHECK(queue.setNote(1, QStringLiteral("待写入备注")));
        CHECK(queue.submit({QStringLiteral("image"), {}, image}) ==
              HistoryTaskQueue::SubmitResult::Accepted);
        for (int i = 0; i < 30; ++i) {
            CHECK(queue.submit({QStringLiteral("text"), QStringLiteral("合成文本 %1").arg(i), {}}) ==
                  HistoryTaskQueue::SubmitResult::Accepted);
        }
        CHECK(queue.submit({QStringLiteral("text"), QStringLiteral("超出积压限制"), {}}) ==
              HistoryTaskQueue::SubmitResult::QueueFull);
    }
    {
        HistoryRepository repository(databasePath);
        CHECK(repository.initialize());
        auto page = repository.previewPage(0, 50, {}, {}, true);
        CHECK(page.status && page.totalCount == 32 && page.entries.size() == 32);
        newest = {page.entries.front().createdAtMsUtc, page.entries.front().id};
        HistoryEntry entry;
        CHECK(repository.get(1, entry));
        CHECK(entry.favorite && entry.note == QStringLiteral("待写入备注"));
        CHECK(repository.get(2, entry));
        QImage loaded;
        CHECK(ImageStore(imagesPath).load(entry.imageRef, loaded));
        CHECK(loaded == image);
    }

    // A shutdown before the owner event loop handles initialization also joins safely.
    { HistoryTaskQueue queue(scratch.filePath(QStringLiteral("early.sqlite")), imagesPath); }

    {
        HistoryTaskQueue queue(databasePath, imagesPath);
        CHECK(waitForInitialization(queue));
        QEventLoop loop;
        QList<qsizetype> completedPages;
        bool stopped = false;
        QObject::connect(&queue, &HistoryTaskQueue::pageReady, &loop, [&](const auto &page) {
            if (page.status)
                completedPages.append(page.entries.size());
        });
        QObject::connect(&queue, &HistoryTaskQueue::stopped, &loop, [&] {
            stopped = true;
            loop.quit();
        });
        CHECK(queue.requestPage(0, 50));
        CHECK(queue.requestPage(0, 50, {}, {}, false, newest));
        queue.shutdown();
        queue.shutdown();
        CHECK(!queue.requestPage(0, 50));
        CHECK(queue.submit({QStringLiteral("text"), QStringLiteral("退出后"), {}}) ==
              HistoryTaskQueue::SubmitResult::Stopping);
        QTimer::singleShot(5000, &loop, &QEventLoop::quit);
        loop.exec();
        CHECK(stopped && completedPages == (QList<qsizetype>{32, 31}));
    }
    // Pre-initialization quota reaches the worker; all-favorite overflow terminates,
    // then removing the favorite reactivates cleanup without touching the clipboard.
    const auto quotaDb=scratch.filePath(QStringLiteral("quota.sqlite"));
    {
        HistoryService setup(quotaDb,imagesPath); CHECK(setup.initialize());
        auto saved=setup.record({QStringLiteral("text"),QString(700000,QChar(0x4e2d)),{}});
        CHECK(saved.status); CHECK(setup.setFavorite(saved.id,true).status);
    }
    {
        HistoryTaskQueue queue(quotaDb,imagesPath);
        CHECK(queue.setMaximumStorageMiB(1)); CHECK(!queue.setMaximumStorageMiB(-1));
        CHECK(waitForInitialization(queue));
        QEventLoop loop; bool kept=false,removed=false,failed=false;
        QObject::connect(&queue,&HistoryTaskQueue::retentionCompleted,&loop,[&](const auto &result) {
            if(!result.status) { failed=true; loop.quit(); return; }
            if(result.removedCount>0) { removed=true; loop.quit(); }
            else if(!kept) { kept=true; queue.setFavorite(1,false); }
        });
        QTimer::singleShot(10000,&loop,&QEventLoop::quit); loop.exec();
        CHECK(kept && removed && !failed);
        queue.shutdown(); CHECK(!queue.setMaximumStorageMiB(1));
    }
    {
        HistoryRepository reopened(quotaDb); CHECK(reopened.initialize());
        CHECK(reopened.page(0,10).entries.isEmpty());
    }
    return testShutdownWithBacklog(scratch, 100, HistoryTaskQueue::ShutdownMode::SkipPendingPages);
}
