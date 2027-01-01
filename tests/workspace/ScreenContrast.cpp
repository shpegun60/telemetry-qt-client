// S4-E: contrast as drawn; see ScreenContrast.hpp. MIT.
#include "ScreenContrast.hpp"
#include <QtCore/QHash>
#include <QtCore/QSet>
#include <QtGui/QFont>
#include <QtGui/QImage>
#include <QtQuick/QQuickItem>
#include <QtQuick/QQuickWindow>
#include <algorithm>
#include <cmath>
#include <functional>

namespace {
double channel(double value)
{
    return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
}

double luminance(const QColor& colour)
{
    return 0.2126 * channel(colour.redF()) + 0.7152 * channel(colour.greenF()) + 0.0722 * channel(colour.blueF());
}

// colour laid over background with the given coverage.
QColor over(const QColor& colour, double alpha, const QColor& background)
{
    const auto mix = [&](double top, double bottom) { return top * alpha + bottom * (1.0 - alpha); };
    return QColor::fromRgbF(float(mix(colour.redF(), background.redF())), float(mix(colour.greenF(), background.greenF())),
                            float(mix(colour.blueF(), background.blueF())));
}

bool isText(const QQuickItem* item)
{
    return item->inherits("QQuickText") || item->inherits("QQuickTextInput") || item->inherits("QQuickTextEdit");
}

// The part of the item the window shows: its box, cut by every clipping
// item above it and by the window; empty when an item above hides it.
QRectF shownBox(const QQuickItem* item)
{
    QRectF box = item->mapRectToScene(QRectF(0, 0, std::max<qreal>(item->width(), item->implicitWidth()),
                                             std::max<qreal>(item->height(), item->implicitHeight())));
    for (auto* at = item; at; at = at->parentItem()) {
        if (!at->isVisible() || at->opacity() <= 0)
            return {};
        if (at != item && at->clip())
            box &= at->mapRectToScene(QRectF(0, 0, at->width(), at->height()));
    }
    return box & QRectF(0, 0, item->window()->width(), item->window()->height());
}

double opacityOf(const QQuickItem* item)
{
    double opacity = 1.0;
    for (auto* at = item; at; at = at->parentItem())
        opacity *= at->opacity();
    return opacity;
}

// Where a popup lies over the window's own items: a tool tip, a menu. What it
// covers of a text is not the text's to answer for.
QList<QRectF> popups(const QQuickWindow& window)
{
    QList<QRectF> out;
    for (const auto* overlay : window.contentItem()->childItems())
        if (overlay->inherits("QQuickOverlay") && overlay->isVisible())
            for (const auto* popup : overlay->childItems())
                if (popup->isVisible() && popup->opacity() > 0)
                    out << popup->mapRectToScene(QRectF(0, 0, popup->width(), popup->height()));
    return out;
}

// The colour most of the box and a thin ring round it are painted, leaving
// out the pixels of the text's own colour (a bold glyph's core) and those
// under covers.
QColor backgroundOf(const QImage& image, const QRectF& box, double ratio, const QColor& text, const QList<QRectF>& covers)
{
    QList<QRect> hidden;
    for (const auto& cover : covers)
        hidden << QRectF(cover.topLeft() * ratio, cover.size() * ratio).toAlignedRect();
    const QRect inner = QRectF(box.topLeft() * ratio, box.size() * ratio).toAlignedRect();
    const int ring = int(std::ceil(2 * ratio));
    const QRect area = inner.adjusted(-ring, -ring, ring, ring) & image.rect();
    QHash<QRgb, int> counts;
    const auto near = [&](QRgb pixel) {
        return std::abs(qRed(pixel) - text.red()) + std::abs(qGreen(pixel) - text.green()) +
                   std::abs(qBlue(pixel) - text.blue()) <
               40;
    };
    for (int y = area.top(); y <= area.bottom(); ++y) {
        const auto* line = reinterpret_cast<const QRgb*>(image.constScanLine(y));
        for (int x = area.left(); x <= area.right(); ++x) {
            const QRgb pixel = line[x] | 0xff000000u;
            const bool under = std::any_of(hidden.cbegin(), hidden.cend(), [&](const QRect& one) { return one.contains(x, y); });
            if (!under && !near(pixel))
                ++counts[pixel];
        }
    }
    QRgb best = 0;
    int most = 0;
    for (auto i = counts.cbegin(); i != counts.cend(); ++i)
        if (i.value() > most) {
            most = i.value();
            best = i.key();
        }
    return most ? QColor::fromRgb(best) : QColor();
}

// WCAG 2.2 large text: 18 pt (24 px), or 14 pt (18.66 px) bold. A lone
// symbol that is not a letter or a digit - a close cross, a chevron, a tick -
// is a graphic, held to 3:1 (1.4.11), as an icon is.
double neededFor(const QFont& font, const QString& text)
{
    if (text.size() == 1 && !text.front().isLetterOrNumber())
        return 3.0;
    const double pixels = font.pixelSize() > 0 ? font.pixelSize() : font.pointSizeF() * 96.0 / 72.0;
    const bool large = pixels >= 24.0 || (font.weight() >= QFont::Bold && pixels >= 18.66);
    return large ? 3.0 : 4.5;
}

QString nameOf(const QQuickItem* item)
{
    for (auto* at = item; at; at = at->parentItem())
        if (!at->objectName().isEmpty())
            return at == item ? at->objectName()
                              : QStringLiteral("%1 in %2").arg(QString::fromLatin1(item->metaObject()->className()),
                                                               at->objectName());
    return QString::fromLatin1(item->metaObject()->className());
}
} // namespace

