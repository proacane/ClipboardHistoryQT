#include "core/history/image_store.h"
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
    QTemporaryDir directory(QDir::current().filePath(QStringLiteral("images-XXXXXX")));
    CHECK(directory.isValid());
    ImageStore store(directory.filePath(QStringLiteral("store")));
    CHECK(store.store(QImage()).error == ImageStoreError::InvalidImage);
    QImage source(3, 2, QImage::Format_ARGB32);
    source.fill(QColor(30, 80, 140, 128));
    const auto first = store.store(source);
    CHECK(first);
    CHECK(first.reference.size() == 64);
    const auto second = store.store(source);
    CHECK(second && second.reference == first.reference);
    CHECK(QDir(directory.filePath(QStringLiteral("store"))).entryList({QStringLiteral("*.png")}, QDir::Files).size() == 1);
    QImage loaded;
    CHECK(store.load(first.reference, loaded));
    CHECK(loaded.size() == source.size() && loaded.pixelColor(0, 0) == source.pixelColor(0, 0));
    CHECK(store.load(QStringLiteral("../outside"), loaded).error == ImageStoreError::InvalidReference);
    CHECK(store.remove(QStringLiteral("../outside")).error == ImageStoreError::InvalidReference);
    CHECK(store.remove(first.reference));
    CHECK(store.load(first.reference, loaded).error == ImageStoreError::NotFound);
    return 0;
}
