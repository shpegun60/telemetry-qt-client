// Real TCP + client TelemetryDark Details geometry and explicit Service input. MIT.
#include "NativeWarnings.hpp"
#include "DemoDevice.hpp"
#include "Device.hpp"
#include "DeviceServer.hpp"
#include <Telemetry/UX/QtConnectionBinding.hpp>
#include <Telemetry/UX/DynamicModels.hpp>
#include <integration/qt/ConnectionSession.hpp>
#include <QDir>
#include <QElapsedTimer>
#include <QEvent>
#include <QFont>
#include <QGuiApplication>
#include <QImage>
#include <QItemSelectionModel>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFile>
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlExpression>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QtTest/QTest>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <stdexcept>

namespace ux = telemetry::ux;
namespace host = telemetry::integration::qt;

// Calls a function at each emission of a signal named at run time: the
// TableView's layoutChanged(), whose class is private to Qt Quick.
class SignalHook final : public QObject {
    Q_OBJECT
public:
    SignalHook(QObject* sender, const char* signature, std::function<void()> call) : call_(std::move(call))
    {
        const auto at = sender ? sender->metaObject()->indexOfSignal(QMetaObject::normalizedSignature(signature)) : -1;
        connected_ = at >= 0 && QObject::connect(sender, sender->metaObject()->method(at), this,
                                                 metaObject()->method(metaObject()->indexOfSlot("fire()")));
    }
    bool connected() const { return connected_; }
public Q_SLOTS:
    void fire() { call_(); }
private:
    std::function<void()> call_;
    bool connected_ = false;
};

