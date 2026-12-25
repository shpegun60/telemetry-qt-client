// The Telemetry Client program: one connection, the reusable UX panels in docks. MIT.
#include "App.hpp"
#include <QtCore/QRegularExpression>

#include <kddockwidgets/Config.h>
#include <kddockwidgets/qtquick/Platform.h>
#include <kddockwidgets/qtquick/ViewFactory.h>
#include <kddockwidgets/qtquick/views/View.h>
#include <kddockwidgets/core/DockRegistry.h>
#include <kddockwidgets/core/Layout.h>
#include <kddockwidgets/core/MainWindow.h>

#include <QtCore/QDir>
#include <QtCore/QEvent>
#include <QtCore/QCoreApplication>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QDateTime>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QSettings>
#include <QtCore/QPointer>
#include <QtCore/QTimer>
#include <QtCore/QtMath>
#include <QtGui/QFont>
#include <QtGui/QFontDatabase>
#include <QtGui/QGuiApplication>
#include <QtGui/QPalette>
#include <QtQml/QQmlContext>
#include <QtQuick/QQuickItem>
#include <QtQuickControls2/QQuickStyle>
#include <Telemetry/UX/ColumnArrangement.hpp>
#include <Telemetry/UX/Wording.hpp>

#include <algorithm>

// RenameDevice.qml and WriteToDevice.qml, DeviceFilesPanel.qml match these by number.
using RenameResult = telemetry::integration::qt::ConnectionSession::RenameResult;
static_assert(int(RenameResult::Renamed) == 0 && int(RenameResult::RenamedUntilRestart) == 1 &&
              int(RenameResult::RenamedNotKept) == 2 && int(RenameResult::NotRenamed) == 3 &&
              int(RenameResult::Unconfirmed) == 4);
// Main.qml tells by these how a Command or a Service ended.
using CallOutcome = telemetry::ux::states::Outcome;
static_assert(int(CallOutcome::None) == 0 && int(CallOutcome::Done) == 1 && int(CallOutcome::Accepted) == 2);
using Transfers = telemetry::ux::DeviceFileTransfers;
static_assert(int(Transfers::State::Cancelled) == 3 && int(Transfers::State::Failed) == 4 &&
              int(Transfers::State::Writing) == 5 && int(Transfers::State::Written) == 6);
static_assert(int(Transfers::Outcome::Checked) == 1 && int(Transfers::Outcome::NotChecked) == 3 &&
              int(Transfers::Outcome::Changed) == 4 && int(Transfers::Outcome::NotKnown) == 5 &&
              int(Transfers::Outcome::Partial) == 8 && int(Transfers::Outcome::Failed) == 9);

namespace telemetry_client {
void PaletteFocus::capture()
{
    window_ = qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow());
    item_ = window_ ? window_->activeFocusItem() : nullptr;
}

void PaletteFocus::restore()
{
    const auto window = window_;
    const auto item = item_;
    window_.clear();
    item_.clear();
    if (!window || !window->isVisible())
        return;
    window->requestActivate();
    if (window && item && item->isVisible() && item->window() == window)
        item->forceActiveFocus(Qt::PopupFocusReason);
}

namespace {
// Decide before KDDockWidgets closes any dock. QML onClosing is delivered only
// after native event filters, so it is too late to cancel unsaved-file teardown.
class LayoutCloseFilter final : public QObject {
public:
    explicit LayoutCloseFilter(bool saveLayout) : saveLayout_(saveLayout) {}
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (event->type() == QEvent::Close) {
            QVariant approved;
            const bool invoked = QMetaObject::invokeMethod(watched, "prepareWindowClose", Q_RETURN_ARG(QVariant, approved),
                                                          Q_ARG(QVariant, saveLayout_));
            if (!invoked || !approved.toBool()) {
                event->ignore();
                if (!invoked) qWarning("Could not prepare the Telemetry Client close");
                return true;
            }
        }
        return false;
    }
private:
    bool saveLayout_;
};

