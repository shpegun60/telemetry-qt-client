// What the checks of "Your own Qt program" share: counting, waiting, files and folders. MIT.
#include "ProgramChecks.hpp"

#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QDirIterator>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QThread>
#include <cstdio>

namespace program_checks {
namespace {
unsigned made = 0, failed = 0;
}
QString python;

unsigned checks() { return made; }
unsigned failures() { return failed; }

void check(bool ok, int line, const char* file, const QString& said)
{
    ++made;
    if (ok)
        return;
    ++failed;
    std::printf("Check %u failed at %s:%d %s\n", made, qPrintable(QFileInfo(QString::fromUtf8(file)).fileName()), line, qPrintable(said));
    std::fflush(stdout);
}

bool await(const std::function<bool()>& done, int timeoutMs)
{
    QElapsedTimer clock;
    clock.start();
    while (!done() && clock.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    return done();
}

void turn(int ms)
{
    (void)await([] { return false; }, ms);
}

void write(const QString& path, const QByteArray& bytes)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size())
        qFatal("The check cannot write %s", qPrintable(path));
}

QByteArray read(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QMap<QString, QPair<QByteArray, qint64>> treeOf(const QString& folder)
{
    QMap<QString, QPair<QByteArray, qint64>> tree;
    QDirIterator files(folder, QDir::Files | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
    while (files.hasNext()) {
        const auto path = files.next();
        tree.insert(QDir(folder).relativeFilePath(path), {read(path), QFileInfo(path).lastModified().toMSecsSinceEpoch()});
    }
    return tree;
}

QUrl url(const QString& path) { return QUrl::fromLocalFile(path); }

void makeProgram(const QString& folder, const QByteArray& description)
{
    const QDir in(folder);
    write(in.filePath(QStringLiteral("CMakeLists.txt")),
          "cmake_minimum_required(VERSION 3.25)\n"
          "# project(NotThis)\n"
          "project(MotorService LANGUAGES CXX)\n"
          "find_package(Qt6 6.12 REQUIRED COMPONENTS Quick)\n"
          "find_package(TelemetryUX 1.8 CONFIG COMPONENTS qml)\n"
          "qt_add_executable(motorservice main.cpp)\n"
          "telemetry_program(motorservice CONNECTION Device.qml)\n");
    write(in.filePath(QStringLiteral("CMakePresets.json")), "{ \"version\": 6 }\n");
    write(in.filePath(QStringLiteral("CMakeUserPresets.json")), "{ \"version\": 6 }\n");
    write(in.filePath(QStringLiteral("Main.qml")), "// mine\n");
    write(in.filePath(QStringLiteral("Device.qml")), "// mine\n");
    if (!description.isEmpty())
        write(in.filePath(QStringLiteral("device/descriptor.bin")), description);
}

void Gate::pass()
{
    {
        const QMutexLocker locked(&lock);
        ++asked;
    }
    open.acquire();
}

int Gate::count()
{
    const QMutexLocker locked(&lock);
    return asked;
}
} // namespace program_checks