namespace {
unsigned checkCount = 0;
QJsonArray observations;
void check(bool value, const char* explanation)
{
    ++checkCount;
    std::printf("Details %s %u: %s\n", value ? "PASS" : "FAIL", checkCount, explanation);
    std::fflush(stdout);
    if (!value) throw std::runtime_error(explanation);
}
#define CHECK(condition, explanation) check(bool(condition), explanation)
bool await(const std::function<bool()>& predicate, int timeout = 10000)
{
    QElapsedTimer clock; clock.start();
    do {
        QCoreApplication::processEvents();
        if (predicate()) return true;
        QTest::qWait(2);
    } while (clock.elapsed() < timeout);
    return predicate();
}
QVariant script(QObject* object, const QString& source)
{
    QQmlExpression expression(qmlContext(object), object, source);
    const auto result = expression.evaluate();
    CHECK(!expression.hasError(), "Geometry command executes without a QML error");
    return result;
}
QQuickItem* item(QQuickItem* parent, const QString& name, const QString& rowName = {}, bool visibleOnly = true)
{
    if (!parent || (visibleOnly && !parent->isVisible())) return nullptr;
    if (parent->objectName() == name && (rowName.isEmpty() || parent->property("name").toString() == rowName))
        return parent;
    for (auto* child : parent->childItems())
        if (auto* found = item(child, name, rowName, visibleOnly)) return found;
    return nullptr;
}
QModelIndex endpoint(QAbstractItemModel* model, const QString& name, const QModelIndex& parent = {})
{
    for (int row = 0; row < model->rowCount(parent); ++row) {
        const auto index = model->index(row, 0, parent);
        if (index.data(ux::EndpointModel::IsEndpointRole).toBool() &&
            index.data(ux::EndpointModel::NameRole).toString() == name) return index;
        if (const auto found = endpoint(model, name, index); found.isValid()) return found;
    }
    return {};
}
QModelIndex member(QAbstractItemModel* model, const QString& name)
{
    const auto root = model->index(0, 0);
    if (model->canFetchMore(root)) model->fetchMore(root);
    for (int row = 0; row < model->rowCount(root); ++row) {
        const auto index = model->index(row, 0, root);
        if (index.data(ux::ValueModel::NameRole).toString() == name) return index;
    }
    return {};
}
void expand(QQuickItem* tree)
{
    CHECK(tree, "A real TreeView exists");
    script(tree, QStringLiteral("expand(0); forceLayout()"));
    QTest::qWait(20);
    script(tree, QStringLiteral("expandRecursively(); forceLayout()"));
    QTest::qWait(60);
}
QJsonObject metrics(QQuickItem* control)
{
    if (!control) return {};
    const auto rect = control->mapRectToScene(QRectF(QPointF{}, control->size()));
    return {{"name", control->objectName()}, {"width", control->width()}, {"height", control->height()},
            {"implicitWidth", control->implicitWidth()}, {"implicitHeight", control->implicitHeight()},
            {"contentWidth", control->property("contentWidth").toDouble()},
            {"contentX", control->property("contentX").toDouble()},
            {"contentHeight", control->property("contentHeight").toDouble()},
            {"sceneX", rect.x()}, {"sceneY", rect.y()}, {"sceneWidth", rect.width()}, {"sceneHeight", rect.height()}};
}
void rowGeometry(QQuickItem* tree, const QString& rowName, bool editable,
                 const QString& delegateName = QStringLiteral("valueRow"))
{
    const QPointer<QQuickItem> row = item(tree, delegateName, rowName);
    CHECK(row, "Expanded typed row is materialized");
    const auto content = row->property("contentItem").value<QQuickItem*>();
    observations.append(QJsonObject{{"tree", metrics(tree)}, {"section", metrics(tree->parentItem())},
                                    {"row", metrics(row)}, {"content", metrics(content)}});
    std::printf("Details row %s: viewport %.1fx%.1f contentHeight %.1f row %.1f implicit %.1f content %.1f\n",
        qPrintable(rowName), tree->width(), tree->height(), tree->property("contentHeight").toDouble(),
        row->height(), row->implicitHeight(), content ? content->height() : -1.0);
    CHECK(row->height() + .75 >= row->implicitHeight(), "Allocated row honors its intrinsic height");
    CHECK(content && content->height() > 0 && content->height() + .75 >= content->implicitHeight(),
          "Delegate content has its full intrinsic height");
    const auto contentRect = content->mapRectToItem(row, QRectF(QPointF{}, content->size()));
    CHECK(contentRect.top() >= -.75 && contentRect.bottom() <= row->height() + .75,
          "Name/type/value content stays vertically inside its row");
    // In a narrow panel Type gives way (DE-2), and the name stands whole.
    const auto typeCell = item(row, QStringLiteral("detailCellType"));
    const auto nameCell = item(row, QStringLiteral("detailCellName"));
    if (tree->width() < 400)
        CHECK((!typeCell || !typeCell->isVisible()) && nameCell && !nameCell->property("truncated").toBool(),
              "A narrow typed row gives up its Type column for the whole name");
    else
        CHECK(typeCell && typeCell->isVisible() && !typeCell->property("text").toString().isEmpty(),
              "The actual typed row exposes a nonempty Type column");
    if (editable) {
        // The cell is the editor (BA-4): a value that opens in place.
        const QPointer<QQuickItem> cell = item(row, QStringLiteral("valueCell"));
        CHECK(cell && cell->property("canOpen").toBool(), "Actual typed scalar cell can be opened in the row");
        const QPointer<QQuickItem> input = item(row, QStringLiteral("valueText"));
        CHECK(input, "The cell shows its value until it is opened");
        observations.append(QJsonObject{{"editor", metrics(input)}});
        const auto inputRect = input->mapRectToItem(row, QRectF(QPointF{}, input->size()));
        CHECK(inputRect.top() >= -.75 && inputRect.bottom() <= row->height() + .75,
              "The cell is not clipped by its parent delegate");
    }
}
void save(QQuickWindow& window, const QString& directory, const QString& name)
{
    if (directory.isEmpty()) return;
    CHECK(QDir().mkpath(directory), "Screenshot directory exists");
    CHECK(window.grabWindow().save(QDir(directory).filePath(name)), "Actual client-style screenshot is saved");
}
// Opens a row's cell with a click on its value (BA-4), then types into it.
void type(QQuickWindow& window, QQuickItem* row, const char* text)
{
    const auto shown = item(row, QStringLiteral("valueText"));
    CHECK(shown && shown->isEnabled(), "Editable scalar cell is present");
    const auto point = shown->mapToScene(QPointF(shown->width() / 2, shown->height() / 2));
    CHECK(QRectF(QPointF{}, window.size()).contains(point), "Actual cell lies in the visible viewport");
    QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, point.toPoint());
    const auto input = item(row, QStringLiteral("scalarEditor"));
    CHECK(input && await([&] { return input->hasActiveFocus(); }), "A click opens the cell's editor");
    QTest::keyClick(&window, Qt::Key_A, Qt::ControlModifier);
    for (const auto* letter = text; *letter; ++letter) QTest::keyClick(&window, *letter);
    QTest::qWait(40);
    std::printf("Details input %s: text=%s activeFocus=%d invalid=%d focusObject=%s\n", text,
        qPrintable(input->property("text").toString()), input->hasActiveFocus(),
        item(row, QStringLiteral("valueCell"))->property("invalid").toBool(),
        window.activeFocusItem() ? qPrintable(window.activeFocusItem()->objectName()) : "(none)");
}
// The visible rows of one table of Details, top down, by name.
QStringList rowNames(QQuickItem* scope, const QString& delegateName)
{
    QList<QQuickItem*> rows;
    std::function<void(QQuickItem*)> collect = [&](QQuickItem* at) {
        if (!at || !at->isVisible()) return;
        if (at->objectName() == delegateName && at->width() > 0) rows.append(at);
        for (auto* child : at->childItems()) collect(child);
    };
    collect(scope);
    std::sort(rows.begin(), rows.end(), [](QQuickItem* a, QQuickItem* b) {
        return a->mapToScene(QPointF{}).y() < b->mapToScene(QPointF{}).y();
    });
    QStringList names;
    for (auto* row : rows) names << row->property("cellName").toString();
    return names;
}
// The top rows are the members: Details shows no root row (BA-4·0b).
void keyboardRows(QQuickWindow& window, QQuickItem* tree, QAbstractItemModel* model,
                  const QString& firstName, const QString& delegateName)
{
    const auto first = item(tree, delegateName, firstName);
    const auto name = item(first, QStringLiteral("detailCellName"));
    CHECK(name && name->isVisible(), "The first member's name is available for native keyboard navigation");
    const auto selection = tree->property("selectionModel").value<QItemSelectionModel*>();
    CHECK(selection && selection->model() == model, "TreeView has a real selection model for its public value model");
    const auto root = model->index(0, 0);
    QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier,
        name->mapToScene(QPointF(name->width()/2, name->height()/2)).toPoint());
    tree->forceActiveFocus(Qt::TabFocusReason);
    CHECK(await([&] { return tree->hasActiveFocus() && tree->property("currentRow").toInt() == 0 &&
        selection->currentIndex() == model->index(0, 0, root); }), "Native click focuses the first member and its current index");
    QTest::keyClick(&window, Qt::Key_Down);
    CHECK(await([&] { return tree->property("currentRow").toInt() == 1 &&
        selection->currentIndex() == model->index(1, 0, root); }),
        "Down reaches the next member rather than an unrelated control");
    QTest::keyClick(&window, Qt::Key_Up);
    CHECK(await([&] { return tree->property("currentRow").toInt() == 0 &&
        selection->currentIndex() == model->index(0, 0, root); }), "Up returns to the first member");
}
} // namespace

