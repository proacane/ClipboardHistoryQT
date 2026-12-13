#pragma once

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

namespace ClipboardHistory::Core {

struct StorageUsage {
    qint64 databaseBytes = 0;
    qint64 imageBytes = 0;
    qint64 totalBytes() const { return databaseBytes + imageBytes; }
};

inline StorageUsage measureStorage(const QString &database, const QString &images)
{
    StorageUsage result;
    if (!database.isEmpty()) {
        for (const auto &suffix : {QString(), QStringLiteral("-wal"), QStringLiteral("-shm")}) {
            QFileInfo file(database + suffix);
            if (file.isFile() && !file.isSymLink() && !file.isJunction())
                result.databaseBytes += file.size();
        }
    }

    // Never let unrelated files in the image directory trigger history deletion.
    const QFileInfo root(images);
    if (images.isEmpty() || !root.isDir() || root.isSymLink() || root.isJunction())
        return result;
    static const QRegularExpression owned(QStringLiteral("^[a-f0-9]{64}[.]png$"));
    const auto files = QDir(images).entryInfoList({QStringLiteral("*.png")},
                                                 QDir::Files | QDir::NoSymLinks, QDir::Unsorted);
    for (const auto &file : files) {
        if (!file.isJunction() && owned.match(file.fileName()).hasMatch())
            result.imageBytes += file.size();
    }
    return result;
}

} // namespace ClipboardHistory::Core
