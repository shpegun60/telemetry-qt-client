// The helpers of the serial checks. MIT.
#include "Checks.hpp"

#include <Telemetry/UX/DynamicModels.hpp>
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtGui/QGuiApplication>
#include <QtGui/QKeyEvent>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <QtTest/QTest>
#include <cstdio>

namespace telemetry_client::checks {
bool Tally::Outcome::says(const QString& what) const
{
    ++(right_ ? tally_.passed : tally_.failed);
    std::printf("%s %s\n", right_ ? "ok  " : "FAIL", what.toUtf8().constData());
    std::fflush(stdout);
    return right_;
}

bool await(const std::function<bool()>& done, int milliseconds)
{
    QElapsedTimer clock;
    clock.start();
    while (!done() && clock.elapsed() < milliseconds)
        QCoreApplication::processEvents(QEventLoop::AllEvents | QEventLoop::WaitForMoreEvents, 10);
    return done();
}

void settle(int milliseconds)
{
    (void)await([] { return false; }, milliseconds);
}

QQuickItem* findItem(QQuickItem* root, const QString& name)
{
    if (!root || !root->isVisible())
        return nullptr;
    if (root->objectName() == name)
        return root;
    for (auto* child : root->childItems())
        if (auto* found = findItem(child, name))
            return found;
    return nullptr;
}

QQuickItem* findItem(const QString& name)
{
    for (auto* window : QGuiApplication::allWindows())
        if (auto* quick = qobject_cast<QQuickWindow*>(window); quick && quick->isVisible())
            if (auto* found = findItem(quick->contentItem(), name))
                return found;
    return nullptr;
}

bool click(QQuickItem* item)
{
    if (!item || !item->window() || !item->isEnabled())
        return false;
    QTest::mouseClick(item->window(), Qt::LeftButton, Qt::NoModifier,
                      item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint());
    settle(100);
    return true;
}

bool click(const QString& name) { return click(findItem(name)); }

void type(QQuickItem* field, const QString& text)
{
    if (!field || !field->window())
        return;
    field->forceActiveFocus();
    QMetaObject::invokeMethod(field, "selectAll");
    QTest::keyClick(field->window(), Qt::Key_Delete);
    for (const auto character : text)
        QTest::keyClick(field->window(), character.toLatin1());
    settle(30);
}

QString textOf(const QString& name)
{
    const auto* item = findItem(name);
    return item ? item->property("text").toString() : QString();
}

QModelIndex endpoint(const QAbstractItemModel* model, const QString& name, const QModelIndex& parent)
{
    for (int row = 0; row < model->rowCount(parent); ++row) {
        const auto index = model->index(row, 0, parent);
        if (index.data(telemetry::ux::EndpointModel::IsEndpointRole).toBool() && index.data(telemetry::ux::EndpointModel::NameRole).toString() == name)
            return index;
        if (const auto inside = endpoint(model, name, index); inside.isValid())
            return inside;
    }
    return {};
}

QString ownNamed(const char* onWindows, const char* elsewhere)
{
#ifdef Q_OS_WIN
    Q_UNUSED(elsewhere);
    return QString::fromLatin1(onWindows);
#else
    Q_UNUSED(onWindows);
    return QString::fromLatin1(elsewhere);
#endif
}
} // namespace telemetry_client::checks
