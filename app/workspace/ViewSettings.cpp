// The zoom, the protocol's terms and the columns, read from a settings file and kept in it. MIT.
#include "ViewSettings.hpp"

#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtGui/QFont>
#include <QtGui/QFontDatabase>
#include <QtGui/QGuiApplication>
#include <Telemetry/UX/ColumnArrangement.hpp>
#include <Telemetry/UX/Wording.hpp>

#include <algorithm>

namespace telemetry_client {
namespace {
constexpr QLatin1StringView zoomKey{"view/zoom"};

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
} // namespace telemetry_client