// An anchored QtQuick DockingArea does not propagate its changing minimum
// to the host QWindow. Below that minimum KDDW keeps the previous splitter
// geometry, so the host must clamp its own window instead of clipping docks.
class DockingMinimum final : public QObject {
public:
    DockingMinimum(QQuickWindow* window, KDDockWidgets::QtQuick::View* area)
        : window_(window), area_(area), baseline_(window->minimumSize())
    {
        QObject::connect(area, &KDDockWidgets::QtQuick::View::geometryUpdated, this, [this] { schedule(); });
        QObject::connect(area, &QQuickItem::widthChanged, this, [this] { schedule(); });
        QObject::connect(area, &QQuickItem::heightChanged, this, [this] { schedule(); });
        QObject::connect(window, &QWindow::widthChanged, this, [this] { schedule(); });
        QObject::connect(window, &QWindow::heightChanged, this, [this] { schedule(); });
        for (const auto* name : {"header", "footer", "menuBar"}) {
            if (auto* item = qobject_cast<QQuickItem*>(window->property(name).value<QObject*>())) {
                QObject::connect(item, &QQuickItem::implicitWidthChanged, this, [this] { schedule(); });
                QObject::connect(item, &QQuickItem::heightChanged, this, [this] { schedule(); });
            }
        }
        schedule();
    }

private:
    void schedule()
    {
        if (pending_) return;
        pending_ = true;
        QTimer::singleShot(0, this, [this] {
            pending_ = false;
            if (!window_ || !area_) return;
            // Layout minima cover only the docking content; header, menu and
            // status bar take the rest of the window's current height.
            const auto chrome = QSize(qMax(0, qCeil(window_->width() - area_->QQuickItem::width())),
                                      qMax(0, qCeil(window_->height() - area_->QQuickItem::height())));
            auto required = baseline_.expandedTo(area_->minSize() + chrome);
            for (const auto* name : {"header", "footer", "menuBar"}) {
                if (auto* item = qobject_cast<QQuickItem*>(window_->property(name).value<QObject*>()))
                    required.setWidth(qMax(required.width(), qCeil(item->implicitWidth())));
            }
            window_->setMinimumSize(required);
            // Window managers constrain interactive resizing; QWindow::resize
            // may still request less, as native hosts and checks can do.
            const auto size = window_->size().expandedTo(required);
            if (size != window_->size()) window_->resize(size);
        });
    }
    QPointer<QQuickWindow> window_;
    QPointer<KDDockWidgets::QtQuick::View> area_;
    QSize baseline_;
    bool pending_ = false;
};

} // namespace

namespace {
constexpr QLatin1StringView recentKey{"connections/recent"};
constexpr QLatin1StringView lastKey{"connections/last"};

// The same target again: the method and its label (each method folds the case
// its targets ignore).
QString identity(const QString& method, const QString& label)
{
    return method + QLatin1Char(' ') + label.trimmed();
}

QString methodOf(const QVariant& entry)
{
    return entry.toMap().value(QStringLiteral("method")).toString();
}

QByteArray compact(const QJsonDocument& document)
{
    return document.toJson(QJsonDocument::Compact);
}
} // namespace

ConnectionHistory::ConnectionHistory(const QString& settingsFile, QObject* parent)
    : QObject(parent)
{
    setStorage(settingsFile);
}

void ConnectionHistory::setStorage(const QString& settingsFile)
{
    // Detaching keeps what this session knows: a project stops the
    // connections being written, it does not take them away.
    if (settingsFile.isEmpty()) {
        store_.reset();
        return;
    }
    recent_.clear();
    last_.clear();
    store_.reset();
    store_ = std::make_unique<QSettings>(settingsFile, QSettings::IniFormat);
    const auto recent = QJsonDocument::fromJson(store_->value(recentKey).toByteArray());
    if (recent.isArray()) {
        for (const auto entries = recent.array(); const auto& entry : entries)
            if (entry.isObject() && entry[QStringLiteral("method")].isString() &&
                entry[QStringLiteral("settings")].isObject())
                recent_.append(entry.toObject().toVariantMap());
    } else {
        // Before connection methods the list held "host:port" texts: TCP
        // entries, the newest also the last connection.
        for (const auto addresses = store_->value(QStringLiteral("recentConnections")).toStringList(); const auto& address : addresses) {
            const auto colon = address.lastIndexOf(QLatin1Char(':'));
            const auto port = colon < 0 ? 0u : address.mid(colon + 1).toUInt();
            if (colon > 0 && port > 0 && port <= 65535)
                recent_.append(QVariantMap{
                    {QStringLiteral("method"), QStringLiteral("tcp")},
                    {QStringLiteral("settings"), QVariantMap{{QStringLiteral("host"), address.left(colon)},
                                                             {QStringLiteral("port"), int(port)}}},
                    {QStringLiteral("label"), address.left(colon).toLower() + address.mid(colon)},
                    {QStringLiteral("time"), QString()}});
        }
    }
    trim();
    const auto last = QJsonDocument::fromJson(store_->value(lastKey).toByteArray());
    if (last.isObject() && last[QStringLiteral("method")].isString())
        last_ = last.object().toVariantMap();
    else if (!recent.isArray() && !recent_.isEmpty()) {
        const auto newest = recent_.first().toMap();
        last_ = {{QStringLiteral("method"), newest.value(QStringLiteral("method"))},
                 {QStringLiteral("settings"), newest.value(QStringLiteral("settings"))}};
    }
    Q_EMIT changed();
}

