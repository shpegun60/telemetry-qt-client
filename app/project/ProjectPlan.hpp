// Where a new project, or a copy of one, would go: asked of the disk while the
// user types, without the window waiting for it. MIT.
#ifndef TELEMETRY_CLIENT_PROJECT_PLAN_HPP
#define TELEMETRY_CLIENT_PROJECT_PLAN_HPP
#pragma once

#include "../AskApart.hpp"

#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QTimer>
#include <QtCore/QVariantMap>
#include <functional>

namespace telemetry_client {
// What a name and a location need no disk for is said at once: a name no file can have, a
// location that is no path, else the file they make. What stands in the way there, and the
// drive's room, is asked in a thread of its own once the typing has rested for restMs: a
// network folder may take long to answer. An answer to words typed since is dropped.
// GUI-thread owned.
class ProjectPlan final : public QObject {
    Q_OBJECT
    // As ProjectState::plan says it, and for a copy {volume, free} besides, as
    // ProjectCopy::space does. While `waiting`, what is known without the disk.
    Q_PROPERTY(QVariantMap answer READ answer NOTIFY changed)
    // The disk has not answered for these words yet.
    Q_PROPERTY(bool waiting READ waiting NOTIFY changed)
    // How long the typing rests before the disk is asked.
    Q_PROPERTY(int restMs READ rest CONSTANT)
public:
    static constexpr int restMs = 250;
    int rest() const { return restMs; }
    struct Question {
        QString name, location;
        // A folder of its own, named after the project; copy: one that is not there yet.
        bool newFolder = true, copy = false;
    };
    // Runs in the thread. A check stands in for a disk that is slow.
    using Ask = std::function<QVariantMap(const Question& question)>;
    explicit ProjectPlan(QObject* parent = nullptr, Ask ask = {});
    QVariantMap answer() const { return answer_; }
    bool waiting() const { return waiting_; }

    // The words changed.
    Q_INVOKABLE void ask(const QString& name, const QString& location, bool newFolder, bool copy);
    // The same words again, at once: Create was pressed, and the folders may have changed.
    Q_INVOKABLE void askNow();
Q_SIGNALS:
    void changed();
private:
    void send();
    Ask ask_;
    Question question_;
    QVariantMap answer_;
    bool waiting_ = false;
    // Until the disk is asked for these words: the typing rests, or, when they are due, an
    // earlier question is not answered yet.
    QTimer rest_;
    bool due_ = false;
    Turns turns_{1000};
    // Which words the last question was for.
    int words_ = 0;
};
} // namespace telemetry_client
#endif
