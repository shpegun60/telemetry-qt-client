// What the serial checks share: counting, waiting and the window's items. MIT.
#ifndef TELEMETRY_CLIENT_TESTS_SERIAL_CHECKS_HPP
#define TELEMETRY_CLIENT_TESTS_SERIAL_CHECKS_HPP
#pragma once

#include <QtCore/QAbstractItemModel>
#include <QtCore/QString>
#include <functional>

class QQuickItem;
class QQuickWindow;

namespace telemetry_client::checks {
class Tally {
public:
    class Outcome {
    public:
        Outcome(Tally& tally, bool right) : tally_(tally), right_(right) {}
        // What was checked, printed at once; true when right. Written after the
        // condition, it is read after it: the words may tell what came of it.
        bool says(const QString& what) const;

    private:
        Tally& tally_;
        const bool right_;
    };
    [[nodiscard]] Outcome operator()(bool right) { return {*this, right}; }
    unsigned passed = 0, failed = 0;
};

bool await(const std::function<bool()>& done, int milliseconds = 10000);
void settle(int milliseconds);
QQuickItem* findItem(QQuickItem* root, const QString& name);
// Shown ones only, in any window of the program, popups included.
QQuickItem* findItem(const QString& name);
// A press and a release at the item's middle, through Qt's test events.
bool click(QQuickItem* item);
bool click(const QString& name);
// Key by key in place of what the field holds.
void type(QQuickItem* field, const QString& text);
QString textOf(const QString& name);
// An endpoint of the Device tree by its name.
QModelIndex endpoint(const QAbstractItemModel* model, const QString& name, const QModelIndex& parent = {});
// The one for this system: a port as Windows names it, or as the others do.
QString ownNamed(const char* onWindows, const char* elsewhere);

void checkMethod(Tally& check);
void checkLooking(Tally& check);
// The program that ends while it looks for the ports; driverAnswers: just
// after, else never. Started by checkLooking() as a process of its own.
int endWhileLooking(int& argc, char** argv, bool driverAnswers);
void checkFramer(Tally& check);
void checkLink(Tally& check);
bool checkForm(Tally& check, const QString& pictures);
void checkOffer(Tally& check);
bool checkSession(Tally& check, const QString& pictures, bool pushes);
// What checkSession left in its folder, by the program started again.
void checkReopened(Tally& check, const QString& home);
bool checkSlowLink(Tally& check, const QString& pictures);
// A real board on a port of this computer: only when the port is named.
bool checkBoard(Tally& check, const QString& port, int baud, int watchSeconds, const QString& pictures);
#ifdef Q_OS_LINUX
void checkPseudoTerminal(Tally& check);
#endif
} // namespace telemetry_client::checks
#endif