ConnectionHistory::~ConnectionHistory() = default;

void ConnectionHistory::setKnownMethods(const QStringList& methods)
{
    known_ = methods;
    trim();
    Q_EMIT changed();
}

// At most `limit` entries this build can use; entries of other methods are kept
// and do not take their places.
void ConnectionHistory::trim()
{
    int usable = 0;
    for (auto it = recent_.begin(); it != recent_.end();) {
        const bool counts = known_.isEmpty() || known_.contains(methodOf(*it));
        if (counts && ++usable > limit)
            it = recent_.erase(it);
        else
            ++it;
    }
}

void ConnectionHistory::remember(const QString& method, const QVariantMap& settings, const QString& label, bool listed)
{
    if (method.isEmpty())
        return;
    last_ = {{QStringLiteral("method"), method}, {QStringLiteral("settings"), settings}};
    if (store_) store_->setValue(lastKey, compact(QJsonDocument(QJsonObject::fromVariantMap(last_))));
    if (listed) {
        const auto key = identity(method, label);
        for (auto it = recent_.begin(); it != recent_.end();) {
            const auto entry = it->toMap();
            if (identity(entry.value(QStringLiteral("method")).toString(),
                         entry.value(QStringLiteral("label")).toString()) == key)
                it = recent_.erase(it);
            else
                ++it;
        }
        recent_.prepend(QVariantMap{{QStringLiteral("method"), method},
                                    {QStringLiteral("settings"), settings},
                                    {QStringLiteral("label"), label},
                                    {QStringLiteral("time"), QDateTime::currentDateTime().toString(Qt::ISODate)}});
        trim();
        QJsonArray stored;
        for (const auto& entry : std::as_const(recent_))
            stored.append(QJsonObject::fromVariantMap(entry.toMap()));
        if (store_) store_->setValue(recentKey, compact(QJsonDocument(stored)));
    }
    if (store_) store_->sync();
    Q_EMIT changed();
}

namespace {
constexpr QLatin1StringView zoomKey{"view/zoom"};

// KDDockWidgets' views, with the title bar and the tab bar replaced by the
// program's own, which follow the zoom (DockTitleBar.qml, DockTabBar.qml).
class DockViews final : public KDDockWidgets::QtQuick::ViewFactory {
public:
    QUrl titleBarFilename() const override { return QUrl(QStringLiteral("qrc:/qt/qml/TelemetryClient/workspace/DockTitleBar.qml")); }
    QUrl tabbarFilename() const override { return QUrl(QStringLiteral("qrc:/qt/qml/TelemetryClient/workspace/DockTabBar.qml")); }
};
} // namespace

namespace {
// The arrangements as one JSON text: a nested map reads back the same from
// every QSettings format.
constexpr auto columnsKey = "columns/layouts";
} // namespace

ColumnSettings::ColumnSettings(const QString& settingsFile, QObject* parent)
    : QObject(parent)
{
    connect(telemetry::ux::ColumnStore::instance(), &telemetry::ux::ColumnStore::layoutsChanged, this,
            &ColumnSettings::save);
    setStorage(settingsFile);
}

ColumnSettings::~ColumnSettings() = default;

void ColumnSettings::setStorage(const QString& settingsFile)
{
    store_.reset();
    if (!settingsFile.isEmpty())
        store_ = std::make_unique<QSettings>(settingsFile, QSettings::IniFormat);
    QVariantMap layouts;
    if (store_) {
        const auto document = QJsonDocument::fromJson(store_->value(QLatin1String(columnsKey)).toString().toUtf8());
        if (document.isObject())
            layouts = document.object().toVariantMap();
    }
    loading_ = true;
    telemetry::ux::ColumnStore::instance()->setLayouts(layouts);
    loading_ = false;
}

void ColumnSettings::save()
{
    if (loading_ || !store_)
        return;
    const auto layouts = telemetry::ux::ColumnStore::instance()->layouts();
    if (layouts.isEmpty())
        store_->remove(QLatin1String(columnsKey));
    else
        store_->setValue(QLatin1String(columnsKey),
                         QString::fromUtf8(QJsonDocument(QJsonObject::fromVariantMap(layouts)).toJson(QJsonDocument::Compact)));
    store_->sync();
}

