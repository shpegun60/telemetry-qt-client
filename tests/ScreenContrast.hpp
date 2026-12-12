// S4-E: contrast as drawn. Every visible text of the window is measured on
// the window's own image: its colour (with its opacity) against the colour
// most of its box is painted, by the WCAG 2.2 ratio. MIT.
#pragma once
#include <QtCore/QString>
#include <QtGui/QColor>
#include <vector>

class QQuickItem;
class QQuickWindow;

struct ContrastFinding {
    QString state, what, text;
    double ratio = 0, needed = 0;
    QColor foreground, background;
};

class ScreenContrast {
public:
    // Measures the texts under within (the whole window when null) as the
    // window draws them now. state names the moment in the report.
    void measure(QQuickWindow& window, const QString& state, QQuickItem* within = nullptr);

    // The ratio WCAG 2.2 defines between two opaque colours, 1 to 21.
    static double ratio(const QColor& first, const QColor& second);

    const std::vector<ContrastFinding>& findings() const { return findings_; }
    int measured() const { return measured_; }
    // Texts of disabled controls: WCAG exempts them; counted, not judged.
    int exempt() const { return exempt_; }

private:
    std::vector<ContrastFinding> findings_;
    int measured_ = 0, exempt_ = 0;
};
