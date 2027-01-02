// Catch warnings from native QML incubation as well as QQmlEngine::warnings. MIT.
#ifndef TELEMETRY_CLIENT_NATIVE_WARNINGS_HPP
#define TELEMETRY_CLIENT_NATIVE_WARNINGS_HPP
#pragma once
#include <QtCore/QByteArray>
#include <QtCore/QString>
#include <QtCore/QtLogging>
#include <QtGui/QGuiApplication>
#include <atomic>
#include <cstdio>
#include <utility>

namespace telemetry_client::checks {
// A controlled native failure may produce one known diagnostic. Only the
// calling thread and this lexical scope may classify that exact warning as
// expected; an unrelated warning, or the same warning outside it, still fails.
class ExpectedNativeWarningScope final {
public:
    explicit ExpectedNativeWarningScope(QString text)
        : text_(std::move(text)), previous_(current_) { current_ = this; }
    ~ExpectedNativeWarningScope() { current_ = previous_; }
    ExpectedNativeWarningScope(const ExpectedNativeWarningScope&) = delete;
    ExpectedNativeWarningScope& operator=(const ExpectedNativeWarningScope&) = delete;
    unsigned count() const { return count_; }
private:
    friend class NativeWarnings;
    static bool consume(QtMsgType type, const QString& text)
    {
        if (!current_ || type != QtWarningMsg || current_->text_ != text) return false;
        ++current_->count_;
        return true;
    }
    QString text_;
    ExpectedNativeWarningScope* previous_ = nullptr;
    unsigned count_ = 0;
    inline static thread_local ExpectedNativeWarningScope* current_ = nullptr;
};

class NativeWarnings final {
public:
    NativeWarnings() { previous_ = qInstallMessageHandler(message); }
    ~NativeWarnings() { qInstallMessageHandler(previous_); }
    unsigned count() const { return count_.load(std::memory_order_relaxed); }
    unsigned platformAdjustments() const { return platform_.load(std::memory_order_relaxed); }
    unsigned expectedWarnings() const { return expected_.load(std::memory_order_relaxed); }
private:
    static void message(QtMsgType type, const QMessageLogContext& context, const QString& text)
    {
        // Some checks deliberately resize below the current docking minimum.
        // Windows reports its refused native geometry; keep the exact message
        // and a separate counter instead of calling it a QML/model warning.
        bool platform = type == QtWarningMsg && qGuiApp &&
            QGuiApplication::platformName() == QStringLiteral("offscreen") &&
            (text == QStringLiteral("This plugin does not support propagateSizeHints()") ||
             text == QStringLiteral("This plugin does not support raise()") ||
             // Qt's own, once in ten runs of a check with several windows on GitHub's Windows, and seen on no desktop.
             text == QStringLiteral("QUnifiedTimer::stopAnimationDriver: driver is not running"));
#ifdef Q_OS_WIN
        platform = platform || (type == QtWarningMsg && text.startsWith(QStringLiteral("setGeometry: Unable to set geometry ")));
#endif
        // Qt 6.12 reports a failed delegate incubation through qmlInfo. When
        // its creation context is gone, QQmlEngine::warnings is not emitted.
        // Count these two failed-QML diagnostics without promoting normal info.
        const bool failedIncubation = type == QtInfoMsg && context.file &&
            QByteArray(context.file).endsWith(".qml") &&
            (text.endsWith(QStringLiteral(": Cannot create delegate")) ||
             text.endsWith(QStringLiteral(": Object or context destroyed during incubation")));
        if (ExpectedNativeWarningScope::consume(type, text)) expected_.fetch_add(1, std::memory_order_relaxed);
        else if (platform) platform_.fetch_add(1, std::memory_order_relaxed);
        else if (type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg || failedIncubation)
            count_.fetch_add(1, std::memory_order_relaxed);
        // Qt can otherwise send incubation errors only to the debugger on
        // Windows. Every captured message is also present in the test log.
        const auto bytes = qFormatLogMessage(type, context, text).toUtf8();
        std::fprintf(stderr, "%s\n", bytes.constData());
        std::fflush(stderr);
    }
    QtMessageHandler previous_ = nullptr;
    inline static std::atomic_uint count_{0};
    inline static std::atomic_uint platform_{0};
    inline static std::atomic_uint expected_{0};
};
} // namespace telemetry_client::checks
#endif
