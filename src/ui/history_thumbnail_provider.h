#pragma once

#include "../core/history/image_store.h"

#include <QDir>
#include <QImageReader>
#include <QQuickImageProvider>

#include <limits>
#include <utility>

namespace ClipboardHistory {

class HistoryThumbnailProvider final : public QQuickImageProvider {
public:
    explicit HistoryThumbnailProvider(QString imagesDirectory)
        : QQuickImageProvider(QQuickImageProvider::Image), m_imagesDirectory(std::move(imagesDirectory))
    {
    }

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override
    {
        const auto separator = id.indexOf(QLatin1Char('/'));
        const auto reference = id.left(separator);
        bool validHeight = false;
        const int height = id.sliced(separator + 1).toInt(&validHeight);
        if (separator < 0 || !validHeight || height <= 0 || requestedSize.width() <= 0
            || !Core::ImageStore::isValidReference(reference))
            return {};

        QImageReader reader(QDir(m_imagesDirectory).filePath(reference + QStringLiteral(".png")), "png");
        const QSize original = reader.size();
        if (original.isEmpty())
            return {};

        const int width = requestedSize.width();
        const qint64 scaledHeight = qMax(qint64(1), qRound64(qreal(width) * original.height() / original.width()));
        if (scaledHeight > std::numeric_limits<int>::max())
            return {};
        reader.setScaledSize(QSize(width, int(scaledHeight)));
        // Padding a short image changes the geometry of PreserveAspectCrop.
        if (scaledHeight > height)
            reader.setScaledClipRect(QRect(0, 0, width, height));
        const QImage image = reader.read();
        if (size)
            *size = image.size();
        return image;
    }

private:
    const QString m_imagesDirectory;
};

} // namespace ClipboardHistory
