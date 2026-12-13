#include "database.h"
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QUuid>
#include <QVariant>

namespace {
    bool fail(QString* error, const QString& text) { if (error) *error = text; return false; }
}

Database::Database(const QString& name)
    : m_name(name.isEmpty() ? "phonebook-" + QUuid::createUuid().toString(QUuid::WithoutBraces) : name) {}

Database::~Database()
{
    if (!m_ownsConnection) return;
    { auto db = QSqlDatabase::database(m_name, false); db.close(); }
    QSqlDatabase::removeDatabase(m_name);
    qDebug() << "[DB] connection closed and removed:" << m_name;
}

QString Database::defaultPath()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return dir.isEmpty() ? QString() : QDir(dir).filePath("phonebook.db");
}

QSqlDatabase Database::connection() const
{
    return QSqlDatabase::contains(m_name) ? QSqlDatabase::database(m_name, false) : QSqlDatabase();
}

bool Database::open(QString* error, const QString& path)
{
    if (m_ownsConnection) return connection().isOpen();
    if (!QSqlDatabase::isDriverAvailable("QSQLITE"))
        return fail(error, QStringLiteral("Драйвер QSQLITE недоступен. Доступные: %1").arg(QSqlDatabase::drivers().join(", ")));
    if (QSqlDatabase::contains(m_name)) return fail(error, QStringLiteral("Имя подключения уже используется"));
    m_path = path.isEmpty() ? defaultPath() : path;
    if (m_path.isEmpty() || !QDir().mkpath(QFileInfo(m_path).absolutePath()))
        return fail(error, QStringLiteral("Не удалось создать каталог базы данных"));
    auto db = QSqlDatabase::addDatabase("QSQLITE", m_name); m_ownsConnection = true;
    db.setDatabaseName(m_path);
    if (!db.open()) return fail(error, QStringLiteral("Не удалось открыть базу: %1").arg(db.lastError().text()));
    qDebug().noquote() << "[DB] opened:" << m_path;
    return true;
}

bool Database::ensureSchema(QString* error)
{
    if (!connection().isOpen()) return fail(error, QStringLiteral("База не открыта"));
    QSqlQuery q(connection());
    if (!q.exec(QStringLiteral("CREATE TABLE IF NOT EXISTS contacts ("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "name TEXT NOT NULL CHECK(length(trim(name))>0),"
        "phone TEXT NOT NULL UNIQUE CHECK(length(trim(phone))>0),"
        "email TEXT, grp TEXT NOT NULL DEFAULT 'Общие')"))) return fail(error, q.lastError().text());
    if (!q.exec("CREATE INDEX IF NOT EXISTS idx_contacts_name ON contacts(name)")) return fail(error, q.lastError().text());
    return true;
}

int Database::contactCount() const
{
    if (!connection().isOpen()) return -1;
    QSqlQuery q(connection());
    return q.exec("SELECT COUNT(*) FROM contacts") && q.next() ? q.value(0).toInt() : -1;
}

QStringList Database::groups() const
{
    QStringList result;
    if (!connection().isOpen()) return result;
    QSqlQuery q(connection());
    if (q.exec("SELECT DISTINCT grp FROM contacts ORDER BY grp")) while (q.next()) result.append(q.value(0).toString());
    return result;
}

QString Database::firstPhone() const
{
    if (!connection().isOpen()) return {};
    QSqlQuery q(connection());
    return q.exec("SELECT phone FROM contacts ORDER BY id LIMIT 1") && q.next() ? q.value(0).toString() : QString();
}

bool Database::bulkInsert(const QList<Contact>& contacts, QString* error)
{
    auto db = connection();
    if (!db.isOpen()) return fail(error, QStringLiteral("База не открыта"));
    if (!db.transaction()) return fail(error, db.lastError().text());
    auto rollback = [&](const QString& reason) {
        QString text = reason;
        if (!db.rollback()) text += QStringLiteral("; ошибка отката: %1").arg(db.lastError().text());
        return fail(error, text);
        };
    QSqlQuery q(db);
    if (!q.prepare("INSERT INTO contacts(name,phone,email,grp) VALUES(?,?,?,?)")) return rollback(q.lastError().text());
    for (const auto& c : contacts) {
        q.bindValue(0, c.name); q.bindValue(1, c.phone); q.bindValue(2, c.email); q.bindValue(3, c.group);
        if (!q.exec()) return rollback(q.lastError().text());
    }
    if (!db.commit()) return rollback(db.lastError().text());
    return true;
}

bool Database::seedIfEmpty(QString* error)
{
    const int count = contactCount();
    if (count < 0) return fail(error, QStringLiteral("Не удалось прочитать таблицу contacts"));
    if (count != 0) return true;
    return bulkInsert({
        {QStringLiteral("Иванов Иван"),"+79001112233","ivanov@example.com",QStringLiteral("Работа")},
        {QStringLiteral("Петрова Анна"),"+79002223344","petrova@example.com",QStringLiteral("Работа")},
        {QStringLiteral("Сидоров Пётр"),"+79003334455","sidorov@example.com",QStringLiteral("Семья")},
        {QStringLiteral("Кузнецова Ольга"),"+79004445566","kuznetsova@example.com",QStringLiteral("Друзья")},
        {QStringLiteral("Смирнов Алексей"),"+79005556677","smirnov@example.com",QStringLiteral("Друзья")} }, error);
}