#include "image_store.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageWriter>
#include <QTemporaryFile>
#include <QThread>

#include <utility>

namespace ClipboardHistory::Core {
namespace {

ImageStoreStatus failure(ImageStoreError error)
{
    return {error, {}};
}

} // namespace

ImageStore::ImageStore(QString imagesDirectory, bool createDirectory)
    : m_imagesDirectory(std::move(imagesDirectory)), m_createDirectory(createDirectory),
      m_ownerThread(QThread::currentThread())
{
}

ImageStoreStatus ImageStore::store(const QImage &image)
{
    if (QThread::currentThread() != m_ownerThread)
        return failure(ImageStoreError::WrongThread);
    if (image.isNull())
        return failure(ImageStoreError::InvalidImage);
    const QFileInfo directory(m_imagesDirectory);
    if (directory.isSymLink() || directory.isJunction()
        || (!directory.isDir() && (!m_createDirectory || !QDir().mkpath(m_imagesDirectory))))
        return failure(ImageStoreError::DirectoryUnavailable);

    // Keep the PNG off the heap and publish it on the same volume only after hashing.
    QTemporaryFile output(QDir(m_imagesDirectory).filePath(QStringLiteral(".capture-XXXXXX")));
    if (!output.open())
        return failure(ImageStoreError::WriteFailed);
    QImageWriter writer(&output, "png");
    if (!writer.write(image))
        return failure(ImageStoreError::EncodeFailed);
    if (!output.flush() || !output.seek(0))
        return failure(ImageStoreError::WriteFailed);

    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&output))
        return failure(ImageStoreError::ReadFailed);
    const QByteArray digest = hash.result();
    const QString reference = QString::fromLatin1(digest.toHex());
    const QString filePath = QDir(m_imagesDirectory).filePath(reference + QStringLiteral(".png"));
    QFile existing(filePath);
    if (existing.exists()) {
        if (!existing.open(QIODevice::ReadOnly))
            return failure(ImageStoreError::ReadFailed);
        QCryptographicHash existingDigest(QCryptographicHash::Sha256);
        if (!existingDigest.addData(&existing))
            return failure(ImageStoreError::ReadFailed);
        return existingDigest.result() == digest
            ? ImageStoreStatus{ImageStoreError::None, reference}
            : failure(ImageStoreError::HashConflict);
    }

    if (!output.rename(filePath))
        return failure(ImageStoreError::WriteFailed);
    output.setAutoRemove(false);
    return {ImageStoreError::None, reference};
}

ImageStoreStatus ImageStore::load(const QString &reference, QImage &image) const
{
    if (QThread::currentThread() != m_ownerThread)
        return failure(ImageStoreError::WrongThread);
    if (!isValidReference(reference))
        return failure(ImageStoreError::InvalidReference);

    const QString filePath = QDir(m_imagesDirectory).filePath(reference + QStringLiteral(".png"));
    if (!QFileInfo::exists(filePath))
        return failure(ImageStoreError::NotFound);
    QImage loaded;
    if (!loaded.load(filePath, "PNG"))
        return failure(ImageStoreError::ReadFailed);
    image = std::move(loaded);
    return {ImageStoreError::None, reference};
}

ImageStoreStatus ImageStore::remove(const QString &reference) const
{
    if (QThread::currentThread() != m_ownerThread)
        return failure(ImageStoreError::WrongThread);
    if (!isValidReference(reference))
        return failure(ImageStoreError::InvalidReference);

    const QString filePath = QDir(m_imagesDirectory).filePath(reference + QStringLiteral(".png"));
    QFile file(filePath);
    if (!file.exists())
        return failure(ImageStoreError::NotFound);
    return file.remove()
        ? ImageStoreStatus{ImageStoreError::None, reference}
        : failure(ImageStoreError::RemoveFailed);
}

bool ImageStore::isValidReference(const QString &reference)
{
    if (reference.size() != 64)
        return false;
    for (const QChar character : reference) {
        const bool isDecimal = character >= QLatin1Char('0') && character <= QLatin1Char('9');
        const bool isLowerHex = character >= QLatin1Char('a') && character <= QLatin1Char('f');
        if (!isDecimal && !isLowerHex)
            return false;
    }
    return true;
}

} // namespace ClipboardHistory::Core
