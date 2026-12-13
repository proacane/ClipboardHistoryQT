#include "ini_file.h"

#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QSettings>
#include <QTemporaryDir>

namespace ClipboardHistory::Core {

bool updateIni(const QString &path, const QVariantMap &values, const QStringList &removedKeys)
{
    const QFileInfo info(path);
    if (path.isEmpty() || info.isSymLink() || info.isJunction() || (info.exists() && !info.isFile()))
        return false;

    // Windows can transiently deny replacement of a newly copied staging file.
    // Retry only the private copy, never a malformed input or a live commit.
    for (int attempt = 0; attempt < 3; ++attempt) {
        QTemporaryDir scratch(info.dir().filePath(QStringLiteral(".clipboardhistory-ini-XXXXXX")));
        if (!scratch.isValid())
            return false;
        const QString stagedPath = scratch.filePath(QStringLiteral("settings.ini"));
        if (info.exists() && !QFile::copy(path, stagedPath))
            return false;
        {
            QSettings settings(stagedPath, QSettings::IniFormat);
            settings.sync();
            if (settings.status() != QSettings::NoError)
                return false;
            for (const auto &key : removedKeys)
                settings.remove(key);
            for (auto it = values.cbegin(); it != values.cend(); ++it)
                settings.setValue(it.key(), it.value());
            settings.sync();
            if (settings.status() == QSettings::AccessError)
                continue;
            if (settings.status() != QSettings::NoError)
                return false;
        }
        // Commit only after QSettings finished with the temporary file. A failed sync or
        // destructor retry cannot publish an updated pointer to an unfinished migration.
        QFile verified(stagedPath);
        if (!verified.open(QIODevice::ReadOnly))
            return false;
        const QByteArray contents = verified.readAll();
        if (verified.error() != QFileDevice::NoError)
            return false;
        QSaveFile destination(path);
        return destination.open(QIODevice::WriteOnly) && destination.write(contents) == contents.size()
               && destination.commit();
    }
    return false;
}

} // namespace ClipboardHistory::Core
