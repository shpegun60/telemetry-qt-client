// The Serial form in the real window: the ports it offers, what it does with a
// typed one, a wrong baud rate, and a port that does not open. MIT.
#include "Checks.hpp"
#include "SerialBench.hpp"
#include "App.hpp"
#include "connection/serial/SerialMethod.hpp"

#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtGui/QKeyEvent>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>

namespace telemetry_client::checks {
namespace {
QString rowsOf(const QString& field)
{
    QStringList rows;
    for (int i = 0;; ++i) {
        const auto* row = findItem(field + QStringLiteral("Row_%1").arg(i));
        if (!row)
            return rows.join(QStringLiteral(" | "));
        rows += row->property("text").toString();
    }
}

bool listOpen(const QString& field)
{
    const auto* item = findItem(field);
    return item && item->property("listOpen").toBool();
}
} // namespace

bool checkForm(Tally& check, const QString& pictures)
{
    const auto board = ownNamed("COM6", "/dev/ttyACM0"), other = ownNamed("COM3", "/dev/ttyS0"),
               tenth = ownNamed("COM10", "/dev/ttyS10"), absent = ownNamed("COM1", "/dev/ttyS1");
    const serial::PortEntry stlink{board, QStringLiteral("STMicroelectronics STLink Virtual COM Port"), true};
    const serial::PortEntry modem{other, QStringLiteral("Standard Serial over Bluetooth link"), false};
    const serial::PortEntry last{tenth, QStringLiteral("Communications Port"), false};

    SerialBench bench;
    Options options;
    options.saveLayoutOnClose = false;
    // What a hand-edited project might hold: neither value is of its kind.
    options.startMethod = QStringLiteral("serial");
    options.startSettings = {{QStringLiteral("port"), 6}, {QStringLiteral("baud"), QStringLiteral("115200")}};
    App app(options);
    auto* method = qobject_cast<SerialMethod*>(app.method(QStringLiteral("serial")));
    if (!check(method != nullptr).says(QStringLiteral("the program has the Serial method")))
        return false;
    method->setSystem(bench.system());
    if (!check(app.load()).says(QStringLiteral("the window opens")))
        return false;
    auto& window = *app.window();
    window.resize(1100, 700);
    window.show();
    settle(400);
    auto* root = app.root();
    const auto picture = [&](const QString& name) {
        if (pictures.isEmpty())
            return;
        settle(250);
        const auto path = QDir(pictures).filePath(name + QStringLiteral(".png"));
        check(window.grabWindow().save(path)).says(QStringLiteral("picture %1").arg(name));
    };
    const auto problem = [&] { return root->property("selectionProblem").toString(); };
    const auto selection = [&] { return root->property("selectionText").toString(); };
    const auto note = [] { return textOf(QStringLiteral("serialPortNote")); };
    const auto port = [] { return findItem(QStringLiteral("serialPort")); };
    const auto baud = [] { return findItem(QStringLiteral("serialBaud")); };
    const auto key = [&](Qt::Key code) {
        QTest::keyClick(&window, code);
        settle(80);
    };
    const auto connectOn = [] {
        const auto* button = findItem(QStringLiteral("connectButton"));
        return button && button->isEnabled();
    };

    check(problem() == QStringLiteral("Choose a port") && !connectOn() && !app.connection().connecting())
          .says(QStringLiteral("stored values of a wrong kind are refused in words: %1").arg(problem()));
    check(bench.listCount() == 0 && bench.openCount() == 0).says(QStringLiteral("no port is looked for until the form opens"));

    // The start card's row opens the form, with no port on the computer. Looking
    // for the ports takes a while here, and the window does not wait for it.
    bench.setListMs(700);
    QElapsedTimer clock;
    clock.start();
    check(click(QStringLiteral("startMethod_serial"))).says(QStringLiteral("the start card has a Serial row"));
    check(await([&] { return port() != nullptr; }, 3000)).says(QStringLiteral("the row opens the form"));
    check(clock.elapsed() < 650 && note() == QStringLiteral("Looking for ports…"))
          .says(QStringLiteral("the form is there before the ports are found (%1 ms, \"%2\")").arg(clock.elapsed()).arg(note()));
    check(await([&] { return method->portsKnown(); }, 3000) &&
              note() == QStringLiteral("No serial port on this computer. Plug the device in, or type the port's name."))
          .says(QStringLiteral("no port present is said: \"%1\"").arg(note()));
    check(port() && port()->property("text").toString().isEmpty() && baud()->property("text").toString().isEmpty())
          .says(QStringLiteral("the wrong values are not shown as text"));
    bench.setListMs(0);
    check(click(QStringLiteral("panelMethod_tcp")) && click(QStringLiteral("panelMethod_serial")) && baud())
          .says(QStringLiteral("to TCP and back"));
    type(baud(), QStringLiteral("115200"));
    picture(QStringLiteral("ua1-no-port"));
    check(click(QStringLiteral("serialPortChoices")) && listOpen(QStringLiteral("serialPort"))).says(QStringLiteral("▾ opens the list"));
    key(Qt::Key_Escape);
    check(!listOpen(QStringLiteral("serialPort")) && port()).says(QStringLiteral("Escape closes the list and not the form"));

    // Plugged in while the form is open.
    bench.plug(last);
    bench.plug(modem);
    bench.plug(stlink);
    check(await([&] { return port()->property("text").toString() == board; }, 4000))
          .says(QStringLiteral("the one port on USB is offered when it is plugged in"));
    check(note() == stlink.description && selection() == QStringLiteral("Serial · %1 at 115,200 baud").arg(board) &&
              problem().isEmpty() && connectOn())
          .says(QStringLiteral("with its description: \"%1\", \"%2\"").arg(note(), selection()));
    settle(2300);
    check(bench.openCount() == 0 && !app.connection().connecting()).says(QStringLiteral("offered, never connected by itself"));

    const auto looked = bench.listCount();
    check(click(QStringLiteral("serialPortChoices")) && listOpen(QStringLiteral("serialPort")) &&
              await([&] { return bench.listCount() > looked; }, 1000))
          .says(QStringLiteral("the ports are looked for again when the list opens"));
    const auto rows = rowsOf(QStringLiteral("serialPort"));
    check(rows == QStringLiteral("%1, %2 | %3, %4 | %5, %6").arg(board, stlink.description, other, modem.description, tenth,
                                                                  last.description))
          .says(QStringLiteral("the list: %1").arg(rows));
    picture(QStringLiteral("ua1-ports"));
    check(click(QStringLiteral("serialPortRow_1")) && port()->property("text").toString() == other &&
              !listOpen(QStringLiteral("serialPort")))
          .says(QStringLiteral("a row clicked is chosen"));
    // The same with the keyboard alone.
    port()->forceActiveFocus();
    key(Qt::Key_Down);
    check(listOpen(QStringLiteral("serialPort"))).says(QStringLiteral("Down opens the list"));
    key(Qt::Key_Up);
    key(Qt::Key_Return);
    check(port()->property("text").toString() == board && !listOpen(QStringLiteral("serialPort")))
          .says(QStringLiteral("Up and Enter choose the row above: %1").arg(port()->property("text").toString()));

    // Typed by hand: a port that is absent now, and another spelling.
    type(port(), absent);
    check(port()->property("text").toString() == absent && note().startsWith(QStringLiteral("Not on this computer now")) &&
              problem().isEmpty())
          .says(QStringLiteral("an absent port may be typed, and is not completed to %1: \"%2\"").arg(tenth, note()));
    type(port(), ownNamed("com6", "ttyACM0"));
    check(selection() == QStringLiteral("Serial · %1 at 115,200 baud").arg(board) && note() == stlink.description)
          .says(QStringLiteral("another spelling is the same port: %1").arg(selection()));
    baud()->forceActiveFocus();
    settle(50);
    check(port()->property("text").toString() == board).says(QStringLiteral("and is written the one way when the field is left"));
    // Emptied by the user, it stays empty: the likely port is offered once.
    type(port(), QString());
    settle(2300);
    check(port()->property("text").toString().isEmpty() && problem() == QStringLiteral("Choose a port") && !connectOn())
          .says(QStringLiteral("an emptied field stays empty and is named"));
    type(port(), board);

    type(baud(), QStringLiteral("100"));
    check(problem() == QStringLiteral("Enter a baud rate from 1,200 to 4,000,000") && !connectOn())
          .says(QStringLiteral("a wrong baud rate is named, Connect is off"));
    picture(QStringLiteral("ua1-wrong-baud"));
    check(click(QStringLiteral("serialBaudChoices"))).says(QStringLiteral("the usual rates open"));
    const auto rates = rowsOf(QStringLiteral("serialBaud"));
    check(rates.startsWith(QStringLiteral("9600 | 19200 | 38400 | 57600 | 115200 | 230400"))).says(QStringLiteral("the rates: %1").arg(rates));
    check(click(QStringLiteral("serialBaudRow_4")) && baud()->property("text").toString() == QStringLiteral("115200") && connectOn())
          .says(QStringLiteral("a usual rate chosen"));
    type(baud(), QStringLiteral("250000"));
    check(selection() == QStringLiteral("Serial · %1 at 250,000 baud").arg(board) && connectOn()).says(QStringLiteral("a rate typed"));
    type(baud(), QStringLiteral("115200"));

    // Out of the form with the keyboard: Port, Baud rate, and nothing between.
    port()->forceActiveFocus();
    key(Qt::Key_Tab);
    check(baud()->hasActiveFocus()).says(QStringLiteral("Tab goes from the port to the baud rate"));

    // Taken by another program: said in words, in the panel's place and here.
    bench.setTaken(board, true);
    baud()->forceActiveFocus();
    key(Qt::Key_Return);
    const auto taken = QStringLiteral("%1 is in use by another program. Close it there, then connect again.").arg(board);
    check(await([&] { return app.connection().lastError() == taken; }, 5000))
          .says(QStringLiteral("Enter in the form connects; the port is taken: \"%1\"").arg(app.connection().lastError()));
    check(await([&] { return textOf(QStringLiteral("startFailure")) == QStringLiteral("The last attempt failed: ") + taken; }, 2000))
          .says(QStringLiteral("the start card says why: \"%1\"").arg(textOf(QStringLiteral("startFailure"))));
    check(textOf(QStringLiteral("connectionState")).startsWith(QStringLiteral("Not connected: %1 is in use").arg(board)))
          .says(QStringLiteral("the header says why: \"%1\"").arg(textOf(QStringLiteral("connectionState"))));
    // A sentence this long must not push the last switch out of the window.
    settle(200);
    const auto* locked = findItem(QStringLiteral("allowChanges"));
    const auto edge = locked ? locked->mapToScene(QPointF(locked->width(), 0)).x() : 1e9;
    check(edge <= app.window()->width())
          .says(QStringLiteral("the header fits a window %1 wide: its last button ends at %2").arg(app.window()->width()).arg(edge));
    picture(QStringLiteral("ua1-port-taken"));
    check(app.history().recent().isEmpty()).says(QStringLiteral("a port that did not open is not in Recent"));
    check(app.warnings() == 0 && app.errors().isEmpty()).says(QStringLiteral("no QML warning: %1").arg(app.errors().join(QLatin1Char('\n'))));
    return true;
}
} // namespace telemetry_client::checks
