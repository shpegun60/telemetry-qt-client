// "Your own Qt program" without its window: what the computer has, what the script says of the
// choices, the programs against a device. Each part may be named: source, needs, maker, programs,
// scripts, follow; with --python <python> the last two ask the real create_project.py. --here alone
// checks nothing: it says what is found on this computer. MIT.
#include "ProgramChecks.hpp"

#include "program/ProgramNeeds.hpp"

#include <QtCore/QCoreApplication>
#include <QtCore/QJsonDocument>
#include <QtCore/QMetaProperty>
#include <QtCore/QStandardPaths>
#include <cstdio>

int main(int argc, char** argv)
{
    QCoreApplication application(argc, argv);
    // Never this person's own settings and folders.
    QStandardPaths::setTestModeEnabled(true);
    auto parts = application.arguments().mid(1);
    if (parts.contains(QStringLiteral("--here"))) {
        telemetry_client::ProgramNeeds needs(nullptr);
        needs.lookAgain();
        (void)program_checks::await([&] { return !needs.looking(); }, 60000);
        const auto all = needs.metaObject();
        for (int at = all->propertyOffset(); at < all->propertyCount(); ++at)
            std::printf("%s %s\n", all->property(at).name(),
                        QJsonDocument::fromVariant(QVariantList{all->property(at).read(&needs)}).toJson(QJsonDocument::Compact).constData());
        return 0;
    }
    if (const auto at = parts.indexOf(QStringLiteral("--python")); at >= 0) {
        program_checks::python = parts.value(at + 1);
        parts.remove(at, 2);
    }
    const auto wanted = [&](const char* name) { return parts.isEmpty() || parts.contains(QString::fromLatin1(name)); };
    const struct { const char* name; void (*run)(); } all[] = {
        {"source", program_checks::sourceChecks}, {"needs", program_checks::needsChecks}, {"maker", program_checks::makerChecks},
        {"programs", program_checks::programsChecks}, {"scripts", program_checks::scriptChecks}, {"follow", program_checks::followChecks}};
    for (const auto& part : all)
        if (wanted(part.name)) {
            const auto before = program_checks::failures();
            part.run();
            std::printf("%s: %s\n", part.name, program_checks::failures() == before ? "good" : "FAILED");
            std::fflush(stdout);
        }
    std::printf("%u checks, %u failed\n", program_checks::checks(), program_checks::failures());
    return program_checks::failures() ? 1 : 0;
}
