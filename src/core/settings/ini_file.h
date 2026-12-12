#pragma once

#include <QVariantMap>
#include <QStringList>

namespace ClipboardHistory::Core {

bool updateIni(const QString &path, const QVariantMap &values,
               const QStringList &removedKeys = {});

} // namespace ClipboardHistory::Core