Zoom::Zoom(const QString& settingsFile, QObject* parent)
    : QObject(parent)
{
    setStorage(settingsFile);
}

void Zoom::setStorage(const QString& settingsFile)
{
    store_.reset();
    if (!settingsFile.isEmpty())
        store_ = std::make_unique<QSettings>(settingsFile, QSettings::IniFormat);
    // Only a step is taken back; anything else is the default.
    percent_ = 100;
    const int saved = store_ ? store_->value(zoomKey, 100).toInt() : 100;
    if (std::find(std::begin(steps), std::end(steps), saved) != std::end(steps))
        percent_ = saved;
    apply();
    Q_EMIT changed();
}

Zoom::~Zoom() = default;

qreal Zoom::defaultBody()
{
    const qreal system = QFontDatabase::systemFont(QFontDatabase::GeneralFont).pointSizeF();
    return std::max<qreal>(10.0, (system > 0 ? system : 9.0) * 10.0 / 9.0);
}

void Zoom::zoomIn()
{
    const auto* next = std::upper_bound(std::begin(steps), std::end(steps), percent_);
    if (next != std::end(steps))
        set(*next);
}

void Zoom::zoomOut()
{
    const auto* at = std::lower_bound(std::begin(steps), std::end(steps), percent_);
    if (at != std::begin(steps))
        set(*(at - 1));
}

void Zoom::reset()
{
    set(100);
}

void Zoom::apply() const
{
    QFont font = QGuiApplication::font();
    font.setPointSizeF(body());
    QGuiApplication::setFont(font);
}

void Zoom::set(int percent)
{
    if (percent == percent_)
        return;
    percent_ = percent;
    if (store_) store_->setValue(zoomKey, percent_);
    apply();
    Q_EMIT changed();
}

constexpr QLatin1StringView protocolTermsKey{"view/protocolTerms"};

DeviceModelCopy::DeviceModelCopy(telemetry::integration::qt::ConnectionSession* connection, QObject* parent)
    : QObject(parent), connection_(connection)
{
}

QString DeviceModelCopy::modelsFolder(const QString& projectRoot)
{
    return projectRoot.isEmpty() ? QString() : QDir(projectRoot).filePath(QStringLiteral(".telemetry/models"));
}

QString DeviceModelCopy::keep(const QString& projectRoot, const QString& deviceName)
{
    using State = telemetry::integration::qt::ConnectionSession::ModbusMapState;
    const auto storage = connection_ && connection_->ready() ? connection_->storage() : nullptr;
    if (!storage || storage->descriptor.isEmpty())
        return tr("no device is connected");
    auto name = deviceName.trimmed();
    for (const auto refused = QStringLiteral("<>:\"/\\|?*"); const QChar c : refused)
        name.replace(c, QLatin1Char('_'));
    // What Windows also refuses in a folder name: control characters, a name
    // ending in a dot or a space, and its device names (COM3, NUL, ...).
    for (QChar& c : name)
        if (c.unicode() < 0x20) c = QLatin1Char('_');
    while (name.endsWith(QLatin1Char('.')) || name.endsWith(QLatin1Char(' ')))
        name.chop(1);
    {
        static const QRegularExpression deviceName(QStringLiteral("^(CON|PRN|AUX|NUL|COM[0-9]|LPT[0-9])(\\..*)?$"),
                                                   QRegularExpression::CaseInsensitiveOption);
        if (deviceName.match(name).hasMatch()) name.prepend(QLatin1Char('_'));
    }
    if (projectRoot.isEmpty() || name.isEmpty())
        return tr("no project or no device name");
    if (name.startsWith(QLatin1Char('.')))
        return tr("a device named %1 can't have a folder of that name").arg(name);
    const auto folder = QDir(modelsFolder(projectRoot)).filePath(name);
    const auto state = connection_->modbusMapState();
    auto map = state == State::Known ? connection_->modbusMap() : QByteArray();
    if (state != State::Known) {
        // The map is still being read, or cannot be, or the device has none:
        // there is nothing to put in the place of an earlier copy. One that
        // cannot be read is left where it is, with its descriptor.
        QFile previous(QDir(folder).filePath(QStringLiteral("telemetry/modbus.bin")));
        if (previous.exists()) {
            const auto bytes = previous.open(QIODevice::ReadOnly) ? previous.readAll() : QByteArray();
            if (!previous.isOpen() || previous.error() != QFileDevice::NoError || bytes.size() != previous.size())
                return tr("the earlier copy can't be read and is left as it is: %1: %2")
                    .arg(QDir::toNativeSeparators(previous.fileName()), previous.errorString());
            // One the device no longer has a map for goes (keep).
            if (state != State::Absent)
                map = bytes;
        }
    }
    QString error;
    if (!telemetry::ux::ModbusMapFile::keep(folder, storage->descriptor, map, error))
        return error;
    if (map_.folder() == folder)
        map_.reload();
    return {};
}

