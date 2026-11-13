// Standalone public Qt message-path regression; run in its own process.
#include "NativeWarnings.hpp"
#include <QtCore/QLoggingCategory>
#include <cstdio>

int main()
{
    using telemetry_client::checks::NativeWarnings;
    NativeWarnings capture;
    unsigned checks = 0, failures = 0;
    const auto check = [&](bool ok, const char* label) {
        ++checks;
        failures += !ok;
        std::printf("Native info %s: %s\n", ok ? "PASS" : "FAIL", label);
    };
    const auto baseline = capture.count();
    QMessageLogger("qrc:/qt/qml/Telemetry/UX/InspectorTable.qml", 65, nullptr).info()
        << "ordinary QML informational note";
    check(capture.count() == baseline, "ordinary QML info remains informational");
    QMessageLogger("qrc:/qt/qml/Telemetry/UX/InspectorTable.qml", 65, nullptr).info().noquote()
        << "qrc:/qt/qml/Telemetry/UX/InspectorTable.qml:65:23: QML Component: Cannot create delegate";
    check(capture.count() == baseline + 1, "QtInfo Cannot create delegate fails capture");
    QMessageLogger("qrc:/qt/qml/Telemetry/UX/InspectorTable.qml", -1, nullptr).info().noquote()
        << "qrc:/qt/qml/Telemetry/UX/InspectorTable.qml: Object or context destroyed during incubation";
    check(capture.count() == baseline + 2, "QtInfo destroyed-incubation context fails capture");
    QMessageLogger("host.cpp", 10, nullptr).info().noquote()
        << "host: Cannot create delegate";
    check(capture.count() == baseline + 2, "unrelated native info with similar words remains informational");
    QMessageLogger("qrc:/qt/qml/Telemetry/UX/InspectorTable.qml", 65, nullptr).info().noquote()
        << "QML Component: Cannot create delegate later for a user-specified reason";
    check(capture.count() == baseline + 2, "similar informational wording is not an exact failure");
    QMessageLogger("qrc:/qt/qml/Telemetry/UX/InspectorTable.qml", 65, nullptr).debug().noquote()
        << "QML Component: Cannot create delegate";
    check(capture.count() == baseline + 2, "debug messages do not become failure diagnostics");
    QMessageLogger("host.cpp", 10, nullptr).warning("ordinary warning remains strict");
    check(capture.count() == baseline + 3, "ordinary warnings remain strict");
    std::printf("Native info capture: %u checks, %u failures\n", checks, failures);
    return failures ? 1 : 0;
}
