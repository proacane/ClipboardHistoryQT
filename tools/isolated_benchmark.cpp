#include "core/history/history_repository.h"
#include "core/history/image_store.h"
#include <QGuiApplication>
#include <QDir>
#include <QTemporaryDir>
#include <QStandardPaths>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QSqlQuery>
#include <QFile>
#include <QSysInfo>
#include <QQuickView>
#include <QQmlComponent>
#include <QQmlContext>
#include <QEvent>
#include <QThread>
#include <QDateTime>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <cstdio>
#include <thread>
#include <functional>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#endif
using namespace ClipboardHistory::Core;
static void require(bool ok, const char *message) { if (!ok) throw std::runtime_error(message); }
static double cpuMilliseconds()
{
#ifdef Q_OS_WIN
    FILETIME create, exit, kernel, user;
    require(GetProcessTimes(GetCurrentProcess(), &create, &exit, &kernel, &user), "cpu counters");
    auto ms = [](FILETIME t) { return (double(t.dwHighDateTime) * 4294967296.0 + t.dwLowDateTime) / 10000.0; };
    return ms(kernel)+ms(user);
#else
    return 0;
#endif
}
struct Resources { double cpu = 0; QJsonObject json; };
static Resources resources()
{
    Resources r;
#ifdef Q_OS_WIN
    PROCESS_MEMORY_COUNTERS mem{}; mem.cb = sizeof(mem);
    require(GetProcessMemoryInfo(GetCurrentProcess(), &mem, sizeof(mem)), "memory counters");
    DWORD handles = 0; require(GetProcessHandleCount(GetCurrentProcess(), &handles), "handle counters");
    r.cpu = cpuMilliseconds();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    require(snap != INVALID_HANDLE_VALUE, "thread snapshot");
    THREADENTRY32 entry{}; entry.dwSize = sizeof(entry); int threads = 0;
    if (Thread32First(snap, &entry)) do { if (entry.th32OwnerProcessID == GetCurrentProcessId()) ++threads; } while (Thread32Next(snap, &entry));
    CloseHandle(snap);
    r.json = {{"rss_bytes", double(mem.WorkingSetSize)}, {"peak_rss_bytes", double(mem.PeakWorkingSetSize)},
              {"handles", int(handles)}, {"threads", threads}, {"cpu_total_ms", r.cpu}};
#else
    throw std::runtime_error("Windows resource counters required");
#endif
    return r;
}
static QJsonArray measurements;
static QJsonObject sqliteConfiguration;
template<class F> static void measure(const QString &name, int repeats, F work, const std::function<void(int)> &observe = {})
{
    const auto before = resources(); QVector<double> samples; QJsonArray raw; double cpu = 0;
    for (int i = 0; i < repeats; ++i) {
        const double cpuStart = cpuMilliseconds(); QElapsedTimer t; t.start(); work(i);
        const double value = t.nsecsElapsed()/1e6; cpu += cpuMilliseconds()-cpuStart;
        samples.append(value); raw.append(value); if (observe) observe(i);
    }
    const auto after = resources(); std::sort(samples.begin(), samples.end());
    double elapsed = 0; for (double v : samples) elapsed += v;
    measurements.append(QJsonObject{{"name", name}, {"samples_ms", raw}, {"median_ms", samples[samples.size()/2]},
        {"p95_ms", samples[std::max(0, int(std::ceil(samples.size()*0.95))-1)]}, {"wall_ms", elapsed},
        {"cpu_ms", cpu}, {"cpu_one_core_percent", elapsed > 0 ? 100*(cpu)/elapsed : 0},
        {"before", before.json}, {"after", after.json}});
    std::fprintf(stderr, "完成 %s\n", qPrintable(name)); std::fflush(stderr);
}
static void seed(const QString &path, int count)
{
    // Fixture generation only: the production repository creates the schema.
    const QString connection = QStringLiteral("benchmark_fixture");
    {
        auto db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection); db.setDatabaseName(path);
        require(db.open(), "seed open"); require(db.transaction(), "seed transaction");
        QSqlQuery q(db);
        for (const auto &item : {QStringLiteral("SELECT sqlite_version()"),QStringLiteral("PRAGMA journal_mode"),QStringLiteral("PRAGMA synchronous"),QStringLiteral("PRAGMA page_size")}) {
            require(q.exec(item) && q.next(), "sqlite metadata"); sqliteConfiguration.insert(item,q.value(0).toString()); q.finish();
        }
        q.prepare(QStringLiteral("WITH RECURSIVE n(x) AS (VALUES(1) UNION ALL SELECT x+1 FROM n WHERE x < :count) "
          "INSERT INTO history_entries(kind,content,image_ref,created_at_ms_utc,content_hash) "
          "SELECT 'text', printf('合成 common %08d ',x) || CASE WHEN x % 1000 = 0 THEN '稀疏' ELSE '普通' END, '', x, printf('%064x',x) FROM n"));
        q.bindValue(QStringLiteral(":count"), count); require(q.exec(), "seed rows");
        require(db.commit(), "seed commit"); db.close();
    }
    QSqlDatabase::removeDatabase(connection);
}
void measureDeepPaging(const QString &databasePath)
{
    constexpr int RowCount = 1000000;
    constexpr int Limit = 50;
    constexpr int Offset = RowCount - Limit;
    { HistoryRepository repo(databasePath); require(bool(repo.initialize()), "paging schema"); }
    seed(databasePath, RowCount);
    HistoryRepository repo(databasePath);
    require(bool(repo.initialize()), "paging initialize");
    const auto previous = repo.previewPage(Offset - 1, 1);
    require(bool(previous.status) && previous.entries.size() == 1, "paging previous row");
    const auto &last = previous.entries.front();
    const HistoryPageCursor cursor{last.createdAtMsUtc, last.id};
    const auto check = [](const HistoryPreviewPage &page) {
        require(bool(page.status) && page.entries.size() == Limit, "paging result");
        for (qsizetype i = 0; i < page.entries.size(); ++i)
            require(page.entries.at(i).id == Limit - i, "paging exact IDs");
    };
    const auto byOffset = [&](int) { check(repo.previewPage(Offset, Limit)); };
    const auto byCursor = [&](int) { check(repo.previewPage(0, Limit, {}, {}, false, cursor)); };
    byOffset(0);
    byCursor(0);
    measure(QStringLiteral("paging/offset"), 7, byOffset);
    measure(QStringLiteral("paging/cursor"), 7, byCursor);
}