void DeviceModelCopy::findLatest(const QString& projectRoot)
{
    QString newest;
    QDateTime when;
    if (!projectRoot.isEmpty()) {
        const auto folders = QDir(modelsFolder(projectRoot)).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const auto& folder : folders) {
            const QFileInfo map(QDir(folder.absoluteFilePath()).filePath(QStringLiteral("telemetry/modbus.bin")));
            if (map.exists() && (newest.isEmpty() || map.lastModified() > when)) {
                newest = folder.absoluteFilePath();
                when = map.lastModified();
            }
        }
    }
    map_.setDeviceName(newest.isEmpty() ? QString() : QFileInfo(newest).fileName());
    if (map_.folder() == newest)
        map_.reload();
    else
        map_.setFolder(newest);
}

ProtocolTerms::ProtocolTerms(const QString& settingsFile, QObject* parent)
    : QObject(parent)
{
    setStorage(settingsFile);
}

ProtocolTerms::~ProtocolTerms() = default;

void ProtocolTerms::setStorage(const QString& settingsFile)
{
    store_.reset();
    if (!settingsFile.isEmpty())
        store_ = std::make_unique<QSettings>(settingsFile, QSettings::IniFormat);
    telemetry::ux::Wording::showTerms(store_ && store_->value(protocolTermsKey, false).toBool());
    Q_EMIT changed();
}

bool ProtocolTerms::on() const
{
    return telemetry::ux::Wording::termsShown();
}

void ProtocolTerms::setOn(bool on)
{
    if (on == this->on())
        return;
    telemetry::ux::Wording::showTerms(on);
    if (store_) store_->setValue(protocolTermsKey, on);
    Q_EMIT changed();
}

namespace {
// The application palette - for every window, dock title bars and floating
// docks included - read from the Telemetry.UX Theme roles themselves, before
// the first window, so the one set of colours is Theme.qml's.
void applyThemePalette(QQmlEngine& engine)
{
    auto* theme = engine.singletonInstance<QObject*>("Telemetry.UX", "Theme");
    if (!theme)
        return;
    struct Entry { QPalette::ColorRole role; const char* role_name; };
    static constexpr Entry entries[] = {
        {QPalette::Window, "surfaceTitleBar"},
        {QPalette::WindowText, "textPrimary"},
        {QPalette::Base, "surface"},
        {QPalette::AlternateBase, "surfaceAlternate"},
        {QPalette::Text, "textPrimary"},
        {QPalette::Button, "buttonFill"},
        {QPalette::ButtonText, "textPrimary"},
        {QPalette::Light, "buttonFillPressed"},
        {QPalette::Midlight, "buttonFill"},
        {QPalette::Dark, "surfaceBar"},
        {QPalette::Mid, "outlineVariant"},
        {QPalette::Shadow, "shadow"},
        {QPalette::BrightText, "textSecondary"},
        {QPalette::Highlight, "stateSelected"},
        {QPalette::HighlightedText, "selectedForeground"},
        {QPalette::PlaceholderText, "textMuted"},
        {QPalette::ToolTipBase, "surface"},
        {QPalette::ToolTipText, "textPrimary"},
    };
    QPalette palette;
    for (const auto& entry : entries)
        palette.setColor(entry.role, theme->property(entry.role_name).value<QColor>());
    QGuiApplication::setPalette(palette);
}
} // namespace

