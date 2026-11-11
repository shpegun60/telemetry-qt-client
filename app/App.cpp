// The Telemetry Client program: one connection, the reusable UX panels in docks. MIT.
#include "App.hpp"

#include <kddockwidgets/Config.h>
#include <kddockwidgets/qtquick/Platform.h>

#include <QtCore/QDir>
#include <QtCore/QEvent>
#include <QtCore/QCoreApplication>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QSettings>
#include <QtCore/QStandardPaths>
#include <QtGui/QGuiApplication>
#include <QtGui/QPalette>
#include <QtQml/QQmlContext>
#include <QtQuickControls2/QQuickStyle>

namespace telemetry_client {
namespace {
// Save before KDDockWidgets closes the docks; QML onClosing may be too late.
class LayoutCloseFilter final : public QObject {
public:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (event->type() == QEvent::Close) {
            QVariant saved;
            if (!QMetaObject::invokeMethod(watched, "saveLayoutBeforeClose", Q_RETURN_ARG(QVariant, saved)) ||
                !saved.toBool())
                qWarning("Could not save the Telemetry Client layout");
        }
        return false;
    }
};

QString defaultLayoutFile()
{
    const auto directory = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (directory.isEmpty() || !QDir().mkpath(directory))
        return {};
    return QDir(directory).filePath(QStringLiteral("layout.json"));
}
} // namespace

ConnectionHistory::ConnectionHistory(QObject* parent) : QObject(parent)
{
    recent_ = QSettings().value(QStringLiteral("recentConnections")).toStringList();
}

void ConnectionHistory::remember(const QString& address)
{
    const auto value = address.trimmed();
    if (value.isEmpty())
        return;
    recent_.removeAll(value);
    recent_.prepend(value);
    while (recent_.size() > 8)
        recent_.removeLast();
    QSettings().setValue(QStringLiteral("recentConnections"), recent_);
    Q_EMIT recentChanged();
}

void prepareApplication()
{
    QQuickStyle::setStyle(QStringLiteral("TelemetryDark"));
    QQuickStyle::setFallbackStyle(QStringLiteral("Basic"));
    QPalette palette;
    palette.setColor(QPalette::Window, QColor(QStringLiteral("#263b4c")));
    palette.setColor(QPalette::WindowText, QColor(QStringLiteral("#f0f5f9")));
    palette.setColor(QPalette::Base, QColor(QStringLiteral("#17202b")));
    palette.setColor(QPalette::Text, QColor(QStringLiteral("#e8edf5")));
    palette.setColor(QPalette::Button, QColor(QStringLiteral("#233349")));
    palette.setColor(QPalette::ButtonText, QColor(QStringLiteral("#e8edf5")));
    palette.setColor(QPalette::Dark, QColor(QStringLiteral("#172331")));
    palette.setColor(QPalette::Mid, QColor(QStringLiteral("#3b5267")));
    palette.setColor(QPalette::BrightText, QColor(QStringLiteral("#bdcddd")));
    palette.setColor(QPalette::Highlight, QColor(QStringLiteral("#215a68")));
    palette.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#ffffff")));
    palette.setColor(QPalette::PlaceholderText, QColor(QStringLiteral("#718297")));
    QGuiApplication::setPalette(palette);
    // Docking is built into the program: no QML import path or library path.
    KDDockWidgets::initFrontend(KDDockWidgets::FrontendType::QtQuick);
}

App::App(const Options& options) : options_(options), binding_(&connection_)
{
    // Changes and calls stay off until the user ticks "Allow changes and calls".
    binding_.setMutationsAllowed(true);
    device_ = binding_.createProvider();
    compare_ = binding_.createProvider();
    KDDockWidgets::QtQuick::Platform::instance()->setQmlEngine(&engine_);
    engine_.addImportPath(QStringLiteral("qrc:/"));
    QObject::connect(&engine_, &QQmlApplicationEngine::warnings, &engine_, [this](const QList<QQmlError>& list) {
        warnings_ += unsigned(list.size());
        for (const auto& error : list)
            errors_.append(error.toString());
    });
    if (options_.layoutFile.isEmpty())
        options_.layoutFile = defaultLayoutFile();
    auto* context = engine_.rootContext();
    context->setContextProperty(QStringLiteral("connection"), &connection_);
    context->setContextProperty(QStringLiteral("device"), device_);
    context->setContextProperty(QStringLiteral("compareDevice"), compare_);
    context->setContextProperty(QStringLiteral("trendHistory"), &trend_);
    context->setContextProperty(QStringLiteral("connectionHistory"), &history_);
#ifdef TELEMETRY_CLIENT_EMULATED_DEVICE
    context->setContextProperty(QStringLiteral("demoDevice"), &demo_);
#else
    context->setContextProperty(QStringLiteral("demoDevice"), QVariant::fromValue<QObject*>(nullptr));
#endif
    context->setContextProperty(QStringLiteral("startupHost"), options_.host);
    context->setContextProperty(QStringLiteral("startupPort"), options_.port);
    context->setContextProperty(QStringLiteral("defaultFile"),
                                temporary_.isValid() ? temporary_.filePath(QStringLiteral("default.json")) : QString());
    context->setContextProperty(QStringLiteral("savedFile"), options_.layoutFile);
    context->setContextProperty(QStringLiteral("savedLayoutExists"),
                                !options_.layoutFile.isEmpty() && QFile::exists(options_.layoutFile));
}

App::~App() = default;

bool App::load()
{
    if (!device_ || !compare_ || !temporary_.isValid())
        return false;
    engine_.load(QUrl(QStringLiteral("qrc:/Main.qml")));
    if (engine_.rootObjects().size() != 1)
        return false;
    if (options_.saveLayoutOnClose && !options_.layoutFile.isEmpty()) {
        closeFilter_ = std::make_unique<LayoutCloseFilter>();
        root()->installEventFilter(closeFilter_.get());
    }
    return true;
}

QObject* App::root() const
{
    const auto roots = engine_.rootObjects();
    return roots.isEmpty() ? nullptr : roots.first();
}

QQuickWindow* App::window() const
{
    return qobject_cast<QQuickWindow*>(root());
}
} // namespace telemetry_client