double ScreenContrast::ratio(const QColor& first, const QColor& second)
{
    const double a = luminance(first), b = luminance(second);
    return (std::max(a, b) + 0.05) / (std::min(a, b) + 0.05);
}

void ScreenContrast::measure(QQuickWindow& window, const QString& state, QQuickItem* within)
{
    const QImage image = window.grabWindow().convertToFormat(QImage::Format_ARGB32);
    if (image.isNull())
        return;
    const double pixelRatio = image.devicePixelRatio() > 0 ? image.devicePixelRatio() : 1.0;
    // A text judged once: the same words in the same colours on the same
    // fill are one finding however many states show them.
    QSet<QString> seen;
    for (const auto& finding : findings_)
        seen.insert(finding.what + finding.text + finding.foreground.name() + finding.background.name());
    const auto covers = popups(window);
    bool inPopup = false;
    const std::function<void(QQuickItem*)> visit = [&](QQuickItem* item) {
        if (!item->isVisible() || item->opacity() <= 0)
            return;
        const bool overlay = item->inherits("QQuickOverlay");
        inPopup = inPopup || overlay;
        if (isText(item)) {
            const QString text = item->property("text").toString().simplified();
            const QColor colour = item->property("color").value<QColor>();
            const QRectF box = shownBox(item);
            const double alpha = colour.alphaF() * opacityOf(item);
            if (!text.isEmpty() && alpha > 0.05 && box.width() >= 2 && box.height() >= 2) {
                // A lone symbol stands in a small box of its own, a tick in a check box: in another font it reaches over the frame of that,
                // which is no ground of the symbol's. So its ground is looked for in its middle.
                const double in = text.size() == 1 ? 0.25 : 0;
                const QColor background = backgroundOf(image, box.adjusted(in * box.width(), in * box.height(), -in * box.width(), -in * box.height()), pixelRatio, colour, inPopup ? QList<QRectF>{} : covers);
                if (background.isValid()) {
                    if (!item->isEnabled()) {
                        ++exempt_;
                    } else {
                        ++measured_;
                        const QColor drawn = over(colour, alpha, background);
                        const double measuredRatio = ratio(drawn, background);
                        const double needed = neededFor(item->property("font").value<QFont>(), text);
                        const QString what = nameOf(item);
                        const QString shortText = text.size() > 48 ? text.left(45) + QStringLiteral("...") : text;
                        const QString key = what + shortText + drawn.name() + background.name();
                        if (measuredRatio + 1e-6 < needed && !seen.contains(key)) {
                            seen.insert(key);
                            findings_.push_back({state, what, shortText, measuredRatio, needed, drawn, background});
                        }
                    }
                }
            }
        }
        for (auto* child : item->childItems())
            visit(child);
        inPopup = inPopup && !overlay;
    };
    visit(within ? within : window.contentItem());
}