void prepareApplication()
{
    // The host owns the session; QML uses its stable enum names for words,
    // never numeric codes or parsing the SDK's diagnostic sentences.
    qmlRegisterUncreatableType<telemetry::integration::qt::ConnectionSession>(
        "Telemetry.Client", 1, 0, "ConnectionSession", QStringLiteral("The application owns its connection"));
    // The library's C++ QML types (the Viewer's hex grid, the UndoRouter).
    telemetry::ux::registerQmlTypes();
    QQuickStyle::setStyle(QStringLiteral("TelemetryDark"));
    QQuickStyle::setFallbackStyle(QStringLiteral("Basic"));
    // The type scale's base (Telemetry.UX Type) at no zoom: Windows' 9 pt system
    // font becomes 10 pt, a 13.3 px body as an IDE's, and a larger system font
    // stays larger. The App applies its saved zoom before the first window,
    // since Qt.application.font does not notify.
    QFont font = QGuiApplication::font();
    font.setPointSizeF(Zoom::defaultBody());
    QGuiApplication::setFont(font);
    // Docking is built into the program: no QML import path or library path.
    KDDockWidgets::initFrontend(KDDockWidgets::FrontendType::QtQuick);
    // A dock group's title merges into its tab row, with the buttons on the
    // tabs: one row where there were two (WINDOW_LAYOUT.md, slice 1). A dock
    // on its own keeps its title bar.
    auto& config = KDDockWidgets::Config::self();
    config.setFlags(config.flags() | KDDockWidgets::Config::Flag_HideTitleBarWhenTabsVisible |
                    KDDockWidgets::Config::Flag_ShowButtonsOnTabBarIfTitleBarHidden |
                    KDDockWidgets::Config::Flag_AllowSwitchingTabsViaMenu |
                    // A double click on a floating window's title maximises and restores it
                    // rather than docking it (WN-1); DockTitleBar.qml draws the button, since
                    // Flag_TitleBarHasMaximizeButton would take every bar's float button away.
                    // Windows snapping comes with the default Flag_AeroSnapWithClientDecos.
                    KDDockWidgets::Config::Flag_DoubleClickMaximizes);
    // The program's own dock title bar, which follows the zoom.
    config.setViewFactory(new DockViews());
}

