// One JSON file for every window of the program: read, changed and put back in one turn. MIT.
#include "ProgramMemory.hpp"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QLockFile>
#include <QtCore/QSaveFile>
#include <optional>

namespace telemetry_client {
namespace {
constexpr QLatin1StringView turnSuffix{".turn"};
constexpr int turnWaitMs = 500;

// Nothing when the file is there and cannot be read now. One that is no JSON holds nothing.
std::optional<QJsonObject> readWhole(const QString& path)
{
    QFile file(path);
    if (!file.exists())
        return QJsonObject();
    if (!file.open(QIODevice::ReadOnly))
        return std::nullopt;
    const auto bytes = file.readAll();
    if (file.error() != QFileDevice::NoError || bytes.size() != file.size())
        return std::nullopt;
    return QJsonDocument::fromJson(bytes).object();
}
} // namespace

ProgramMemory::ProgramMemory(const QString& file) : file_(file) {}

QString ProgramMemory::folder() const
{
    const QFileInfo info(file_);
    return file_.isEmpty() ? QString() : info.absoluteDir().filePath(info.completeBaseName());
}

QJsonObject ProgramMemory::read()
{
    if (!file_.isEmpty())
        if (auto all = readWhole(file_))
            held_ = std::move(*all);
    return held_;
}

bool ProgramMemory::change(const std::function<void(QJsonObject& all)>& change)
{
    if (file_.isEmpty()) {
        change(held_);
        return true;
    }
    QDir().mkpath(QFileInfo(file_).absolutePath());
    // A turn that is not given in time costs that protection, not the change.
    QLockFile turn(file_ + turnSuffix);
    (void)turn.tryLock(turnWaitMs);
    auto all = readWhole(file_);
    if (all)
        held_ = std::move(*all);
    change(held_);
    // One that is there and cannot be read would lose what it holds if it were written anyway.
    if (!all)
        return false;
    QSaveFile output(file_);
    const auto bytes = QJsonDocument(held_).toJson();
    return output.open(QIODevice::WriteOnly) && output.write(bytes) == bytes.size() && output.commit();
}
} // namespace telemetry_client
