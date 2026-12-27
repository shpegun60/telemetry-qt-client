// What is at a place on this computer, to tell later whether it is so still. MIT.
#ifndef TELEMETRY_CLIENT_FILE_STAMP_HPP
#define TELEMETRY_CLIENT_FILE_STAMP_HPP
#pragma once
#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QObject>

namespace telemetry_client {
class FileStamp final : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    // Empty while no file is there: a folder cannot be replaced by one, and stays. Else its size and when it was written, and for a small one its bytes too:
    // two savings may be of one size, and of one moment where a disk counts in seconds.
    Q_INVOKABLE static QString of(const QString& localFile)
    {
        const QFileInfo info(localFile);
        if (localFile.isEmpty() || !info.isFile()) return {};
        auto stamp = QStringLiteral("%1 %2").arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch());
        QFile file(localFile);
        if (info.size() <= 64 * 1024 && file.open(QIODevice::ReadOnly))
            stamp += u' ' + QString::fromLatin1(QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha1).toHex());
        return stamp;
    }
};
} // namespace telemetry_client
#endif
