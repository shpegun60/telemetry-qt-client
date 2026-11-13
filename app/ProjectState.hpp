// The host's project folder and checked, atomic metadata. MIT.
#ifndef TELEMETRY_CLIENT_PROJECT_STATE_HPP
#define TELEMETRY_CLIENT_PROJECT_STATE_HPP
#pragma once

#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QVariantMap>
#include <memory>

class QLockFile;

namespace telemetry_client {
// GUI-thread owned. App drains work and resolves dirty documents before changing
// the project; this object owns paths/metadata, never the device or its queue.
class ProjectState final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY stateChanged)
    Q_PROPERTY(QString rootPath READ rootPath NOTIFY stateChanged)
    Q_PROPERTY(QString name READ name NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(QString documentsRoot READ documentsRoot NOTIFY stateChanged)
    Q_PROPERTY(QString deviceFilesRoot READ deviceFilesRoot NOTIFY stateChanged)
    Q_PROPERTY(QString stateRoot READ stateRoot NOTIFY stateChanged)
    Q_PROPERTY(QVariantMap state READ state NOTIFY stateChanged)
public:
    explicit ProjectState(QObject* parent = nullptr);
    ~ProjectState() override;
    bool active() const { return !root_.isEmpty(); }
    QString rootPath() const { return root_; }
    QString name() const;
    QString error() const { return error_; }
    QString documentsRoot() const;
    QString deviceFilesRoot() const;
    QString stateRoot() const;
    QVariantMap state() const { return state_; }

    Q_INVOKABLE bool create(const QString& folder);
    Q_INVOKABLE bool open(const QString& folder);
    Q_INVOKABLE bool saveState(const QVariantMap& state);
    // Display alias only; the project folder and device identity do not move.
    Q_INVOKABLE bool setName(const QString& name);
    // Returns a checked absolute path; it never creates a file or directory.
    Q_INVOKABLE QString filePath(const QString& relative) const;
    // Document paths in saved state; internal metadata is not a document.
    Q_INVOKABLE QString relativePath(const QString& absolute) const;
    // Explicit synchronous import (64 KiB copy buffer): never overwrites.
    // Large interactive imports should run through the host's asynchronous UI.
    Q_INVOKABLE QString importFile(const QString& source);
Q_SIGNALS:
    void stateChanged();
private:
    bool activate(const QString& folder, bool creating);
    bool finish(bool success, QString error = {});
    static QString checkedPath(const QString& root, const QString& relative);
    static bool readState(const QString& root, QVariantMap& state, QString& error);
    static bool writeState(const QString& root, const QVariantMap& state, QString& error);
    static bool validState(const QString& root, const QVariantMap& state, QString& error);

    QString root_, error_;
    QVariantMap state_;
    std::unique_ptr<QLockFile> lock_;
    bool changing_ = false;
};
} // namespace telemetry_client
#endif
