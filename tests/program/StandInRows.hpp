// A list of rows by hand, with what the window asks of it: the Fields of a new program, and the
// programs of the list, for WindowCheck.cpp. MIT.
#ifndef TELEMETRY_CLIENT_STAND_IN_ROWS_HPP
#define TELEMETRY_CLIENT_STAND_IN_ROWS_HPP
#pragma once

#include <QtCore/QAbstractListModel>
#include <QtCore/QStringList>
#include <QtCore/QUrl>
#include <QtCore/QVariantMap>
#include <utility>

class StandInRows final : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(bool active MEMBER active_ NOTIFY changed)
    Q_PROPERTY(QVariantMap answer READ answer NOTIFY answered)
public:
    // Every row has every role: what a row does not say is as in `rest`.
    explicit StandInRows(QVariantMap rest) : rest_(std::move(rest)), roles_(rest_.keys()) {}
    int rowCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : int(rows_.size()); }
    int count() const { return int(rows_.size()); }
    QVariant data(const QModelIndex& index, int role) const override
    {
        return get(index.row()).value(roles_.value(role - Qt::UserRole - 1));
    }
    QHash<int, QByteArray> roleNames() const override
    {
        QHash<int, QByteArray> names;
        for (int at = 0; at < roles_.size(); ++at)
            names.insert(Qt::UserRole + 1 + at, roles_[at].toLatin1());
        return names;
    }
    Q_INVOKABLE QVariantMap get(int row) const
    {
        auto all = rest_;
        if (row >= 0 && row < rows_.size())
            all.insert(rows_[row]);
        return all;
    }
    void setRows(QList<QVariantMap> rows)
    {
        beginResetModel();
        rows_ = std::move(rows);
        endResetModel();
        Q_EMIT countChanged();
    }
    void change(int row, const QVariantMap& what)
    {
        rows_[row].insert(what);
        Q_EMIT dataChanged(index(row), index(row));
    }
    QVariantMap answer() const { return answer_; }
    void setAnswer(const QVariantMap& answer)
    {
        answer_ = answer;
        Q_EMIT answered();
    }
    bool active() const { return active_; }
    QStringList calls;

    Q_INVOKABLE void check() { calls << QStringLiteral("check"); }
    Q_INVOKABLE void update(int row) { calls << QStringLiteral("update %1").arg(row); }
    Q_INVOKABLE void changeFirmware(int row, bool only) { calls << QStringLiteral("changeFirmware %1 %2").arg(row).arg(only ? "only" : "any"); }
    Q_INVOKABLE void undo(int row) { calls << QStringLiteral("undo %1").arg(row); }
    Q_INVOKABLE void createPresets(int row) { calls << QStringLiteral("createPresets %1").arg(row); }
    Q_INVOKABLE void add(const QUrl& folder) { calls << QStringLiteral("add %1").arg(folder.toLocalFile()); }
    Q_INVOKABLE void find(int row, const QUrl& folder) { calls << QStringLiteral("find %1 %2").arg(row).arg(folder.toLocalFile()); }
    Q_INVOKABLE void remove(int row)
    {
        calls << QStringLiteral("remove %1").arg(row);
        beginRemoveRows({}, row, row);
        rows_.removeAt(row);
        endRemoveRows();
        Q_EMIT countChanged();
    }
Q_SIGNALS:
    void countChanged();
    void changed();
    void answered();
private:
    QVariantMap rest_, answer_;
    QStringList roles_;
    QList<QVariantMap> rows_;
    bool active_ = false;
};
#endif
