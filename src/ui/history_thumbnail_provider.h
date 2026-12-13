#pragma once
#include "../core/history/image_store.h"
#include <QBuffer>
#include <QCache>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QMutex>
#include <QMutexLocker>
#include <QQuickImageProvider>
#include <QSaveFile>
#include <algorithm>
#include <limits>
#include <utility>
namespace ClipboardHistory {
class HistoryThumbnailProvider final : public QQuickImageProvider {
public:
 explicit HistoryThumbnailProvider(QString imagesDirectory, int memoryLimit=16*1024*1024,
                                    qint64 diskLimit=64*1024*1024)
  : QQuickImageProvider(QQuickImageProvider::Image), images_(std::move(imagesDirectory)),
    cache_(qMax(0,memoryLimit)), diskLimit_(qMax(qint64(0),diskLimit)) {
  disk_=QFileInfo(images_).absoluteDir().filePath(QStringLiteral("cache/thumbnails"));
  QMutexLocker lock(&mutex_); if(safeDisk()) { QDir().mkpath(disk_); trimDisk(); }
 }
 QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override {
  if(size) *size={};
  const auto separator=id.indexOf('/'); bool ok=false;
  const bool glass = id.endsWith(QStringLiteral("/glass"));
  int height = glass ? 87 : id.sliced(separator+1).toInt(&ok);
  const int width = requestedSize.width();
  const auto reference=id.left(separator);
  if(separator<0 || (!glass && !ok) || height<=0 || height>2048 || width<=0 || width>2048
     || !Core::ImageStore::isValidReference(reference)) return {};
  QMutexLocker lock(&mutex_);
  QFileInfo source(QDir(images_).filePath(reference+QStringLiteral(".png")));
  if(!source.isFile() || source.isSymLink() || source.isJunction()) return {};
  QImageReader reader(source.absoluteFilePath(),"png"); const auto original=reader.size();
  if(original.isEmpty()) return {};
  const qint64 scaledHeight=qMax(qint64(1),qRound64(qreal(width)*original.height()/original.width()));
  if(scaledHeight>std::numeric_limits<int>::max()) return {};
  // Keep one extra scanline so QML can distinguish cropped and fully visible images.
  if (glass && scaledHeight > width * 2) height = 97;
  const QSize expected(width,int(qMin(qint64(height),scaledHeight)));
  const auto key=QString::fromLatin1(QCryptographicHash::hash(
    (id+QStringLiteral("/%1/%2/%3/v1").arg(width).arg(source.size()).arg(source.lastModified().toMSecsSinceEpoch())).toUtf8(),QCryptographicHash::Sha256).toHex());
  if(auto *cached=cache_.object(key)) { if(size) *size=cached->size(); return *cached; }
  const auto path=QDir(disk_).filePath(key+QStringLiteral(".png"));
  QImage image;
  if(safeDisk()) {
   QFileInfo stored(path);
   if(stored.isFile() && !stored.isSymLink() && stored.size()<=diskLimit_) {
    QImageReader cached(path,"png");
    if(cached.size()==expected) image=cached.read();
    if(!image.isNull()) { QFile file(path); if(file.open(QIODevice::ReadWrite)) file.setFileTime(QDateTime::currentDateTimeUtc(),QFileDevice::FileModificationTime); }
    else QFile::remove(path);
   }
  }
  if(image.isNull()) {
   reader.setScaledSize(QSize(width,int(scaledHeight)));
   if(scaledHeight>height) reader.setScaledClipRect(QRect(0,0,width,height));
   image=reader.read();
   if(image.isNull()) return {};
   if(diskLimit_>0 && safeDisk() && QDir().mkpath(disk_)) {
    QByteArray bytes; QBuffer buffer(&bytes); buffer.open(QIODevice::WriteOnly);
    if(image.save(&buffer,"PNG") && bytes.size()<=diskLimit_) {
     QSaveFile file(path); if(file.open(QIODevice::WriteOnly) && file.write(bytes)==bytes.size()) file.commit();
    }
    trimDisk();
   }
  }
  if(image.sizeInBytes()<=cache_.maxCost()) cache_.insert(key,new QImage(image),int(image.sizeInBytes()));
  if(size) *size=image.size(); return image;
 }
 qint64 memoryBytes() { QMutexLocker lock(&mutex_); return cache_.totalCost(); }
 qint64 diskBytes() { QMutexLocker lock(&mutex_); return diskBytesUnlocked(); }
 bool clearCache() {
  QMutexLocker lock(&mutex_); cache_.clear(); if(!safeDisk()) return false;
  bool ok=true; for(const auto &file:files()) ok=QFile::remove(file.absoluteFilePath()) && ok; return ok;
 }
private:
 bool safeDisk() const {
  for(const auto &path : {images_,QFileInfo(images_).absolutePath(),QFileInfo(disk_).absolutePath(),disk_}) {
   QFileInfo info(path); if(info.isSymLink() || info.isJunction()) return false;
  }
  return true;
 }
 QFileInfoList files() const {
  QFileInfoList owned;
  for(const auto &f:QDir(disk_).entryInfoList({QStringLiteral("*.png")},QDir::Files|QDir::NoSymLinks,QDir::Time|QDir::Reversed))
   if(!f.isJunction() && Core::ImageStore::isValidReference(f.completeBaseName())) owned.append(f);
  return owned;
 }
 qint64 diskBytesUnlocked() const { qint64 bytes=0; if(safeDisk()) for(const auto &f:files()) bytes+=f.size(); return bytes; }
 void trimDisk() { auto entries=files(); qint64 total=0; for(const auto &f:entries) total+=f.size();
  for(const auto &f:entries) { if(total<=diskLimit_) break; if(QFile::remove(f.absoluteFilePath())) total-=f.size(); }
 }
 QString images_,disk_; QCache<QString,QImage> cache_; qint64 diskLimit_; QMutex mutex_;
};
}