int main(int argc, char **argv)
{
    // Set before QApplication: no platform clipboard or normal application startup.
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QML_DISABLE_DISK_CACHE", "1");
    qputenv("QSG_RENDER_LOOP", "basic");
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
    QGuiApplication app(argc, argv); QStandardPaths::setTestModeEnabled(true);
    const auto args = app.arguments();
    if (args.size() != 2 || (args[1] != "--smoke" && args[1] != "--full" && args[1] != "--paging")) { std::fprintf(stderr,"用法：isolated_benchmark --smoke|--full|--paging\n"); return 2; }
    const bool full = args[1] == "--full";
    const bool pagingOnly = args[1] == "--paging";
    if ((full || pagingOnly) && QStringLiteral(BENCHMARK_BUILD_TYPE) != "Release") { std::fprintf(stderr,"完整基准必须使用 Release 构建\n"); return 2; }
    QElapsedTimer overall; overall.start(); QJsonArray fixtures; QJsonArray windowCheckpoints;
    const auto baseline = resources();
    try {
        QDir base(QCoreApplication::applicationDirPath()); require(base.mkpath("benchmark-scratch"), "scratch directory");
        QTemporaryDir scratch(base.filePath("benchmark-scratch/run-XXXXXX")); require(scratch.isValid(), "temporary directory");
        if (pagingOnly) {
            measureDeepPaging(scratch.filePath(QStringLiteral("paging.sqlite")));
            require(scratch.remove(), "paging scratch cleanup");
            const auto json = QJsonDocument(QJsonObject{{"status", "ok"}, {"mode", "paging"},
                                                        {"measurements", measurements}}).toJson();
            std::fwrite(json.constData(), 1, json.size(), stdout);
            return 0;
        }
        const auto sizes = full ? QVector<int>{10000,100000,500000,1000000} : QVector<int>{1000};
        const int repeats = full ? 7 : 3;
        for (int count : sizes) {
            const QString path = scratch.filePath(QString::number(count)+".sqlite");
            { HistoryRepository repo(path); require(bool(repo.initialize()), "schema initialize"); }
            QElapsedTimer timer; timer.start(); seed(path,count);
            fixtures.append(QJsonObject{{"rows",count},{"seed_ms",double(timer.elapsed())},{"database_bytes",double(QFile(path).size())}});
            HistoryRepository repo(path); require(bool(repo.initialize()), "search initialize");
            auto search = [&](const QString &name, const QString &term, int offset, int expected, bool total = false) {
                // Warm-up and measured operations all use production search.
                auto work = [&](int) {
                    const auto page = repo.previewPage(offset,50,term,{},total);
                    require(bool(page.status), "search status"); require(page.entries.size()==expected, "search row count");
                    if (total) require(page.totalCount==count, "total count");
                    qint64 previous = count+1;
                    for (const auto &e : page.entries) { require(e.id<previous, "search ordering"); previous=e.id; require(term.isEmpty() || e.content.contains(term,Qt::CaseInsensitive), "search content"); }
                };
                work(0); measure(QStringLiteral("search/%1/%2").arg(name).arg(count),repeats,work);
            };
            search("recent",{},0,50); search("common","COMMON",0,50);
            search("sparse",QStringLiteral("稀疏"),0,std::min(50,count/1000));
            search("missing","absent-token",0,0); search("deep",{},count-50,50); search("count",{},0,50,true);
        }
        {
            HistoryRepository repo(scratch.filePath("large.sqlite")); require(bool(repo.initialize()), "large initialize");
            const QString text = QStringLiteral("中文大文本🙂").repeated(full ? 524288 : 16384);
            measure("text/roundtrip",full ? 10 : 3,[&](int i) {
                qint64 id=0; bool duplicate=false;
                const NewHistoryEntry entry{QStringLiteral("text"),text,{},i+1};
                require(bool(repo.recordOrIncrement(entry,id,duplicate)) && duplicate==(i>0), "large record/dedup");
                HistoryEntry loaded; require(bool(repo.get(id,loaded)) && loaded.content==text && loaded.usageCount==i+1, "large exact read");
                const auto page=repo.previewPage(0,50); require(bool(page.status) && page.entries.size()==1 && page.entries[0].truncated && page.entries[0].content.size()==512, "large preview");
            });
        }
        {
            ImageStore store(scratch.filePath("images"));
            QImage image(full ? 3840 : 320,full ? 2160 : 180,QImage::Format_ARGB32);
            quint32 state=0x12345678;
            for (int y=0;y<image.height();++y) { auto line=reinterpret_cast<QRgb*>(image.scanLine(y)); for(int x=0;x<image.width();++x) { state=1664525*state+1013904223; line[x]=0xff000000|(state&0xffffff); } }
            measure("image/cycle",full ? 12 : 3,[&](int) {
                const auto saved=store.store(image); require(bool(saved), "image store");
                QImage loaded; require(bool(store.load(saved.reference,loaded)) && loaded==image, "image exact pixels");
                require(bool(store.remove(saved.reference)), "image remove");
            });
            const auto first=store.store(image); require(bool(first),"duplicate initial store");
            measure("image/duplicate",full ? 12 : 3,[&](int) { const auto saved=store.store(image); require(bool(saved) && saved.reference==first.reference,"image dedup"); });
            require(QDir(scratch.filePath("images")).entryList({"*.png"},QDir::Files).size()==1,"duplicate file count");
            require(bool(store.remove(first.reference)),"duplicate cleanup");
        }
        {
            HistoryRepository repo(scratch.filePath("1000.sqlite"));
            if (full) { // Separate small actual repository for window simulation.
                require(bool(repo.initialize()),"window repo"); qint64 id=0;
                for(int i=0;i<50;++i) require(bool(repo.insert({"text",QStringLiteral("窗口合成条目 %1").arg(i),{},i+1},id)),"window insert");
            } else require(bool(repo.initialize()),"window repo reopen");
            const auto page=repo.previewPage(0,50); require(bool(page.status) && page.entries.size()==50,"window preview");
            QStringList rows; for(const auto &e:page.entries) rows.append(e.content);
            measure("window/cycle",full ? 200 : 5,[&](int) {
                { QQuickView view; view.rootContext()->setContextProperty("syntheticRows",rows);
                  QQmlComponent component(view.engine()); component.setData(R"(import QtQuick
Rectangle { width: 420; height: 640; color: "#fafafa"
 ListView { anchors.fill: parent; model: syntheticRows
  delegate: Text { required property string modelData; width: 400; height: 32; text: modelData } }
})",QUrl("inmemory:/Benchmark.qml"));
                  QElapsedTimer loadBudget; loadBudget.start();
                  while (component.isLoading() && loadBudget.elapsed()<5000) { app.processEvents(); QThread::msleep(1); }
                  if (!component.isReady()) std::fprintf(stderr,"QML: %s\n",qPrintable(component.errorString()));
                  require(component.isReady(),"window component");
                  auto object=component.create(); require(object!=nullptr,"window root");
                  view.setContent(QUrl("inmemory:/Benchmark.qml"),&component,object);
                  view.show(); app.processEvents(); view.hide(); app.processEvents(); }
                QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete); app.processEvents();
            }, [&](int cycle) {
                if ((cycle+1)%20==0 || !full) windowCheckpoints.append(QJsonObject{{"cycle",cycle+1},{"resources",resources().json}});
            });
        }
        require(scratch.remove(),"scratch cleanup");
        QJsonObject output{{"status","ok"},{"mode",full ? "full":"smoke"},{"build_type",BENCHMARK_BUILD_TYPE},
          {"qt_version",qVersion()},{"compiler",__VERSION__},{"os",QSysInfo::prettyProductName()},
          {"timestamp_utc",QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
          {"sqlite",sqliteConfiguration},{"baseline",baseline.json},{"final",resources().json},{"window_checkpoints",windowCheckpoints},
          {"cpu_arch",QSysInfo::currentCpuArchitecture()},{"logical_processors",int(std::max(1u,std::thread::hardware_concurrency()))},
          {"image_width",full ? 3840 : 320},{"image_height",full ? 2160 : 180},
          {"text_utf16_units",double(QStringLiteral("中文大文本🙂").size())*(full ? 524288 : 16384)},
          {"text_utf8_bytes",double(QStringLiteral("中文大文本🙂").toUtf8().size())*(full ? 524288 : 16384)},
          {"elapsed_ms",double(overall.elapsed())},{"fixtures",fixtures},{"measurements",measurements}};
        const auto json=QJsonDocument(output).toJson(); std::fwrite(json.constData(),1,json.size(),stdout); return 0;
    } catch(const std::exception &e) { std::fprintf(stderr,"基准失败：%s\n",e.what()); return 1; }
}
