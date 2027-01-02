// Presses a button of one of the library's questions as a person does: read first, and then with the mouse, in its
// window. For as long as a double click takes a question takes no press, for nobody has read it. The button's own
// signal, emitted by a check, would go past that and prove nothing. MIT.
#ifndef TELEMETRY_CLIENT_ANSWER_QUESTION_HPP
#define TELEMETRY_CLIENT_ANSWER_QUESTION_HPP
#pragma once
#include <QtCore/QPointer>
#include <QtGui/QGuiApplication>
#include <QtGui/QStyleHints>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>

// False when it is not there to be pressed, or has gone while it was read.
inline bool answerQuestion(QQuickItem* button)
{
    const QPointer<QQuickItem> there(button);
    QTest::qWait(QGuiApplication::styleHints()->mouseDoubleClickInterval() + 50);
    if (!there || !there->window() || !there->isVisible() || !there->isEnabled())
        return false;
    QTest::mouseClick(there->window(), Qt::LeftButton, Qt::NoModifier, there->mapToScene(QPointF(there->width() / 2, there->height() / 2)).toPoint());
    return true;
}
#endif
