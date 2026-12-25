// The disk's questions leave the window's thread; only their answers come back. MIT.
#include "ProjectPlan.hpp"
#include "ProjectCopy.hpp"
#include "ProjectState.hpp"

#include <utility>

namespace telemetry_client {
namespace {
QVariantMap ofTheDisk(const ProjectPlan::Question& question)
{
    auto answer = ProjectState::plan(question.name, question.location, question.newFolder, question.copy);
    if (question.copy)
        answer.insert(ProjectCopy::space(question.location));
    return answer;
}
} // namespace

ProjectPlan::ProjectPlan(QObject* parent, Ask ask) : QObject(parent), ask_(ask ? std::move(ask) : Ask(ofTheDisk))
{
    rest_.setSingleShot(true);
    connect(&rest_, &QTimer::timeout, this, &ProjectPlan::send);
}

void ProjectPlan::ask(const QString& name, const QString& location, bool newFolder, bool copy)
{
    question_ = {name, location, newFolder, copy};
    ++words_;
    due_ = false;
    answer_ = ProjectState::namedPlan(name, location, newFolder);
    waiting_ = !answer_.contains(QStringLiteral("problem"));
    if (waiting_)
        rest_.start(restMs);
    else
        rest_.stop();
    Q_EMIT changed();
}

void ProjectPlan::askNow()
{
    // Nothing the disk could add to: the words themselves are refused.
    if (ProjectState::namedPlan(question_.name, question_.location, question_.newFolder).contains(QStringLiteral("problem")))
        return;
    ++words_;
    waiting_ = true;
    send();
    // The answer shown stays until the new one is here.
    Q_EMIT changed();
}

void ProjectPlan::send()
{
    rest_.stop();
    due_ = !turns_.free();
    if (due_) {
        rest_.start(int(turns_.remainingMs()) + 1);
        return;
    }
    askApart(QStringLiteral("Project location"), [ask = ask_, question = question_] { return ask(question); })
        .then(this, [this, words = words_, number = turns_.next()](const QVariantMap& answer) {
            (void)turns_.take(number);
            if (words == words_) {
                answer_ = answer;
                waiting_ = false;
                Q_EMIT changed();
            } else if (due_) {
                send();
            }
        });
}
} // namespace telemetry_client
