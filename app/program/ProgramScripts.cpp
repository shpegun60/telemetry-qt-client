// Asks create_project.py one thing and reads its one answer. MIT.
#include "ProgramScripts.hpp"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QProcess>
#include <QtCore/QRegularExpression>

namespace telemetry_client {
QString ProgramScripts::folder()
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("own-program"));
}

QStringList ProgramScripts::states()
{
    return {QStringLiteral("created"), QStringLiteral("ready"), QStringLiteral("already-there"), QStringLiteral("bad-name"),
            QStringLiteral("name-taken"), QStringLiteral("folder-there"), QStringLiteral("folder-letters"),
            QStringLiteral("not-permitted"), QStringLiteral("disk-full"), QStringLiteral("not-a-description"),
            QStringLiteral("no-such-field"), QStringLiteral("too-many-fields"), QStringLiteral("no-library"),
            QStringLiteral("library-older"), QStringLiteral("library-without-serial"), QStringLiteral("not-a-program"),
            QStringLiteral("refused"), QStringLiteral("failed"), QStringLiteral("no-answer")};
}

ProgramAnswer ProgramScripts::ask(const QString& python, const QStringList& options)
{
    const auto unanswered = [](const QString& reason) {
        return ProgramAnswer{QStringLiteral("no-answer"), {{QStringLiteral("reason"), reason.trimmed().right(2000)}}, reason};
    };
    QProcess process;
    process.setProgram(python);
    // -I: neither PYTHONPATH nor the folder the client was started in adds a module.
    // -B: nothing is written beside the scripts.
    process.setArguments(QStringList{QStringLiteral("-I"), QStringLiteral("-B"),
                                     QDir(folder()).filePath(QStringLiteral("tools/create_project.py"))}
                         << options << QStringLiteral("--json"));
    process.setStandardInputFile(QProcess::nullDevice());
    process.start();
    // As long as it takes: whoever asks does not wait here, and a disk may be slow.
    if (!process.waitForStarted(-1) || !process.waitForFinished(-1))
        return unanswered(process.errorString());
    const auto answer = QJsonDocument::fromJson(process.readAllStandardOutput()).object();
    const auto state = answer.value(QStringLiteral("state")).toString();
    if (process.exitStatus() != QProcess::NormalExit || state.isEmpty())
        return unanswered(QString::fromUtf8(process.readAllStandardError()));
    return {state, answer.value(QStringLiteral("facts")).toObject().toVariantMap(), answer.value(QStringLiteral("detail")).toString()};
}

QString ProgramScripts::commandLine(const QStringList& words)
{
    // What neither a Command Prompt nor a shell reads as anything but itself.
#ifdef Q_OS_WIN
    static const QRegularExpression plain(QStringLiteral(R"(^[\w./:\\+=@-]+$)"), QRegularExpression::UseUnicodePropertiesOption);
#else
    static const QRegularExpression plain(QStringLiteral(R"(^[\w./:+=@-]+$)"), QRegularExpression::UseUnicodePropertiesOption);
#endif
    QStringList line;
    for (const auto& word : words) {
        if (plain.match(word).hasMatch()) {
            line.append(word);
            continue;
        }
        QString quoted;
#ifdef Q_OS_WIN
        // As a program takes its command line apart: a backslash is itself but before a quote.
        int slashes = 0;
        for (const auto letter : word) {
            if (letter == u'"')
                quoted += QString(slashes + 1, u'\\');
            slashes = letter == u'\\' ? slashes + 1 : 0;
            quoted += letter;
        }
        line.append(u'"' + quoted + QString(slashes, u'\\') + u'"');
#else
        quoted = word;
        line.append(u'\'' + quoted.replace(u'\'', QStringLiteral(R"('\'')")) + u'\'');
#endif
    }
    return line.join(u' ');
}
} // namespace telemetry_client