App::App(const Options& options)
    : options_(options), recent_(options.recentProjectsFile), noProjectLayout_(options.layoutFile),
      noProjectSettings_(options.settingsFile), binding_(&connection_), history_(options.settingsFile),
      zoom_(options.settingsFile), protocolTerms_(options.settingsFile), columns_(options.settingsFile),
      methods_(makeConnectionMethods(connection_))
{
    // Every item starts at the saved zoom; the window binds the rest.
    zoom_.apply();
    QStringList known;
    for (const auto& method : methods_)
        known.append(method->id());
    history_.setKnownMethods(known);
    // Changes and calls stay off until the user ticks "Allow changes and calls".
    binding_.setMutationsAllowed(true);
    device_ = binding_.createProvider();
    // The device's changes are steps of the workspace's history, and so is
    // Reset Columns (CO-1).
    device_->setHistory(&workspaceHistory_);
    telemetry::ux::ColumnStore::instance()->setHistory(&workspaceHistory_);
    // The "+" rows' words name the device ("Nothing on Bench R matches …")
    // instead of "this device", following a rename or another device.
    const auto nameDevice = [this] { device_->setDeviceName(connection_.deviceName()); };
    QObject::connect(&connection_, &telemetry::integration::qt::ConnectionSession::identityChanged, device_, nameDevice);
    nameDevice();
    endpointSelection_ = std::make_unique<EndpointSelection>(device_, &connection_);
    watchRecording_ = std::make_unique<WatchRecording>(&project_, device_, &connection_);
    recordedTraces_ = std::make_unique<ProjectTraces>(&project_, &historyReader_);
    projectRecordings_ = std::make_unique<ProjectRecordings>(&project_, watchRecording_.get(), recordedTraces_.get(), &historyReader_);
    QObject::connect(watchRecording_.get(), &WatchRecording::opened, recordedTraces_.get(),
        [this](const QString& path, const QString& run) {
            // The Trend follows a new run when it showed none, or the run
            // before it as it was written; an earlier run chosen stays, and
            // the new one waits in its run picker.
            const bool following = recordedTraces_->showsLiveRun();
            recordedTraces_->setLiveRunId(run);
            if (!recordedTraces_->hasDatabase() || following)
                recordedTraces_->open(path, run);
        });
    QObject::connect(watchRecording_.get(), &WatchRecording::finished, recordedTraces_.get(),
        [this](const QString&) { recordedTraces_->setLiveRunId({}); });
    KDDockWidgets::QtQuick::Platform::instance()->setQmlEngine(&engine_);
    QObject::connect(&engine_, &QQmlApplicationEngine::warnings, &engine_, [this](const QList<QQmlError>& list) {
        warnings_ += unsigned(list.size());
        for (const auto& error : list)
            errors_.append(error.toString());
    });
    // After the warnings hook, so a problem loading Theme is counted too.
    applyThemePalette(engine_);
    // A conversion at start (a project from before the file, given on the
    // command line) asks nothing; the Log says what it did.
    QObject::connect(&project_, &ProjectState::converted, &engine_, [this](const QString& name, const QString& file) {
        log_.append(0, QCoreApplication::translate("App", "Project"),
                    QCoreApplication::translate("App", "Converted %1 to %2.").arg(name, QDir::toNativeSeparators(file)));
    });
    // Every project created or opened goes first in Recent, the one given at
    // start included.
    QObject::connect(&project_, &ProjectState::generationChanged, &engine_, [this] {
        recentGeneration_ = project_.generation();
        recentFile_ = project_.file();
        if (project_.active())
            recent_.add(project_.file());
    });
    if (!options_.project.isEmpty() && !project_.open(options_.project))
        errors_.append(project_.error());
    if (project_.active()) {
        options_.layoutFile = project_.filePath(QStringLiteral(".telemetry/layout.json"));
        options_.settingsFile = project_.filePath(QStringLiteral(".telemetry/ui.ini"));
        // A project restores data/layout, not connection credentials/settings.
        history_.setStorage({});
        zoom_.setStorage(options_.settingsFile);
        protocolTerms_.setStorage(options_.settingsFile);
        columns_.setStorage(options_.settingsFile);
    }
    projectPath_ = project_.rootPath();
    projectFiles_.setProjectRoot(projectPath_, project_.file());
    // No project: layouts and preferences stay in RAM. An explicit test/CLI
    // layout path keeps its defaults beside that path, never in a temp folder.
    const auto defaultsFile = options_.layoutFile.isEmpty() || project_.active() ? QString()
        : options_.layoutFile + QStringLiteral(".defaults");
    workspace_ = std::make_unique<WorkspaceState>(options_.layoutFile,
        defaultsFile, options_.settingsFile, project_.active());
    auto* context = engine_.rootContext();
    context->setContextProperty(QStringLiteral("connection"), &connection_);
    context->setContextProperty(QStringLiteral("connectionCloser"), &connectionCloser_);
    context->setContextProperty(QStringLiteral("device"), device_);
    context->setContextProperty(QStringLiteral("workspaceHistory"), &workspaceHistory_);
    context->setContextProperty(QStringLiteral("endpointSelection"), endpointSelection_.get());
    context->setContextProperty(QStringLiteral("watchRecording"), watchRecording_.get());
    context->setContextProperty(QStringLiteral("recordedTraces"), recordedTraces_.get());
    context->setContextProperty(QStringLiteral("projectRecordings"), projectRecordings_.get());
    context->setContextProperty(QStringLiteral("deviceFiles"), &files_);
    context->setContextProperty(QStringLiteral("fileTransfers"), &transfers_);
    context->setContextProperty(QStringLiteral("deviceModelCopy"), &deviceModelCopy_);
    // The Viewer reads the Telemetry formats (the descriptor, values.bin) with
    // their own views: values against the connected device's descriptor or one
    // downloaded into a device's folder, and read live through the connection.
    telemetry::ux::installTelemetryCodecs(openFiles_);
    // A file read for the Viewer leaves the device's bytes as read in its
    // device's folder (.device-bytes); each copy is compared against them.
    transfers_.setKeepDeviceBytes(true);
    openFiles_.setReferenceLookup(telemetry::ux::DeviceBytes::lookup());
    // The connection's own files are not edited in the Viewer: the firmware
    // makes the descriptor, the rename writes the identity, the rest belong
    // to the protocol (FL-1c, the designer's words). A copy saved elsewhere
    // is opened from disk and stays editable.
    openFiles_.setReadOnlyLookup([this](const QString& devicePath) -> QString {
        if (!connection_.protocolFile(devicePath))
            return {};
        const auto name = devicePath.mid(devicePath.lastIndexOf(QLatin1Char('/')) + 1);
        if (devicePath == QStringLiteral("/telemetry/descriptor.bin"))
            return QCoreApplication::translate("App", "Read-only: the device's firmware makes %1. To change its "
                                                      "bytes, save a copy outside the device's folder.").arg(name);
        if (devicePath == QStringLiteral("/telemetry/identity.bin"))
            return QCoreApplication::translate("App", "Read-only: %1 holds the device's name. Use Device \u203a "
                                                      "Rename the device\u2026").arg(name);
        return QCoreApplication::translate("App", "Read-only: %1 is one of the connection's own files.").arg(name);
    });
    telemetry::ux::connectTelemetryDevice(openFiles_, &connection_, &files_, [this] {
        return project_.active() ? QStringList{project_.deviceFilesRoot()} : QStringList{};
    });
    context->setContextProperty(QStringLiteral("openFiles"), &openFiles_);
    context->setContextProperty(QStringLiteral("eventLog"), &log_);
    context->setContextProperty(QStringLiteral("eventLogShown"), &logShown_);
    context->setContextProperty(QStringLiteral("sessionProblems"), &problems_);
    context->setContextProperty(QStringLiteral("project"), &project_);
    context->setContextProperty(QStringLiteral("recentProjects"), &recent_);
    context->setContextProperty(QStringLiteral("projectFiles"), &projectFiles_);
    context->setContextProperty(QStringLiteral("projectImport"), &projectImport_);
    context->setContextProperty(QStringLiteral("projectCopy"), &projectCopy_);
    context->setContextProperty(QStringLiteral("projectPlan"), &projectPlan_);
    projectPresentation_ = std::make_unique<ProjectPresentation>(&project_, device_, &openFiles_, &connection_);
    context->setContextProperty(QStringLiteral("projectPresentation"), projectPresentation_.get());
    QObject::connect(&project_, &ProjectState::stateChanged, &engine_, [this] {
        // A renamed file stays hidden from the tree under its new name, and
        // Recent follows it.
        projectFiles_.setProjectRoot(project_.rootPath(), project_.file());
        if (project_.active() && project_.generation() == recentGeneration_ && project_.file() != recentFile_) {
            recent_.replace(recentFile_, project_.file());
            recentFile_ = project_.file();
        }
        if (projectPath_ == project_.rootPath()) return;
        projectPath_ = project_.rootPath();
        // Without a project (Close project), the storage the program started with.
        const auto settings = project_.active() ? project_.filePath(QStringLiteral(".telemetry/ui.ini")) : noProjectSettings_;
        const auto layout = project_.active() ? project_.filePath(QStringLiteral(".telemetry/layout.json")) : noProjectLayout_;
        history_.setStorage(project_.active() ? QString() : noProjectSettings_);
        zoom_.setStorage(settings);
        protocolTerms_.setStorage(settings);
        columns_.setStorage(settings);
        (void)workspace_->setStorage(layout, settings, project_.active());
    });
    context->setContextProperty(QStringLiteral("connectionHistory"), &history_);
    context->setContextProperty(QStringLiteral("uiZoom"), &zoom_);
    context->setContextProperty(QStringLiteral("protocolTermsSetting"), &protocolTerms_);
    QList<QObject*> methods;
    for (const auto& method : methods_)
        methods.append(method.get());
    context->setContextProperty(QStringLiteral("connectionMethods"), QVariant::fromValue(methods));
    context->setContextProperty(QStringLiteral("startSelection"),
        options_.startMethod.isEmpty() ? QVariantMap()
                                       : QVariantMap{{QStringLiteral("method"), options_.startMethod},
                                                     {QStringLiteral("settings"), options_.startSettings}});
    context->setContextProperty(QStringLiteral("connectAtStart"), options_.connectAtStart);
    context->setContextProperty(QStringLiteral("workspaceState"), workspace_.get());
    context->setContextProperty(QStringLiteral("paletteFocus"), &paletteFocus_);
}

