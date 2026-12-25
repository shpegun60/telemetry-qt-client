// What the user set for the look of the window, kept in the program's settings or
// the project's own: the zoom, the protocol's terms, the columns. MIT.
#ifndef TELEMETRY_CLIENT_VIEW_SETTINGS_HPP
#define TELEMETRY_CLIENT_VIEW_SETTINGS_HPP
#pragma once

#include <QtCore/QObject>
#include <QtCore/QSettings>
#include <QtCore/QString>
#include <iterator>
#include <memory>

namespace telemetry_client {
// The window's zoom (View > Zoom in, Zoom out, Reset zoom), kept in the
// program's settings: a percentage of the default type size, in an IDE's steps.
// The type scale's body is the default body times the zoom, and every row,
// control and room derives from it (Telemetry.UX Type), so text and frames
// scale together. The default body is the system font x 10/9, at least 10 pt:
// 13.3 px at 96 dpi, as an IDE's.
class Zoom final : public QObject {
    Q_OBJECT
    Q_PROPERTY(int percent READ percent NOTIFY changed)
    Q_PROPERTY(qreal body READ body NOTIFY changed)
    Q_PROPERTY(bool canZoomIn READ canZoomIn NOTIFY changed)
    Q_PROPERTY(bool canZoomOut READ canZoomOut NOTIFY changed)
public:
    // Below 80 % the caption falls under 9.5 px (the designer).
    static constexpr int steps[] = {80, 90, 100, 110, 125, 150, 175, 200};
    // Empty file: memory only, until the user opens a project.
    explicit Zoom(const QString& settingsFile = {}, QObject* parent = nullptr);
    ~Zoom() override;
    static qreal defaultBody();
    int percent() const { return percent_; }
    qreal body() const { return defaultBody() * percent_ / 100.0; }
    bool canZoomIn() const { return percent_ < steps[std::size(steps) - 1]; }
    bool canZoomOut() const { return percent_ > steps[0]; }
    Q_INVOKABLE void zoomIn();
    Q_INVOKABLE void zoomOut();
    Q_INVOKABLE void reset();
    // The application font at the zoom: before the first window, every item
    // starts at it; the window binds the rest (Main.qml).
    void apply() const;
    Q_INVOKABLE void setStorage(const QString& settingsFile);
Q_SIGNALS:
    void changed();
private:
    void set(int percent);
    std::unique_ptr<QSettings> store_;
    int percent_ = 100;
};

// View > Protocol terms in messages (S4-F): every status the program says
// in plain words also names the protocol's term, "[client Timeout (7)]", for
// a developer. Kept with the zoom in the program's settings; off by default.
// It is Telemetry.UX's Wording switch, which applies to messages made after it.
class ProtocolTerms final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool on READ on WRITE setOn NOTIFY changed)
public:
    explicit ProtocolTerms(const QString& settingsFile = {}, QObject* parent = nullptr);
    ~ProtocolTerms() override;
    bool on() const;
    void setOn(bool on);
    Q_INVOKABLE void setStorage(const QString& settingsFile);
Q_SIGNALS:
    void changed();
private:
    std::unique_ptr<QSettings> store_;
};

// The columns the user arranged in every panel (CO-1, doc/COLUMNS_IN_EVERY_VIEW.md),
// kept beside the zoom: in the project's .telemetry/ui.ini - this computer's
// state, never the .tproj - or in the program's own settings without a
// project. It hands telemetry::ux::ColumnStore what was kept and keeps what
// changes; an empty file keeps them in memory only.
class ColumnSettings final : public QObject {
    Q_OBJECT
public:
    explicit ColumnSettings(const QString& settingsFile = {}, QObject* parent = nullptr);
    ~ColumnSettings() override;
    void setStorage(const QString& settingsFile);
private:
    void save();
    std::unique_ptr<QSettings> store_;
    bool loading_ = false;
};
} // namespace telemetry_client
#endif
