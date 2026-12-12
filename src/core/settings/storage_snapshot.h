#pragma once

#include <QString>

namespace ClipboardHistory::Core {

enum class SnapshotType { Migration, Backup, Restore };

QString snapshotThemesDirectory(const QString &root);
QString snapshotManifestPath(const QString &root);
bool isSafeStorageDirectory(const QString &path);

// The destination is a private, empty staging directory on the target volume.
QString writeStorageSnapshot(const QString &data, const QString &themes,
                             const QString &destination, SnapshotType type);
QString sealStorageSnapshot(const QString &directory);
QString prepareStorageRestore(const QString &backup, const QString &destination);
QString verifyStorageSnapshot(const QString &directory, bool preparedRestore = false);

} // namespace ClipboardHistory::Core