App::~App()
{
    // While the window still exists: ending the connection lets it release the
    // method that made it (the emulated device closes), as on Disconnect.
    connection_.disconnect();
}

bool App::load()
{
    if (!device_ || (!options_.project.isEmpty() && !project_.active()))
        return false;
    engine_.loadFromModule(QStringLiteral("TelemetryClient"), QStringLiteral("Main"));
    if (engine_.rootObjects().size() != 1)
        return false;
    if (auto* main = KDDockWidgets::DockRegistry::self()->mainWindowByName(QStringLiteral("telemetry-qt-client"))) {
        if (auto* area = qobject_cast<KDDockWidgets::QtQuick::View*>(
                KDDockWidgets::QtQuick::asQQuickItem(main->layout()->view())))
            dockingMinimum_ = std::make_unique<DockingMinimum>(window(), area);
    }
    // The lifecycle gate is needed even when no project was open at startup
    // and in tests which disable automatic non-project layout persistence.
    closeFilter_ = std::make_unique<LayoutCloseFilter>(options_.saveLayoutOnClose);
    root()->installEventFilter(closeFilter_.get());
    return true;
}

bool App::showStartProblem()
{
    if (options_.project.isEmpty() || project_.active() || project_.error().isEmpty() ||
        !engine_.rootObjects().isEmpty())
        return false;
    engine_.setInitialProperties({{QStringLiteral("message"), project_.error()}});
    engine_.loadFromModule(QStringLiteral("TelemetryClient"), QStringLiteral("StartProblem"));
    return engine_.rootObjects().size() == 1;
}

ConnectionMethod* App::method(const QString& id) const
{
    for (const auto& method : methods_)
        if (method->id() == id)
            return method.get();
    return nullptr;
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
