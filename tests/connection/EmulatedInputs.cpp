// 23.5 and 23,5 are one number whatever the system's decimal sign is, and a
// text that is no plain number leaves the device alone and is said. MIT.
#include "EmulatedInputs.hpp"

#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QLocale>
#include <QtCore/QThread>
#include <QtCore/QUrl>
#include <QtCore/QVariantMap>
#include <QtQml/QQmlComponent>
#include <QtQml/QQmlEngine>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>
#include <cstdio>
#include <memory>

namespace {
void settle(int milliseconds = 30)
{
    QElapsedTimer clock;
    clock.start();
    while (clock.elapsed() < milliseconds) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
}
} // namespace

bool checkEmulatedInputs(QQmlEngine& engine, QObject* method)
{
    unsigned checks = 0, failed = 0;
    const auto check = [&](bool ok, const QString& message) {
        ++checks;
        if (!ok)
            ++failed;
        std::printf("emulated inputs %s: %s\n", ok ? "PASS" : "FAIL", qPrintable(message));
        return ok;
    };
    auto* device = method ? method->property("device").value<QObject*>() : nullptr;
    if (!check(device, QStringLiteral("the method has a device")))
        return false;
    const QLocale before;
    const auto voltageBefore = device->property("voltage"), currentBefore = device->property("current");
    for (const char* name : {"en_US", "uk_UA", "de_DE", "ar_EG"}) {
        const auto locale = QString::fromLatin1(name);
        QLocale::setDefault(QLocale(locale));
        QQmlComponent component(&engine, method->property("deviceWindow").toUrl());
        const std::unique_ptr<QObject> made(component.createWithInitialProperties({{QStringLiteral("method"), QVariant::fromValue(method)}}));
        auto* window = qobject_cast<QQuickWindow*>(made.get());
        if (!check(window, locale + QStringLiteral(": the window opens ") + component.errorString()))
            continue;
        window->show();
        window->requestActivate();
        settle(100);
        auto* voltage = window->findChild<QQuickItem*>(QStringLiteral("emulatedVoltage"));
        auto* current = window->findChild<QQuickItem*>(QStringLiteral("emulatedCurrent"));
        auto* refusal = window->findChild<QQuickItem*>(QStringLiteral("emulatedVoltageRefusal"));
        if (!check(voltage && current, locale + QStringLiteral(": it has its inputs")))
            continue;
        const auto type = [&](QQuickItem* field, const char* text) {
            field->forceActiveFocus();
            QMetaObject::invokeMethod(field, "selectAll");
            QTest::keyClick(window, Qt::Key_Backspace);
            for (const char* c = text; *c; ++c)
                QTest::keyClick(window, *c);
        };
        const auto shown = [](QQuickItem* field) { return field->property("text").toString(); };
        const auto said = [&] { return refusal && refusal->isVisible() ? refusal->property("text").toString() : QString(); };
        for (const char* typed : {"23.5", "23,5"}) {
            device->setProperty("voltage", 230.0);
            type(voltage, typed);
            QTest::keyClick(window, Qt::Key_Return);
            settle();
            check(device->property("voltage").toDouble() == 23.5 && shown(voltage) == QStringLiteral("23.500") && said().isEmpty(),
                  QStringLiteral("%1: %2 is 23.5 (the device has %3, the field \"%4\")")
                      .arg(locale, QString::fromLatin1(typed)).arg(device->property("voltage").toDouble()).arg(shown(voltage)));
        }
        // Left with Tab instead of Enter, and the other input.
        type(current, "0,125");
        QTest::keyClick(window, Qt::Key_Tab);
        settle();
        check(device->property("current").toDouble() == 0.125 && shown(current) == QStringLiteral("0.125"),
              QStringLiteral("%1: leaving the field takes 0,125 (the device has %2)").arg(locale).arg(device->property("current").toDouble()));
        device->setProperty("voltage", 23.5);
        for (const char* typed : {"1,234.5", "1,2,3", "1000.5", "12.3456", "-5", "1e2", "abc", ""}) {
            const auto text = QString::fromLatin1(typed);
            const auto wanted = text.isEmpty()
                ? QStringLiteral("Not changed: the field was empty · Voltage takes 0 to 1000, with up to 3 decimals.")
                : QStringLiteral("Not changed: “%1” · Voltage takes 0 to 1000, with up to 3 decimals.").arg(text);
            type(voltage, typed);
            QTest::keyClick(window, Qt::Key_Return);
            settle();
            const bool kept = device->property("voltage").toDouble() == 23.5;
            check(kept && shown(voltage) == text && said() == wanted,
                  QStringLiteral("%1: \"%2\" is refused and stays to be corrected (the device has %3, the field \"%4\", said \"%5\")")
                      .arg(locale, text).arg(device->property("voltage").toDouble()).arg(shown(voltage), said()));
            current->forceActiveFocus();
            settle();
            check(shown(voltage) == QStringLiteral("23.500") && said() == wanted,
                  QStringLiteral("%1: left, the field shows the device's value and still says why (\"%2\")").arg(locale, shown(voltage)));
        }
        // The next edit takes the words away; the ends of the range are in it.
        type(voltage, "0");
        const bool quiet = said().isEmpty();
        QTest::keyClick(window, Qt::Key_Return);
        const bool lowest = device->property("voltage").toDouble() == 0.0;
        type(voltage, "1000");
        QTest::keyClick(window, Qt::Key_Return);
        check(quiet && lowest && device->property("voltage").toDouble() == 1000.0, locale + QStringLiteral(": 0 and 1000 are taken"));
        // Another value from the device shows, once the typing is over.
        current->forceActiveFocus();
        device->setProperty("voltage", 12.25);
        settle();
        check(shown(voltage) == QStringLiteral("12.250"), locale + QStringLiteral(": the field follows the device"));
        window->close();
    }
    QLocale::setDefault(before);
    device->setProperty("voltage", voltageBefore);
    device->setProperty("current", currentBefore);
    std::printf("emulated inputs checks=%u failed=%u\n", checks, failed);
    return failed == 0;
}
