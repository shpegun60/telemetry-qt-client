// The host's three saved dock arrangements, using the existing dock objects. MIT.
#ifndef TELEMETRY_CLIENT_WORKSPACE_STATE_HPP
#define TELEMETRY_CLIENT_WORKSPACE_STATE_HPP
#pragma once

#include <QtCore/QObject>
#include <QtCore/QByteArray>
#include <QtCore/QSet>
#include <QtCore/QHash>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QSize>

namespace telemetry_client {
class WorkspaceState final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString currentKey READ currentKey NOTIFY stateChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY stateChanged)
    Q_PROPERTY(bool restored READ restored NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    // In orderTabs(): a panel that closes and opens then only changes its place.
    Q_PROPERTY(bool ordering READ ordering CONSTANT)
public:
    // projectStorage: the settings file is a project's own ui.ini, so the
    // perspective is kept under one plain key, whether the project is given
    // here or opened later from the menu (setStorage).
    WorkspaceState(QString savedFile, QString defaultFile, QString settingsFile, bool projectStorage = false,
                   QObject* parent = nullptr);
    QString currentKey() const { return current_; }
    bool ready() const { return ready_; }
    bool restored() const { return restored_; }
    QString error() const { return error_; }
    bool ordering() const { return ordering_; }
    static bool knownKey(const QString& key);
    QString savedPath(const QString& key) const;
    QString defaultPath(const QString& key) const;

    // Called once after constructing each default from the same static docks.
    // Startup default construction only. Zero dimensions stay unchanged; the
    // returned size is the actual result after the dock's minimum/maximum clamps.
    Q_INVOKABLE QSize sizeDefaultDock(const QString& name, QSize requested, Qt::Edges resizeEdges);
    // Whether the arrangement in use has a place for a closed panel: one saved
    // before the panel was there has none, and the library would float it.
    Q_INVOKABLE bool hasPlace(const QString& name) const;
    // The panels whose tabs stand one after another in this order, wherever two of
    // them share a tab group: the Plots. The library puts a tab that is opened
    // again behind the one in front, so Plot 2 to Plot 5 stood backwards.
    Q_INVOKABLE void setTabOrder(const QStringList& names);
    // After one of them was opened; a restored layout does it by itself.
    Q_INVOKABLE void orderTabs() const;
    Q_INVOKABLE bool saveDefault(const QString& key);
    Q_INVOKABLE bool restoreDefault(const QString& key);
    Q_INVOKABLE bool initialize();
    Q_INVOKABLE bool hasSaved(const QString& key) const;
    Q_INVOKABLE bool switchTo(const QString& key);
    Q_INVOKABLE bool resetCurrent();
    // Before dock close; an early close preserves the previous saved layout.
    Q_INVOKABLE bool save();
    // Project-owned layouts/settings. Empty paths keep the workspace in RAM;
    // the default arrangements are always available without temporary files.
    Q_INVOKABLE bool setStorage(const QString& savedFile, const QString& settingsFile, bool projectStorage);
Q_SIGNALS:
    void stateChanged();
private:
    void nameKeys(bool projectStorage);
    QByteArray capture(QString& why);
    // complete: every panel of this window is named (what capture produces);
    // a saved layout may lack the panels added after it was saved.
    bool preflight(const QByteArray& bytes, QString& why, bool complete = false) const;
    bool read(const QString& path, QByteArray& bytes, QString& why) const;
    static bool store(const QString& path, const QByteArray& bytes, QString& why);
    bool restore(const QByteArray& bytes, bool preserveWindow) const;
    bool persist(const QString& key, QString& why);
    bool loadDefault(const QString& key, QByteArray& bytes, QString& why) const;
    bool loadSaved(const QString& key, QByteArray& bytes, QString& why) const;
    bool keepLayout(const QString& key, const QByteArray& bytes, QString& why);
    bool finish(bool result, const QString& why = {});
    QString failure(bool saving, const QString& key, const QString& path, const QString& why) const;
    QString rollback(const QByteArray& bytes, const QString& why) const;
    QString preferredKey() const;

    QStringList tabOrder_;
    mutable bool ordering_ = false;
    QString saved_, defaults_, settings_, settingsKey_;
    // A project's perspective as stored before 14 November 2026, under the
    // layout file's hash: read while the plain key is absent.
    QString legacyKey_;
    QString current_ = QStringLiteral("measure"), error_, hostName_;
    QSet<QString> dockNames_;
    QHash<QString, QByteArray> defaultLayouts_, savedLayouts_;
    QString preferred_ = QStringLiteral("measure");
    int version_ = 0;
    bool ready_ = false, restored_ = false, busy_ = false;
};
} // namespace telemetry_client
#endif
