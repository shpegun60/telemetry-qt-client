// What the library asks about a write to the device, as a person reads it and answers it in this window. MIT.
#ifndef TELEMETRY_CLIENT_ASKED_WRITE_HPP
#define TELEMETRY_CLIENT_ASKED_WRITE_HPP
#pragma once
#include "App.hpp"
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QPointer>
#include <QtCore/QThread>
#include <QtQuick/QQuickItem>
#include <algorithm>
#include <functional>

class AskedWrite {
public:
    AskedWrite(telemetry_client::App& app, QObject* root) : app_(app), root_(root) {}

    // The one on the screen; null without one, and with one about something else.
    QObject* dialog() const
    {
        if (app_.files().question().value(QStringLiteral("what")) != QStringLiteral("write"))
            return nullptr;
        for (auto* each : root_->findChildren<QObject*>(QStringLiteral("filesQuestion")))
            if (each->property("visible").toBool())
                return each;
        return nullptr;
    }
    int open() const
    {
        const auto all = root_->findChildren<QObject*>(QStringLiteral("filesQuestion"));
        return int(std::count_if(all.cbegin(), all.cend(), [](auto* each) { return each->property("visible").toBool(); }));
    }
    bool comes(const char* after = "", int milliseconds = 5000) const
    {
        return until([&] { return dialog() && this->after() == QLatin1String(after); }, milliseconds);
    }
    // "", "changed", "partial" ...: of which end it is.
    QString after() const { return app_.files().question().value(QStringLiteral("after")).toString(); }
    QString title() const { return dialog() ? dialog()->property("title").toString() : QString(); }
    QString text(const char* name) const
    {
        auto* found = dialog() ? part(QLatin1String(name)) : nullptr;
        return found && found->isVisible() ? found->property("text").toString() : QString();
    }
    // The title, the words, and the buttons from left to right, one that cannot be pressed in brackets; "2 open" with two.
    QString shown() const
    {
        if (open() > 1)
            return QStringLiteral("%1 open").arg(open());
        if (!dialog())
            return {};
        QStringList out{title()};
        for (const char* each : {"filesQuestionWords", "filesQuestionUnsure", "filesQuestionOver"})
            if (const auto words = text(each); !words.isEmpty())
                out += words;
        QList<QQuickItem*> buttons;
        for (const char* each : {"filesQuestionOpen", "filesQuestionWrite", "filesQuestionPutBack", "filesQuestionCancel"})
            if (auto* button = part(QLatin1String(each)); button && button->isVisible())
                buttons += button;
        std::sort(buttons.begin(), buttons.end(), [](auto* a, auto* b) { return a->mapToScene(QPointF{}).x() < b->mapToScene(QPointF{}).x(); });
        QStringList words;
        for (auto* button : std::as_const(buttons))
            words += (button->isEnabled() ? QStringLiteral("%1") : QStringLiteral("(%1)")).arg(button->property("text").toString());
        return out.join(QStringLiteral(" / ")) + QStringLiteral(" > ") + words.join(QStringLiteral(", "));
    }
    // "filesQuestionWrite": false where it is not there or grey. One that has just taken the place of another is not answered by the second press of a double click.
    bool press(const char* name) const
    {
        const auto number = app_.files().question().value(QStringLiteral("number"));
        const QPointer<QQuickItem> button(dialog() ? part(QLatin1String(name)) : nullptr);
        if (!button || !button->isVisible() || !button->isEnabled())
            return false;
        return until([&] {
            if (app_.files().question().value(QStringLiteral("number")) != number)
                return true;
            if (button)
                QMetaObject::invokeMethod(button, "clicked");
            return app_.files().question().value(QStringLiteral("number")) != number;
        }, 2000);
    }
    QQuickItem* part(const QString& name) const
    {
        QQuickItem* found = nullptr;
        const std::function<void(QQuickItem*)> walk = [&](QQuickItem* item) {
            if (!item || found)
                return;
            if (item->objectName() == name)
                found = item;
            for (auto* child : item->childItems())
                walk(child);
        };
        if (auto* asks = dialog())
            for (const char* side : {"contentItem", "footer"})
                walk(asks->property(side).value<QQuickItem*>());
        return found;
    }

private:
    static bool until(const std::function<bool()>& done, int milliseconds)
    {
        QElapsedTimer clock;
        clock.start();
        while (!done() && clock.elapsed() < milliseconds) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            QThread::msleep(2);
        }
        return done();
    }
    telemetry_client::App& app_;
    QObject* root_;
};
#endif
