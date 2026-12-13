#include "core/history/history_service.h"
#include "ui/history_thumbnail_provider.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <cstdio>
using namespace ClipboardHistory::Core;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); return 1; } } while(false)
int main(int argc,char **argv) {
 QCoreApplication app(argc,argv); QStandardPaths::setTestModeEnabled(true);
 QTemporaryDir dir(QDir::current().filePath("limits-XXXXXX")); CHECK(dir.isValid());
 const auto db=dir.filePath("history.sqlite"), images=dir.filePath("images");
 HistoryService service(db,images); CHECK(service.initialize());
 auto favorite=service.record({"text",QString(300000, QChar(0x4e2d)),{}}); CHECK(favorite.status);
 CHECK(service.setFavorite(favorite.id,true).status);
 auto ordinary=service.record({"text",QString(300000,QChar(0x6587)),{}}); CHECK(ordinary.status);
 CHECK(QDir().mkpath(images));
 QFile unrelated(QDir(images).filePath("user.png"));
 CHECK(unrelated.open(QIODevice::WriteOnly) && unrelated.resize(1024*1024));
 unrelated.close();
 CHECK(service.storageUsage().imageBytes==0);
 auto before=service.storageUsage(); CHECK(before.status); CHECK(before.totalBytes()>1000000);
 auto result=service.enforceStorageLimit(1); CHECK(result.status); CHECK(result.removedCount==1);
 CHECK(service.loadEntry(favorite.id).status); CHECK(!service.loadEntry(ordinary.id).status);
 auto after=service.storageUsage(); CHECK(after.status); CHECK(after.totalBytes()<before.totalBytes());
 CHECK(service.enforceStorageLimit(1).removedCount==0); CHECK(service.loadEntry(favorite.id).status);
 CHECK(service.enforceStorageLimit(-1).status.error==HistoryServiceError::InvalidEntry);
 QImage source(120,600,QImage::Format_ARGB32); source.fill(Qt::red);
 ImageStore store(images); auto stored=store.store(source); CHECK(stored);
 ClipboardHistory::HistoryThumbnailProvider provider(images,4096,2048);
 QSize size; auto thumb=provider.requestImage(stored.reference+"/40",&size,QSize(30,40));
 CHECK(!thumb.isNull() && size==QSize(30,40));
 // 30 x 40 ARGB pixels exceed the 4 KiB RAM budget, but the PNG fits on disk.
 CHECK(thumb.sizeInBytes()>4096 && provider.memoryBytes()==0);
 CHECK(provider.diskBytes()>0 && provider.diskBytes()<=2048);
 auto small=provider.requestImage(stored.reference+"/40",nullptr,QSize(20,40));
 CHECK(!small.isNull() && provider.memoryBytes()==small.sizeInBytes());
 CHECK(provider.memoryBytes()>0 && provider.memoryBytes()<=4096 && provider.diskBytes()>0 && provider.diskBytes()<=2048);
 for(int i=20;i<80;++i) CHECK(!provider.requestImage(stored.reference+"/40",nullptr,QSize(i,40)).isNull());
 CHECK(provider.memoryBytes()<=4096 && provider.diskBytes()<=2048);
 CHECK(provider.requestImage(stored.reference+"/999999",nullptr,QSize(999999,1)).isNull());
 // Corrupt every disk cache entry: a fresh provider must regenerate the pixels.
 const auto cachePath=dir.filePath("cache/thumbnails");
 for(const auto &name:QDir(cachePath).entryList({"*.png"},QDir::Files)) {
  QFile file(QDir(cachePath).filePath(name)); CHECK(file.open(QIODevice::WriteOnly)); CHECK(file.write("broken")==6);
 }
 ClipboardHistory::HistoryThumbnailProvider reopened(images,4096,2048);
 CHECK(!reopened.requestImage(stored.reference+"/40",nullptr,QSize(30,40)).isNull());
 CHECK(reopened.requestImage(stored.reference+"/40",nullptr,QSize(30,40)).pixelColor(0,0)==QColor(Qt::red));
 CHECK(reopened.diskBytes()<=2048); CHECK(reopened.clearCache()); CHECK(reopened.diskBytes()==0);
 CHECK(store.remove(stored.reference));
 CHECK(provider.requestImage(stored.reference+"/40",nullptr,QSize(30,40)).isNull());
 CHECK(provider.clearCache()); CHECK(provider.memoryBytes()==0 && provider.diskBytes()==0);
 // A shared PNG must survive removal of its non-favorite reference.
 const auto sharedDb=dir.filePath("shared.sqlite");
 auto shared=store.store(source); CHECK(shared);
 {
  HistoryRepository setup(sharedDb); CHECK(setup.initialize());
  qint64 kept=0,removed=0;
  CHECK(setup.insert({"image","",shared.reference,1},removed));
  CHECK(setup.insert({"image","",shared.reference,2},kept)); CHECK(setup.setFavorite(kept,true));
  HistoryService sharedService(sharedDb,images); CHECK(sharedService.initialize());
  const auto pruning=sharedService.enforceStorageLimit(1); CHECK(pruning.status && pruning.removedCount==1);
  CHECK(sharedService.loadEntry(kept).status); CHECK(!sharedService.loadEntry(removed).status);
  QImage retained; CHECK(store.load(shared.reference,retained)); CHECK(retained==source);
 }
 return 0;
}
