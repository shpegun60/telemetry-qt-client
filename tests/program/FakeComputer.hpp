// A computer in a folder of the check's: what is there is made and taken away, what it runs is
// told, and nothing of the real one is looked at. MIT.
#ifndef TELEMETRY_CLIENT_FAKE_COMPUTER_HPP
#define TELEMETRY_CLIENT_FAKE_COMPUTER_HPP
#pragma once

#include "ProgramChecks.hpp"

#include "program/ProgramNeeds.hpp"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QTemporaryDir>
#include <QtCore/QThread>

namespace program_checks {
#ifdef Q_OS_WIN
inline const QString suffix = QStringLiteral(".exe"), kitName = QStringLiteral("mingw_64"), kitWord = QStringLiteral("MinGW");
#else
inline const QString suffix, kitName = QStringLiteral("gcc_64"), kitWord = QStringLiteral("GCC");
#endif
// The library's own version, which the program that is made asks for, and one that comes after it.
inline const QString uxVersion = QStringLiteral(CHECKS_UX_VERSION), uxNeeded = uxVersion.section(u'.', 0, 1);
inline const QString uxLater = QStringLiteral("%1.%2.0").arg(uxVersion.section(u'.', 0, 0)).arg(uxVersion.section(u'.', 1, 1).toInt() + 1);

struct Fake {
    QTemporaryDir folder;
    std::shared_ptr<QMap<QString, QString>> pythons = std::make_shared<QMap<QString, QString>>();
    std::shared_ptr<QStringList> started = std::make_shared<QStringList>();
    std::shared_ptr<Gate> gate; // holds the look at Qt and the libraries
    std::shared_ptr<Gate> window = std::make_shared<Gate>();

    QString at(const QString& path) const { return QDir(folder.path()).filePath(path); }
    QString native(const QString& path) const { return QDir::toNativeSeparators(at(path)); }
    void python(const QString& place, const QString& version)
    {
        write(at(place + QStringLiteral("/python") + suffix), "x");
        pythons->insert(at(place + QStringLiteral("/python") + suffix), version);
    }
    void package(const QString& prefix, const QString& name, const QString& version, const QByteArray& config = {})
    {
        write(at(prefix + QStringLiteral("/lib/cmake/%1/%1Config.cmake").arg(name)), config);
        write(at(prefix + QStringLiteral("/lib/cmake/%1/%1ConfigVersion.cmake").arg(name)),
              "# made\nset(PACKAGE_VERSION \"" + version.toUtf8() + "\")\n");
    }
    void qt(const QString& root, const QString& version)
    {
        const auto kit = root + u'/' + version + u'/' + kitName;
        package(kit, QStringLiteral("Qt6"), version);
        write(at(kit + QStringLiteral("/lib/cmake/Qt6CanvasPainter/Qt6CanvasPainterConfig.cmake")), {});
        write(at(kit + QStringLiteral("/lib/cmake/Qt6SerialPort/Qt6SerialPortConfig.cmake")), {});
        write(at(kit + QStringLiteral("/mkspecs/qconfig.pri")), "QT_GCC_MAJOR_VERSION = 15\nQT_GCC_MINOR_VERSION = 1\n");
    }
    void tools(const QString& root)
    {
        write(at(root + QStringLiteral("/Tools/CMake_64/bin/cmake") + suffix), "x");
        write(at(root + QStringLiteral("/Tools/Ninja/ninja") + suffix), "x");
#ifdef Q_OS_WIN
        write(at(root + QStringLiteral("/Tools/mingw1510_64/bin/g++.exe")), "x");
        write(at(root + QStringLiteral("/Tools/mingw1310_64/bin/g++.exe")), "x");
#else
        write(at(QStringLiteral("path/g++")), "x");
#endif
        write(at(root + QStringLiteral("/Tools/QtCreator/bin/qtcreator") + suffix), "x");
    }
    void libraries(const QString& place, const QString& sdk, const QString& ux, const QString& kit, bool serial = true, bool canvas = true)
    {
        package(place + QStringLiteral("/sdk"), QStringLiteral("Telemetry"), sdk);
        package(place + QStringLiteral("/ux"), QStringLiteral("TelemetryUX"), ux, canvas ? "find_dependency(Qt6CanvasPainter)" : "");
        write(at(place + QStringLiteral("/ux/lib/cmake/TelemetryUX/TelemetryProgram.cmake")), {});
        if (serial)
            write(at(place + QStringLiteral("/ux/lib/cmake/TelemetryUX/TelemetryUXQmlSerialTargets.cmake")), {});
        write(at(place + QStringLiteral("/installed.json")), "{ \"format\": 1, \"qt\": \"" + at(kit).toUtf8() + "\" }");
    }
    void gone(const QString& place) { QDir(at(place)).removeRecursively(); QFile::remove(at(place)); }

    // Everything a program needs.
    void whole()
    {
        python(QStringLiteral("pythons/new"), QStringLiteral("3.13.1"));
        qt(QStringLiteral("Qt"), QStringLiteral("6.12.0"));
        tools(QStringLiteral("Qt"));
        libraries(QStringLiteral("Telemetry"), QStringLiteral("1.6.0"), uxVersion, QStringLiteral("Qt/6.12.0/") + kitName);
    }

    telemetry_client::ProgramComputer computer() const
    {
        telemetry_client::ProgramComputer computer;
        telemetry_client::ProgramPlaces places;
        places.path = {at(QStringLiteral("path"))};
        places.pythons = {at(QStringLiteral("pythons/new")), at(QStringLiteral("pythons/old"))};
        places.qtRoots = {at(QStringLiteral("Qt"))};
        places.libraries = {at(QStringLiteral("Telemetry"))};
        computer.places = [places, gate = gate] {
            // Two threads ask; the one after Qt is the one held.
            if (gate && QThread::currentThread()->objectName().contains(QStringLiteral("libraries")))
                gate->pass();
            return places;
        };
        computer.run = [pythons = pythons](const QStringList& command, int) {
            const auto version = pythons->value(command.first());
            return version.isEmpty() ? telemetry_client::ProgramComputer::Ran{9009, {}} : telemetry_client::ProgramComputer::Ran{0, (version + u'\n' + command.first()).toUtf8()};
        };
        computer.start = [started = started](const QStringList& command) {
            started->append(command.join(u'|'));
            return true;
        };
        computer.console = [started = started, window = window](const QStringList& command) {
            started->append(command.join(u'|'));
            window->pass();
        };
        return computer;
    }
};

} // namespace program_checks
#endif