int main(int argc, char** argv)
{
    // The emulated device serves Rich unless told otherwise; these checks
    // count Basic's tree, so every device this process makes serves Basic.
    demo::setDefaultProfile(emulator::Profile::Basic);
    QGuiApplication application(argc, argv);
    auto font = application.font(); font.setPointSizeF(10); application.setFont(font);
    telemetry_client::checks::NativeWarnings warnings;
    QQuickStyle::setStyle(QStringLiteral("TelemetryDark"));
    QQuickStyle::setFallbackStyle(QStringLiteral("Basic"));
    const QString output = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QString{};
    bool passed = false;
    try {
        {
            demo::DemoDevice peer;
            demo::DemoDevice::Options options; options.paused = true;
            CHECK(peer.start(options), "Independent actual localhost device starts");
            host::ConnectionSession connection;
            ux::QtConnectionBinding binding{&connection};
            auto* provider = binding.createProvider();
            binding.setMutationsAllowed(true);
            CHECK(connection.connectTcpReference(QStringLiteral("127.0.0.1"), peer.port()), "One SDK Session connects");
            CHECK(await([&] { return connection.ready() && provider->connected() && !connection.busy() &&
                connection.identityState() != host::ConnectionSession::IdentityState::Reading; }),
                "Actual Descriptor/admission completes before geometry inspection");
            provider->setAllowMutations(true);
            CHECK(provider->allowMutations(), "Changes are enabled explicitly for the admitted Session");
            auto engine = std::make_unique<QQmlApplicationEngine>(); engine->addImportPath(QStringLiteral("qrc:/"));
            engine->setInitialProperties({{"deviceProvider", QVariant::fromValue(provider)}});
            engine->load(QUrl(QStringLiteral("qrc:/DetailsWindowFixture.qml")));
            CHECK(!engine->rootObjects().isEmpty(), "Actual EndpointPanel loads with client TelemetryDark controls");
            auto* window = qobject_cast<QQuickWindow*>(engine->rootObjects().first());
            CHECK(window && await([&] { return window->isExposed(); }), "Real Quick window is exposed");
            auto* panel = item(window->contentItem(), QStringLiteral("detailsPanel")); CHECK(panel, "Details panel exists");
            const auto metadataRequests = peer.requests();
            CHECK(provider->selection().isEmpty(), "Fresh Details has no selected endpoint");
            for (const int width : {600, 480, 320}) {
                window->resize(width, 380);
                CHECK(await([&] {
                    const auto empty = item(panel, QStringLiteral("emptyEndpointLabel"));
                    return empty && empty->height() + .75 >= empty->implicitHeight();
                }), "Unselected Details says so in one wrapped sentence");
                const auto empty = item(panel, QStringLiteral("emptyEndpointLabel"));
                const auto emptyRect = empty->mapRectToItem(panel, QRectF(QPointF{}, empty->size()));
                // Where the title would be, on the panel's left line (Details layout §6).
                CHECK(QRectF(QPointF{}, panel->size()).adjusted(-.75, -.75, .75, .75).contains(emptyRect) &&
                      emptyRect.top() <= 20 && emptyRect.left() <= 12,
                      "The initial selection message stands at the top left and fully inside Details");
                CHECK(!item(panel, QStringLiteral("valueTableHeader")) &&
                      !item(panel, QStringLiteral("emptyValueLabel")),
                      "Unselected Details shows neither empty table headings nor a collapsed table message");
                CHECK(peer.requests() == metadataRequests && peer.commands() == 0 && peer.services() == 0 && peer.writes() == 0,
                      "Empty Details layout performs no device operation");
                observations.append(QJsonObject{{"width", width}, {"emptyDetails", metrics(empty)}});
                save(*window, output, QStringLiteral("details-empty-%1.png").arg(width));
            }
            CHECK(window->setProperty("page", QStringLiteral("tree")), "Actual Device tree page can be shown");
            auto* treePanel = item(window->contentItem(), QStringLiteral("deviceTreePanel"));
            CHECK(treePanel && !treePanel->property("previewValues").toBool(),
                  "Client-style Device table starts with metadata-only previews disabled");
            for (const int width : {900, 600, 320}) {
                window->resize(width, 480); QTest::qWait(70);
                auto* endpointTree = item(treePanel, QStringLiteral("endpointTree"));
                CHECK(endpointTree, "Client-style Device TreeView exists");
                script(endpointTree, QStringLiteral("expandRecursively(0, 2); forceLayout()")); QTest::qWait(50);
                CHECK(item(treePanel, QStringLiteral("endpointColumnHeaders")), "Device table has explicit column headers");
                CHECK(item(treePanel, QStringLiteral("endpointColumnHeader_0")) &&
                          item(treePanel, QStringLiteral("endpointColumnHeader_2")),
                      "Name and Type are titled at every width");
                const auto valueTitle = item(treePanel, QStringLiteral("endpointColumnHeader_1"), {}, false);
                CHECK(valueTitle && !valueTitle->isVisible(),
                      "With previews off the table has no Value column to promise values");
                CHECK(!item(treePanel, QStringLiteral("endpointColumnHeader_4"), {}, false),
                      "Device table keeps four columns without an age column");
                const auto voltage = item(endpointTree, QStringLiteral("endpointRow"), QStringLiteral("Voltage"));
                CHECK(voltage && !voltage->property("twoLines").toBool(),
                      "Scalar Field uses a single aligned table row rather than stacked metadata");
                const auto typeCell = item(voltage, QStringLiteral("endpointRowType"));
                const auto valueCell = item(voltage, QStringLiteral("endpointRowValue"), {}, false);
                // The Type cell is a TypeLabel (UX part B): its text is styled
                // (a type name's scope muted), typeText the type as written.
                CHECK(typeCell && typeCell->property("typeText").toString() == QStringLiteral("f32"),
                      "Client-style Device table retains the exact Field type before reading");
                CHECK(valueCell && !valueCell->isVisible() && valueCell->property("text").toString().isEmpty(),
                      "Metadata-only Device table does not fabricate a current value");
                // Access gives way first when the names run short.
                const auto accessCell = item(voltage, QStringLiteral("endpointRowAccess"), {}, false);
                CHECK(accessCell && accessCell->property("text").toString() == QStringLiteral("r-"),
                      "Device Field access uses its actual readable/writeable flags");
                CHECK(endpointTree->property("contentWidth").toDouble() <= endpointTree->width() + 0.5,
                      "The Device table never scrolls sideways");
                CHECK(peer.requests() == metadataRequests && peer.commands() == 0 && peer.services() == 0,
                      "Device metadata layout and expansion perform no operation");
                save(*window, output, QStringLiteral("tree-metadata-%1.png").arg(width));
            }
            window->resize(600, 480); QTest::qWait(70);
            CHECK(treePanel->setProperty("previewValues", true), "Visible Device preview can be enabled explicitly");
            CHECK(await([&] {
                const auto voltage = item(treePanel, QStringLiteral("endpointRow"), QStringLiteral("Voltage"));
                return voltage && voltage->property("previewValue").toString() == QStringLiteral("230");
            }), "Real background FieldRead supplies the visible Voltage value");
            for (const int width : {900, 600, 320}) {
                window->resize(width, 480); QTest::qWait(70);
                auto* endpointTree = item(treePanel, QStringLiteral("endpointTree"));
                const auto voltage = item(endpointTree, QStringLiteral("endpointRow"), QStringLiteral("Voltage"));
                // With the unit the device declares for it (VL-1), in its own
                // slot right of the digits since VL-3c (U1).
                const auto unitCell = voltage ? item(voltage, QStringLiteral("endpointRowUnit"), {}, false) : nullptr;
                CHECK(voltage && voltage->property("shownValue").toString() == QStringLiteral("230") && unitCell &&
                          unitCell->isVisible() && unitCell->property("text").toString() == QStringLiteral("V"),
                      "Actual cached Field value is retained across Device table widths, its unit in the unit slot");
                CHECK(peer.commands() == 0 && peer.services() == 0, "Device previews never execute Command or Service");
                // Columns give way instead of scrolling: Access first, then Type.
                CHECK(endpointTree->property("contentWidth").toDouble() <= endpointTree->width() + 0.5 &&
                          !item(treePanel, QStringLiteral("endpointHorizontalScroll"), {}, false),
                      "The Device table with values never scrolls sideways");
                observations.append(QJsonObject{{"width", width}, {"deviceTree", metrics(endpointTree)}});
                save(*window, output, QStringLiteral("tree-table-%1.png").arg(width));
            }
            CHECK(treePanel->setProperty("previewValues", false), "Background Device previews can be stopped");
            CHECK(window->setProperty("page", QStringLiteral("details")), "Details returns after the Device tree is hidden");
            CHECK(await([&] { return !connection.busy(); }), "Any accepted preview has drained before foreground Details");
            auto requests = peer.requests();
            // A picked Field is read once by itself, with changes off too
            // (DE-1): a read changes nothing.
            provider->setAllowMutations(false);
            QSignalSpy picked(provider, &ux::DynamicConfiguratorProvider::readFinished);
            const auto config = endpoint(provider->endpoints(), QStringLiteral("Config"));
            CHECK(config.isValid() && provider->selectEndpoint(config), "Field selection is accepted");
            CHECK(await([&] { return picked.size() == 1 && !provider->busy(); }) && picked.first().first().toBool() &&
                      peer.requests() == requests + 1,
                  "A picked Field is read once by itself with changes off");
            requests = peer.requests();
            for (const int width : {600, 480, 320}) {
                window->resize(width, 380); QTest::qWait(70);
                auto* tree = item(panel, QStringLiteral("valueTree")); expand(tree);
                std::printf("Details picked: width=%d rows=%d values=%d definitions=%d rootValid=%d children=%d canFetch=%d type=%s\n",
                    width, tree->property("rows").toInt(), provider->values()->rowCount(),
                    provider->definitions()->rowCount(), provider->definitionRootIndex().isValid(),
                    provider->definitions()->rowCount(provider->definitions()->index(0, 0, provider->definitionRootIndex())),
                    provider->definitions()->canFetchMore(provider->definitions()->index(0, 0, provider->definitionRootIndex())),
                    qPrintable(provider->selectionInfo().value(QStringLiteral("typeText")).toString()));
                std::fflush(stdout);
                CHECK(tree->property("rows").toInt() > 1 && provider->values()->rowCount() == 1,
                      "The picked Field shows its members' values, expanded");
                CHECK(item(panel, QStringLiteral("valueTableHeader")) &&
                      item(panel, QStringLiteral("endpointStatusLine")) &&
                      item(panel, QStringLiteral("endpointStatusLine"))->property("text").toString().startsWith(QStringLiteral("Read")),
                      "The table of values has its header, and its status line says it was read");
                CHECK(!item(panel, QStringLiteral("endpointHelp"), {}, false) && !item(panel, QStringLiteral("endpointNote")),
                      "No lone help button and no permanent prose block: the help is in the rows' tooltips");
                CHECK(!item(panel, QStringLiteral("editButton"), {}, false),
                      "No Edit button: a Field's cells are its editor once it is read");
                CHECK(tree->property("contentWidth").toDouble() <= tree->width() + .75,
                      "The table never scrolls sideways: its columns narrow instead (family spec A3)");
                CHECK(peer.requests() == requests && peer.services() == 0 && peer.writes() == 0,
                      "Expansion and resizing send no device operation");
                save(*window, output, QStringLiteral("details-picked-%1.png").arg(width));
            }
            {
                // The owner saw device.Config's members twice around the first
                // press of Read (the switch from its definition to its values)
                // and once after the second: each press shows the root and its
                // three members, once each.
                window->resize(600, 380); QTest::qWait(70);
                const QStringList once{QStringLiteral("Config"), QStringLiteral("Gain"), QStringLiteral("Enabled"),
                                       QStringLiteral("SamplePeriodMs")};
                CHECK(await([&] { return rowNames(panel, QStringLiteral("valueRow")) == once; }),
                      "Before a press of Read the Field shows its root and three members once each");
                QSignalSpy reads(provider, &ux::DynamicConfiguratorProvider::readFinished);
                // Also where the computer is set to show no animation, as a server is: nothing flashes there.
                panel->setProperty("reducedMotion", false);
                const auto flashes = panel->property("statusFlashes").toInt();
                // DT-2: one frame of the second read drew the root twice
                // ("Config, Config, Gain, Enabled, SamplePeriodMs"), in about
                // one run of three: a reset of the values makes the table
                // delete its old rows a turn later, and a frame drawn before
                // then showed them beside the new root. Every read after the
                // first is such a second read. Whether a frame falls in that
                // turn is chance (one read in 40, or none), so the table's
                // own layouts are watched as well: right after a reset's
                // layout the old rows are always still there, and every
                // second read showed its rows twice at its layout.
                constexpr int presses = 40;
                int wrongReads = 0, doubledReads = 0;
                auto* valueTable = item(panel, QStringLiteral("valueTree"), {}, false);
                CHECK(valueTable, "The table of values exists");
                for (int press = 1; press <= presses; ++press) {
                    auto* readButton = item(panel, QStringLiteral("refreshButton"));
                    CHECK(readButton && readButton->isEnabled(), "Read is offered for the struct Field");
                    QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                        readButton->mapToScene(QPointF(readButton->width()/2, readButton->height()/2)).toPoint());
                    if (provider->busy())
                        CHECK(readButton->property("text").toString() == QStringLiteral("Reading\u2026") && !readButton->isEnabled(),
                              "While the read is in flight its button says so and takes no second press");
                    // Every frame drawn from the press until 300 ms after the
                    // read (120 ms from the third; read after polish, before
                    // the scene is synced): the definition or the values, the
                    // root and its three members each time - never the root
                    // alone (it showed closed for 87 ms until the fold restore
                    // laid the table out at once) and never a row twice.
                    QElapsedTimer pressed; pressed.start();
                    qint64 finishedAt = -1;
                    int frames = 0, wrongFrames = 0;
                    QString last;
                    const auto frame = QObject::connect(window, &QQuickWindow::afterAnimating, window, [&] {
                        ++frames;
                        const auto values = rowNames(panel, QStringLiteral("valueRow"));
                        const auto definition = rowNames(panel, QStringLiteral("endpointRow"));
                        if (!(values == once && definition.isEmpty()) && !(definition == once && values.isEmpty()))
                            ++wrongFrames;
                        const auto seen = values.join(QStringLiteral(", ")) + QStringLiteral(" | definition: ") + definition.join(QStringLiteral(", "));
                        if (seen != last)
                            std::printf("Details read %d frame %d at %lld ms: %s\n", press, frames, pressed.elapsed(), qPrintable(seen));
                        last = seen;
                    });
                    // Every layout of the table: no row drawn twice.
                    int layouts = 0, doubledLayouts = 0;
                    SignalHook layout(valueTable, "layoutChanged()", [&] {
                        ++layouts;
                        auto values = rowNames(panel, QStringLiteral("valueRow"));
                        const auto count = values.size();
                        values.removeDuplicates();
                        if (values.size() != count && ++doubledLayouts == 1)
                            std::printf("Details read %d layout %d: %s\n", press, layouts,
                                        qPrintable(rowNames(panel, QStringLiteral("valueRow")).join(QStringLiteral(", "))));
                    });
                    CHECK(layout.connected(), "The table's layouts are watched");
                    const int settle = press <= 2 ? 300 : 120;
                    while (pressed.elapsed() < 5000 && (finishedAt < 0 || pressed.elapsed() < finishedAt + settle)) {
                        if (finishedAt < 0 && reads.size() == press && !provider->busy()) finishedAt = pressed.elapsed();
                        QTest::qWait(5);
                    }
                    QObject::disconnect(frame);
                    CHECK(finishedAt >= 0, "The read completes");
                    CHECK(frames > 0, "Frames are drawn while the read runs");
                    if (wrongFrames > 0) {
                        ++wrongReads;
                        std::printf("Details read %d: %d of %d frames wrong\n", press, wrongFrames, frames);
                    }
                    if (doubledLayouts > 0)
                        ++doubledReads;
                    for (int look = 0; look < (press <= 2 ? 6 : 1); ++look) {
                        QTest::qWait(40);
                        const auto shown = rowNames(panel, QStringLiteral("valueRow"));
                        if (press <= 2)
                            std::printf("Details read %d look %d: %s\n", press, look, qPrintable(shown.join(QStringLiteral(", "))));
                        CHECK(shown == once, "Each Read shows the root and its three members once each");
                    }
                    CHECK(rowNames(panel, QStringLiteral("endpointRow")).isEmpty(), "The values replace the definition");
                    CHECK(item(panel, QStringLiteral("endpointStatusLine"))->property("text").toString()
                              .startsWith(QStringLiteral("Read ")), "The status line says when it was read");
                }
                std::printf("Details reads with a wrong frame: %d, with a row twice in a layout: %d, of %d\n",
                            wrongReads, doubledReads, presses);
                CHECK(doubledReads == 0, "No layout of the table in 40 reads draws a row twice");
                CHECK(wrongReads == 0,
                      "Every frame of 40 reads, from each press to its values, shows the root and its three members once each");
                CHECK(panel->property("statusFlashes").toInt() == flashes + presses,
                      "Each finished Read flashes the status line's time once");
                save(*window, output, QStringLiteral("details-read-600.png"));
                requests = peer.requests();
            }
            const auto current = endpoint(provider->endpoints(), QStringLiteral("Current"));
            QSignalSpy opened(provider, &ux::DynamicConfiguratorProvider::readFinished);
            CHECK(current.isValid() && provider->selectEndpoint(current), "A read-only scalar Field opens");
            const auto currentInfo = provider->selectionInfo();
            CHECK(currentInfo.value(QStringLiteral("typeText")).toString() == QStringLiteral("f32") &&
                  currentInfo.value(QStringLiteral("readable")).toBool() &&
                  !currentInfo.value(QStringLiteral("writable")).toBool(),
                  "Current exposes its actual f32 and read-only metadata at once");
            CHECK(await([&] { return opened.size() == 1 && !provider->busy(); }) && opened.first().first().toBool() &&
                      peer.requests() == requests + 1 && peer.writes() == 0,
                  "Opening a read-only scalar reads it once by itself and writes nothing");
            requests = peer.requests();
            for (const int width : {600, 320}) {
                window->resize(width, 380); QTest::qWait(70);
                const auto shown = item(panel, QStringLiteral("valueTree")); expand(shown);
                CHECK(shown->property("rows").toInt() == 1 && provider->values()->rowCount() == 1,
                      "A scalar presents one row");
                CHECK(!item(panel, QStringLiteral("editButton")),
                      "A known read-only Field hides the inapplicable Edit action");
                CHECK(peer.requests() == requests && peer.writes() == 0,
                      "Laying out a read-only scalar performs no device operation");
                save(*window, output, QStringLiteral("current-opened-%1.png").arg(width));
            }
            QSignalSpy read(provider, &ux::DynamicConfiguratorProvider::readFinished);
            const auto refresh = item(panel, QStringLiteral("refreshButton"));
            CHECK(refresh && refresh->isEnabled() && refresh->property("text").toString() == QStringLiteral("Read"),
                  "A read-only Field exposes an explicit Read action");
            const auto readPoint = refresh->mapToScene(QPointF(refresh->width()/2, refresh->height()/2));
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, readPoint.toPoint());
            CHECK(await([&] { return read.size() == 1 && !provider->busy(); }) &&
                  read.first().first().toBool() && peer.requests() == requests + 1,
                  "One explicit Refresh publishes exactly one actual FieldRead");
            const auto currentValue = provider->values()->index(0, 0);
            CHECK(currentValue.data(ux::ValueModel::ValueRole).toString() == QStringLiteral("2") &&
                  !currentValue.data(ux::ValueModel::EditableRole).toBool(),
                  "Actual Current reading is 2 and remains read-only");
            requests = peer.requests();
            for (const int width : {600, 320}) {
                window->resize(width, 380); QTest::qWait(70);
                const auto value = item(panel, QStringLiteral("valueTree")); expand(value);
                CHECK(value->property("rows").toInt() == 1 && !item(panel, QStringLiteral("scalarEditor")),
                      "Read-only scalar uses a normal value row without a writable input");
                const auto refreshAction = item(panel, QStringLiteral("refreshButton"));
                CHECK(!item(panel, QStringLiteral("editButton")) && refreshAction &&
                      refreshAction->property("text").toString() == QStringLiteral("Read"),
                      "After reading, the read-only Field offers Read without an Edit action");
                CHECK(peer.requests() == requests && read.size() == 1 && peer.writes() == 0,
                      "Resizing the owned scalar value neither rereads nor writes it");
                save(*window, output, QStringLiteral("current-read-%1.png").arg(width));
            }
            provider->setAllowMutations(true);
            CHECK(provider->allowMutations(), "Changes are allowed again for the request input");
            const auto service = endpoint(provider->endpoints(), QStringLiteral("Scale"));
            CHECK(service.isValid() && provider->selectEndpoint(service), "Actual Service request opens without a call");
            const auto requestRoot = provider->values()->index(0, 0);
            if (provider->values()->canFetchMore(requestRoot)) provider->values()->fetchMore(requestRoot);
            CHECK(provider->values()->rowCount(requestRoot) == 2, "Actual Scale request has exactly two scalar members");
            for (const int width : {600, 480, 320}) {
                window->resize(width, 380); QTest::qWait(70);
                auto* tree = item(panel, QStringLiteral("valueTree")); expand(tree);
                CHECK(tree->property("rows").toInt() == 2, "Both input rows show, with no Request root row");
                CHECK(!item(tree, QStringLiteral("valueRow"), QStringLiteral("Request")), "No root row above the request's members");
                rowGeometry(tree, QStringLiteral("value"), true);
                rowGeometry(tree, QStringLiteral("factor"), true);
                CHECK(tree->height() + .75 >= tree->property("contentHeight").toDouble(),
                      "Three request rows have a positive full-height viewport at 380 px");
                CHECK(!item(panel, QStringLiteral("applyButton")) && !item(panel, QStringLiteral("cancelEditButton")),
                      "Field Apply/Cancel actions are absent for Service input");
                // Before a call the Response shows its whole structure, "–"
                // for its value (Details layout §6).
                auto* uncalled = item(panel, QStringLiteral("responseTree"));
                const auto result = item(uncalled, QStringLiteral("responseRow"), QStringLiteral("result"));
                CHECK(!item(panel, QStringLiteral("emptyResponseLabel"), {}, false) && uncalled &&
                      uncalled->property("rows").toInt() == 1 && result &&
                      result->property("cellValue").toString() == QString(QChar(0x2013)),
                      "An uncalled Service shows its response's structure with a dash for the value");
                CHECK(peer.requests() == requests && peer.services() == 0,
                      "Opening/resizing request controls does not execute Service");
                observations.append(QJsonObject{{"width", width}, {"request", metrics(tree)},
                    {"response", metrics(item(panel, QStringLiteral("responseTree"), {}, false))}});
                save(*window, output, QStringLiteral("service-request-%1.png").arg(width));
            }
            window->resize(600, 380); QTest::qWait(60);
            auto* tree = item(panel, QStringLiteral("valueTree"));
            keyboardRows(*window, tree, provider->values(), QStringLiteral("value"), QStringLiteral("valueRow"));
            CHECK(peer.requests() == requests && peer.services() == 0,
                  "Native request navigation and expansion perform no device operation");
            type(*window, item(tree, QStringLiteral("valueRow"), QStringLiteral("value")), "2");
            tree = item(panel, QStringLiteral("valueTree"));
            type(*window, item(tree, QStringLiteral("valueRow"), QStringLiteral("factor")), "3");
            std::printf("Details prepared arguments: value=%s factor=%s\n",
                qPrintable(member(provider->values(), QStringLiteral("value")).data(ux::ValueModel::EditorTextRole).toString()),
                qPrintable(member(provider->values(), QStringLiteral("factor")).data(ux::ValueModel::EditorTextRole).toString()));
            std::fflush(stdout);
            CHECK(member(provider->values(), QStringLiteral("value")).data(ux::ValueModel::EditorTextRole) == "2" &&
                  member(provider->values(), QStringLiteral("factor")).data(ux::ValueModel::EditorTextRole) == "3",
                  "Native text input prepares the exact Service arguments");
            QSignalSpy finished(provider, &ux::DynamicConfiguratorProvider::serviceFinished);
            auto* call = item(panel, QStringLiteral("callServiceButton"));
            CHECK(call && call->isEnabled(), "Explicit Call is enabled for valid prepared arguments");
            const auto callPoint = call->mapToScene(QPointF(call->width()/2, call->height()/2));
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, callPoint.toPoint());
            CHECK(await([&] { return finished.count() == 1 && !provider->busy(); }) && peer.services() == 1,
                  "One explicit native click performs one actual Service call");
            CHECK(member(provider->responses(), QStringLiteral("result")).data(ux::ValueModel::ValueRole) == "6",
                  "Owned actual Service response contains result 6");
            for (const int width : {600, 480, 320}) {
                window->resize(width, 380); QTest::qWait(70);
                auto* response = item(panel, QStringLiteral("responseTree")); expand(response);
                CHECK(response->height() > 0 && response->property("rows").toInt() == 1 &&
                      response->height() + .75 >= response->property("contentHeight").toDouble(),
                      "Response root and result both fit their full-height viewport");
                const auto request = item(panel, QStringLiteral("valueTree"));
                CHECK(request && request->height() + .75 >= request->property("contentHeight").toDouble(),
                      "Both prepared input rows remain fully allocated after a response is owned");
                CHECK(!item(response, QStringLiteral("responseRow"), QStringLiteral("Response")), "No root row above the response's members");
                rowGeometry(response, QStringLiteral("result"), false, QStringLiteral("responseRow"));
                observations.append(QJsonObject{{"width", width}, {"responseAfterCall", metrics(response)}});
                CHECK(finished.count() == 1 && peer.services() == 1, "Presentation changes never replay the Service");
                save(*window, output, QStringLiteral("service-response-%1.png").arg(width));
            }
            const auto command = endpoint(provider->endpoints(), QStringLiteral("SetEnabled"));
            CHECK(command.isValid() && provider->selectEndpoint(command),
                  "A real bool Command request opens without execution");
            for (const int width : {480, 320}) {
                window->resize(width, 380); QTest::qWait(70);
                auto* request = item(panel, QStringLiteral("valueTree")); expand(request);
                const auto enabled = item(request, QStringLiteral("valueRow"), QStringLiteral("enabled"));
                const auto shown = item(enabled, QStringLiteral("valueText"));
                CHECK(shown && shown->property("text").toString() == (width == 480 ? QStringLiteral("false") : QStringLiteral("true")),
                      "Client-style bool cell reads false or true");
                const auto point = shown->mapToScene(QPointF(shown->width()/2, shown->height()/2));
                CHECK(QRectF(QPointF{}, window->size()).contains(point), "Bool cell is reachable in the narrow viewport");
                QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, point.toPoint());
                const auto choice = item(enabled, QStringLiteral("valueChoice"));
                const auto popup = choice ? choice->property("popup").value<QObject*>() : nullptr;
                CHECK(popup, "The actual style supplies a bool choice popup");
                CHECK(await([&] { return popup->property("visible").toBool(); }), "Native click on the value opens the bool choices");
                CHECK(choice->property("currentText").toString() == (width == 480 ? QStringLiteral("false (0)") : QStringLiteral("true (1)")),
                      "The choice shows the value with its code");
                save(*window, output, QStringLiteral("command-bool-popup-%1.png").arg(width));
                if (width == 480) {
                    QTest::keyClick(window, Qt::Key_Down); QTest::keyClick(window, Qt::Key_Return);
                    CHECK(await([&] {
                        return !popup->property("visible").toBool() &&
                            member(provider->values(), QStringLiteral("enabled")).data(ux::ValueModel::EditorTextRole).toString() == QStringLiteral("true");
                    }), "Selecting true changes only the exact local bool draft");
                } else {
                    QTest::keyClick(window, Qt::Key_Escape);
                    CHECK(await([&] { return !popup->property("visible").toBool(); }), "Escape closes the bool popup without execution");
                }
                CHECK(peer.commands() == 0 && peer.services() == 1 && finished.size() == 1,
                      "Viewing and changing a bool draft never executes Command or replays Service");
            }
            window->close(); engine.reset(); connection.disconnect(); peer.stop();
        }
        // DT-1 in the client's own window: an array of scalars as grid rows on
        // the Rich device - power/metrology/Spectrum.Bins, 64 floats, eight
        // grid rows - at 900, 600 and 320 px; nothing sent by looking. (Its
        // scale/Big, 6 KiB, is past the device's reply buffer: ST-1.)
        {
            demo::DemoDevice rich;
            demo::DemoDevice::Options options; options.paused = true; options.profile = emulator::Profile::Rich;
            CHECK(rich.start(options), "The Rich device starts");
            host::ConnectionSession connection;
            ux::QtConnectionBinding binding{&connection};
            auto* provider = binding.createProvider();
            binding.setMutationsAllowed(true);
            CHECK(connection.connectTcpReference(QStringLiteral("127.0.0.1"), rich.port()), "A Session to the Rich device connects");
            CHECK(await([&] { return connection.ready() && provider->connected() && !connection.busy() &&
                connection.identityState() != host::ConnectionSession::IdentityState::Reading; }),
                "The Rich device is admitted");
            provider->setAllowMutations(true);
            auto engine = std::make_unique<QQmlApplicationEngine>(); engine->addImportPath(QStringLiteral("qrc:/"));
            engine->setInitialProperties({{"deviceProvider", QVariant::fromValue(provider)}});
            engine->load(QUrl(QStringLiteral("qrc:/DetailsWindowFixture.qml")));
            CHECK(!engine->rootObjects().isEmpty(), "Details loads for the Rich device");
            auto* window = qobject_cast<QQuickWindow*>(engine->rootObjects().first());
            CHECK(window && await([&] { return window->isExposed(); }), "The window is exposed");
            auto* panel = item(window->contentItem(), QStringLiteral("detailsPanel")); CHECK(panel, "Details panel exists");
            const auto openFirstGrid = [&](const QString& arrayName) {
                auto* values = provider->values();
                QModelIndex array;
                QMetaObject::invokeMethod(values, "indexOfPath", Q_RETURN_ARG(QModelIndex, array), Q_ARG(QString, arrayName));
                CHECK(array.isValid(), "The array is found by its path");
                if (values->canFetchMore(array)) values->fetchMore(array);
                auto first = values->index(0, 0, array);
                // Past 1024 the first row is a range of 1024: open it too.
                if (!values->data(first, ux::ValueModel::GridRole).toBool()) {
                    if (values->canFetchMore(first)) values->fetchMore(first);
                    first = values->index(0, 0, first);
                }
                CHECK(values->data(first, ux::ValueModel::GridRole).toBool(), "The array's rows are grid rows");
                auto* tree = item(panel, QStringLiteral("valueTree"));
                CHECK(tree && QMetaObject::invokeMethod(tree, "expandToIndex", Q_ARG(QModelIndex, first)), "The grid rows show");
                CHECK(await([&] { return item(panel, QStringLiteral("gridCells")) != nullptr; }), "Grid cells are drawn");
            };
            const auto spectrum = endpoint(provider->endpoints(), QStringLiteral("Spectrum"));
            CHECK(spectrum.isValid() && provider->selectEndpoint(spectrum) && provider->refresh(), "Spectrum is read");
            CHECK(await([&] { return !provider->busy() && provider->values()->rowCount() == 1; }), "Spectrum's values arrive");
            const auto requests = rich.requests();
            const auto writes = rich.writes(), commands = rich.commands(), services = rich.services();
            for (const int width : {900, 600, 320}) {
                window->resize(width, 480); QTest::qWait(70);
                openFirstGrid(QStringLiteral("Bins"));
                auto* grid = item(panel, QStringLiteral("gridCells"));
                CHECK(grid->property("count").toInt() == 8, "A grid row holds eight of the 64 bins");
                CHECK(grid->property("cellWidth").toReal() + .5 >= grid->property("widest").toReal(),
                      "Every bin is shown whole");
                CHECK(item(panel, QStringLiteral("gridOffsets")), "The open array carries the offsets");
                observations.append(QJsonObject{{"width", width}, {"gridPerLine", grid->property("perLine").toInt()}});
                save(*window, output, QStringLiteral("grid-spectrum-%1.png").arg(width));
            }
            CHECK(rich.writes() == writes && rich.commands() == commands && rich.services() == services &&
                      rich.requests() >= requests,
                  "Looking at arrays changes nothing on the device");
            window->close(); engine.reset(); connection.disconnect(); rich.stop();
        }
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete); QTest::qWait(20);
        CHECK(warnings.count() == 0, "Zero QML/native warnings including component teardown");
        passed = true;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Details UI failure: %s\n", error.what());
    }
    if (!output.isEmpty()) {
        QDir().mkpath(output);
        QFile file(QDir(output).filePath(QStringLiteral("details-geometry.json")));
        if (!file.open(QIODevice::WriteOnly)) passed = false;
        else if (file.write(QJsonDocument(QJsonObject{{"passed", passed}, {"checks", int(checkCount)},
                 {"warnings", int(warnings.count())}, {"hardware", false}, {"observations", observations}}).toJson()) < 0) passed = false;
    }
    std::printf("Client Details UI checks=%u warnings=%u passed=%d\n", checkCount, warnings.count(), passed);
    return passed ? 0 : 1;
}

#include "DetailsUiCheck.moc"
