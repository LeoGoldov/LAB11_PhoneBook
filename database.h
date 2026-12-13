#ifndef DATABASE_H
#define DATABASE_H

#include <QList>
#include <QSqlDatabase>
#include <QStringList>

struct Contact { QString name, phone, email, group; };

class Database
{
public:
    explicit Database(const QString& connectionName = QString());
    ~Database();
    bool open(QString* error = nullptr, const QString& path = QString());
    bool ensureSchema(QString* error = nullptr);
    bool seedIfEmpty(QString* error = nullptr);
    bool bulkInsert(const QList<Contact>& contacts, QString* error = nullptr);
    int contactCount() const;
    QStringList groups() const;
    QString firstPhone() const;
    QSqlDatabase connection() const;
    QString path() const { return m_path; }
    static QString defaultPath();
private:
    Q_DISABLE_COPY(Database)
        QString m_name, m_path;
    bool m_ownsConnection = false;
};

#endif