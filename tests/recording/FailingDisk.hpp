// A disk that is full, or a file that may not be written, for whoever records: Qt's SQLite driver with a commit that fails
// as told. Whoever reads a recording, and the check itself, is not touched. MIT.
#ifndef TELEMETRY_CLIENT_TESTS_FAILING_DISK_HPP
#define TELEMETRY_CLIENT_TESTS_FAILING_DISK_HPP
#pragma once
#include <QtCore/QCoreApplication>
#include <QtCore/QLibraryInfo>
#include <QtCore/QPluginLoader>
#include <QtCore/QThread>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlDriver>
#include <QtSql/QSqlDriverPlugin>
#include <QtSql/QSqlError>
#include <atomic>
#include <memory>

class FailingDisk final : public QSqlDriver {
public:
    // SQLite's code: 13 the disk is full, 8 it may not be written, 5 another program holds it; 0, it is well.
    static inline std::atomic<int> code = 0;
    static bool install()
    {
        if (!plugin()) return false;
        QSqlDatabase::registerSqlDriver(QStringLiteral("QSQLITE"), new QSqlDriverCreator<FailingDisk>);
        return true;
    }
    FailingDisk() : real_(plugin()->create(QStringLiteral("QSQLITE"))) {}
    bool hasFeature(DriverFeature feature) const override { return real_->hasFeature(feature); }
    bool open(const QString& database, const QString& user, const QString& password, const QString& host, int port, const QString& options) override
    {
        const bool good = real_->open(database, user, password, host, port, options);
        setOpen(good);
        setOpenError(!good);
        setLastError(real_->lastError());
        return good;
    }
    void close() override
    {
        real_->close();
        setOpen(false);
    }
    QSqlResult* createResult() const override { return real_->createResult(); }
    bool beginTransaction() override { return real_->beginTransaction(); }
    bool commitTransaction() override
    {
        if (!code || QThread::currentThread()->objectName() == QStringLiteral("history-reader") || QThread::currentThread() == qApp->thread())
            return real_->commitTransaction();
        (void)real_->rollbackTransaction();
        setLastError(QSqlError(QStringLiteral("SQLite says"), QStringLiteral("what it is"), QSqlError::TransactionError, QString::number(code)));
        return false;
    }
    bool rollbackTransaction() override { return real_->rollbackTransaction(); }
    QVariant handle() const override { return real_->handle(); }

private:
    static QSqlDriverPlugin* plugin()
    {
        static QPluginLoader file(QLibraryInfo::path(QLibraryInfo::PluginsPath) + QStringLiteral("/sqldrivers/qsqlite"));
        return qobject_cast<QSqlDriverPlugin*>(file.instance());
    }
    std::unique_ptr<QSqlDriver> real_;
};
#endif
