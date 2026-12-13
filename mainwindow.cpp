#include "mainwindow.h"
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDebug>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlTableModel>
#include <QTableView>
#include <QVBoxLayout>
#include <algorithm>

MainWindow::MainWindow(QWidget* parent) : QWidget(parent)
{
    setWindowTitle(QStringLiteral("Телефонная книга — Qt SQL и SQLite")); resize(940, 660);
    auto* root = new QVBoxLayout(this); root->setContentsMargins(12, 12, 12, 12); root->setSpacing(8);
    auto* path = new QLabel(this); path->setWordWrap(true); root->addWidget(path);
    auto* filters = new QHBoxLayout;
    m_search = new QLineEdit(this); m_search->setObjectName("searchEdit");
    m_search->setPlaceholderText(QStringLiteral("Поиск по имени"));
    m_groupFilter = new QComboBox(this); m_groupFilter->setObjectName("groupFilter"); m_groupFilter->setMinimumWidth(180);
    filters->addWidget(m_search, 1); filters->addWidget(new QLabel(QStringLiteral("Группа:"), this)); filters->addWidget(m_groupFilter);
    root->addLayout(filters);
    m_view = new QTableView(this); m_view->setObjectName("contactsView"); root->addWidget(m_view, 1);
    auto* grid = new QGridLayout;
    auto addButton = [&](const QString& text, const char* name, int row, int column, auto action) {
        auto* b = new QPushButton(text, this); b->setObjectName(name); grid->addWidget(b, row, column);
        connect(b, &QPushButton::clicked, this, action);
        };
    addButton(QStringLiteral("Добавить контакт…"), "addButton", 0, 0, &MainWindow::addContact);
    addButton(QStringLiteral("Удалить выделенные"), "deleteButton", 0, 1, &MainWindow::removeSelected);
    addButton(QStringLiteral("Сохранить правки"), "submitButton", 0, 2, &MainWindow::submitChanges);
    addButton(QStringLiteral("Отменить правки"), "revertButton", 0, 3, &MainWindow::revertChanges);
    addButton(QStringLiteral("Обновить"), "refreshButton", 1, 0, &MainWindow::refresh);
    addButton(QStringLiteral("Пакетная вставка"), "bulkButton", 1, 1, &MainWindow::bulkInsertDemo);
    addButton(QStringLiteral("Тест отката"), "rollbackButton", 1, 2, &MainWindow::rollbackDemo);
    addButton(QStringLiteral("Тест ошибки схемы"), "schemaButton", 1, 3, &MainWindow::missingTableDemo);
    root->addLayout(grid);
    m_status = new QLabel(this); m_status->setObjectName("statusLabel"); m_status->setWordWrap(true); root->addWidget(m_status);
    m_log = new QPlainTextEdit(this); m_log->setObjectName("eventLog"); m_log->setReadOnly(true); m_log->setMaximumHeight(160);
    root->addWidget(m_log);
    connect(m_search, &QLineEdit::textChanged, this, &MainWindow::applyFilter);
    connect(m_groupFilter, &QComboBox::currentIndexChanged, this, &MainWindow::applyFilter);
    QString error;
    if (!m_db.open(&error) || !m_db.ensureSchema(&error) || !m_db.seedIfEmpty(&error)) {
        for (auto* b : findChildren<QPushButton*>()) b->setEnabled(false);
        m_search->setEnabled(false); m_groupFilter->setEnabled(false);
        warn(error); return;
    }
    path->setText(QStringLiteral("Файл базы: %1").arg(m_db.path()));
    m_model = new QSqlTableModel(this, m_db.connection()); m_model->setObjectName("contactsModel");
    m_model->setTable("contacts"); m_model->setEditStrategy(QSqlTableModel::OnManualSubmit);
    const QString headers[] = { QStringLiteral("Код"),QStringLiteral("Имя"),QStringLiteral("Телефон"),QStringLiteral("Почта"),QStringLiteral("Группа") };
    for (int i = 0; i < 5; ++i) m_model->setHeaderData(i, Qt::Horizontal, headers[i]);
    m_model->setSort(1, Qt::AscendingOrder);
    if (!m_model->select()) { warn(m_model->lastError().text()); delete m_model; m_model = nullptr; return; }
    m_view->setModel(m_model); m_view->setColumnHidden(0, true);
    m_view->setSelectionBehavior(QAbstractItemView::SelectRows); m_view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_view->setSortingEnabled(true); m_view->sortByColumn(1, Qt::AscendingOrder);
    m_view->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    connect(m_model, &QSqlTableModel::dataChanged, this, [this] {
        if (m_model->isDirty()) m_view->setSortingEnabled(false);
        refreshStatus();
        });
    refreshGroups(); refreshStatus();
    log(QStringLiteral("[INIT] телефонная книга готова, строк: %1").arg(m_db.contactCount()));
}

MainWindow::~MainWindow() { m_view->setModel(nullptr); delete m_model; }

void MainWindow::log(const QString& text) { m_log->appendPlainText(text); qDebug().noquote() << text; }
void MainWindow::warn(const QString& text) { log("[ERROR] " + text); QMessageBox::warning(this, QStringLiteral("Ошибка базы данных"), text); }

bool MainWindow::cleanModel()
{
    if (!m_model) return false;
    if (m_model->isDirty()) { warn(QStringLiteral("Сначала сохраните или отмените правки в таблице.")); return false; }
    return true;
}

void MainWindow::refreshStatus()
{
    m_status->setText(QStringLiteral("Всего в базе: %1 | показано: %2 | несохранённые правки: %3")
        .arg(m_db.contactCount()).arg(m_model ? m_model->rowCount() : 0)
        .arg(m_model && m_model->isDirty() ? QStringLiteral("есть") : QStringLiteral("нет")));
}

void MainWindow::refreshGroups()
{
    const QVariant current = m_groupFilter->currentData(); const QSignalBlocker blocker(m_groupFilter);
    m_groupFilter->clear(); m_groupFilter->addItem(QStringLiteral("Все группы"));
    for (const auto& group : m_db.groups()) m_groupFilter->addItem(group, group);
    const int index = m_groupFilter->findData(current); m_groupFilter->setCurrentIndex(index < 0 ? 0 : index);
}

void MainWindow::applyFilter()
{
    if (!m_model) return;
    if (!cleanModel()) {
        const QSignalBlocker a(m_search), b(m_groupFilter);
        m_search->setText(m_appliedSearch);
        m_groupFilter->setCurrentIndex(qMax(0, m_groupFilter->findData(m_appliedGroup))); return;
    }
    QStringList conditions;
    const QString text = m_search->text().trimmed();
    if (!text.isEmpty()) {
        QString safe = text; safe.replace('!', "!!").replace('%', "!%").replace('_', "!_").replace('\'', "''");
        conditions << QStringLiteral("name LIKE '%%1%' ESCAPE '!'").arg(safe);
    }
    if (m_groupFilter->currentIndex() > 0) {
        QString safe = m_groupFilter->currentData().toString(); safe.replace('\'', "''");
        conditions << QStringLiteral("grp = '%1'").arg(safe);
    }
    m_model->setFilter(conditions.join(" AND "));
    if (!m_model->select()) { warn(m_model->lastError().text()); return; }
    m_appliedSearch = m_search->text(); m_appliedGroup = m_groupFilter->currentData();
    log(QStringLiteral("[FILTER] %1").arg(m_model->filter().isEmpty() ? QStringLiteral("снят") : m_model->filter()));
    refreshStatus();
}

void MainWindow::reload() { refreshGroups(); applyFilter(); m_view->setSortingEnabled(true); refreshStatus(); }

void MainWindow::addContact()
{
    if (!cleanModel()) return;
    QDialog dialog(this); dialog.setObjectName("contactDialog"); dialog.setWindowTitle(QStringLiteral("Новый контакт"));
    QFormLayout form(&dialog);
    QLineEdit name, phone, email, group; name.setObjectName("nameEdit"); phone.setObjectName("phoneEdit");
    email.setObjectName("emailEdit"); group.setObjectName("groupEdit"); group.setText(QStringLiteral("Общие"));
    form.addRow(QStringLiteral("Имя:"), &name); form.addRow(QStringLiteral("Телефон:"), &phone);
    form.addRow(QStringLiteral("Почта:"), &email); form.addRow(QStringLiteral("Группа:"), &group);
    QDialogButtonBox buttons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel); form.addRow(&buttons);
    connect(&buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) return;
    if (name.text().trimmed().isEmpty() || phone.text().trimmed().isEmpty()) { warn(QStringLiteral("Имя и телефон обязательны")); return; }
    QSqlQuery query(m_db.connection());
    if (!query.prepare("INSERT INTO contacts(name,phone,email,grp) VALUES(?,?,?,?)")) { warn(query.lastError().text()); return; }
    query.bindValue(0, name.text().trimmed()); query.bindValue(1, phone.text().trimmed());
    query.bindValue(2, email.text().trimmed()); query.bindValue(3, group.text().trimmed().isEmpty() ? QStringLiteral("Общие") : group.text().trimmed());
    if (!query.exec()) {
        warn(query.lastError().text().contains("UNIQUE", Qt::CaseInsensitive) ? QStringLiteral("Такой телефон уже есть в книге") : query.lastError().text()); return;
    }
    log(QStringLiteral("[INSERT] добавлен контакт %1, код %2").arg(name.text(), query.lastInsertId().toString())); reload();
}

bool MainWindow::saveChanges()
{
    auto db = m_db.connection();
    if (!db.transaction()) { warn(db.lastError().text()); return false; }
    QString error;
    if (!m_model->submitAll()) error = m_model->lastError().text();
    else if (!db.commit()) error = db.lastError().text();
    if (!error.isEmpty()) {
        if (!db.rollback()) error += QStringLiteral("; откат: %1").arg(db.lastError().text());
        m_model->revertAll(); m_model->select(); m_view->setSortingEnabled(true); refreshStatus();
        warn(QStringLiteral("Изменения не сохранены: %1").arg(error)); return false;
    }
    return true;
}

void MainWindow::removeSelected()
{
    if (!cleanModel()) return;
    const auto selected = m_view->selectionModel()->selectedRows();
    if (selected.isEmpty()) { warn(QStringLiteral("Выделите хотя бы одну строку")); return; }
    if (QMessageBox::question(this, QStringLiteral("Удаление"), QStringLiteral("Удалить выделенные строки: %1?").arg(selected.size()),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
    QList<int> rows; for (const auto& index : selected) rows.append(index.row());
    std::sort(rows.begin(), rows.end(), std::greater<int>());
    for (int row : rows) if (!m_model->removeRow(row)) { warn(m_model->lastError().text()); m_model->revertAll(); return; }
    if (!saveChanges()) return;
    log(QStringLiteral("[DELETE] удалено строк: %1").arg(rows.size())); reload();
}

void MainWindow::submitChanges()
{
    if (!m_model) return;
    m_view->setFocus();
    if (!m_model->isDirty()) { log(QStringLiteral("[SUBMIT] несохранённых правок нет")); return; }
    if (saveChanges()) { log(QStringLiteral("[SUBMIT] правки записаны в базу")); reload(); }
}

void MainWindow::revertChanges()
{
    if (!m_model) return;
    m_model->revertAll(); m_model->select(); log(QStringLiteral("[REVERT] правки отменены")); reload();
}

void MainWindow::refresh() { if (cleanModel()) { reload(); log(QStringLiteral("[SELECT] данные перечитаны")); } }

void MainWindow::bulkInsertDemo()
{
    if (!cleanModel()) return;
    const int before = m_db.contactCount();
    const QString suffix = QString::number(QDateTime::currentMSecsSinceEpoch() + (++m_demoSerial)).right(7);
    QString error;
    if (!m_db.bulkInsert({ {QStringLiteral("Пакетов Первый"),"+7910" + suffix,"one@example.com",QStringLiteral("Пакет")},
        {QStringLiteral("Пакетов Второй"),"+7911" + suffix,"two@example.com",QStringLiteral("Пакет")},
        {QStringLiteral("Пакетов Третий"),"+7912" + suffix,"three@example.com",QStringLiteral("Пакет")} }, &error)) {
        warn(error); return;
    }
    reload(); log(QStringLiteral("[TRANSACTION] пакет зафиксирован: было %1, стало %2").arg(before).arg(m_db.contactCount()));
}

void MainWindow::rollbackDemo()
{
    if (!cleanModel()) return;
    const QString existing = m_db.firstPhone();
    if (existing.isEmpty()) { warn(QStringLiteral("В базе нет контактов для демонстрации")); return; }
    const int before = m_db.contactCount();
    const QString suffix = QString::number(QDateTime::currentMSecsSinceEpoch() + (++m_demoSerial)).right(7);
    QString error;
    const bool ok = m_db.bulkInsert({ {QStringLiteral("Откатов Первый"),"+7920" + suffix,"r1@example.com",QStringLiteral("Откат")},
        {QStringLiteral("Откатов Второй"),"+7921" + suffix,"r2@example.com",QStringLiteral("Откат")},
        {QStringLiteral("Дубликат"),existing,"dup@example.com",QStringLiteral("Откат")} }, &error);
    reload();
    log(QStringLiteral("[ROLLBACK] %1").arg(ok ? QStringLiteral("неожиданная фиксация") : error));
    log(QStringLiteral("[ROLLBACK] строк было %1, стало %2").arg(before).arg(m_db.contactCount()));
}

void MainWindow::missingTableDemo()
{
    if (!m_model) return;
    QSqlQuery query(m_db.connection());
    if (!query.exec("SELECT * FROM no_such_table")) {
        const auto error = query.lastError(); log(QStringLiteral("[SCHEMA] тип %1: %2").arg(int(error.type())).arg(error.text()));
        QMessageBox::information(this, QStringLiteral("Ошибка схемы"), error.text());
    }
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    m_view->setFocus();
    if (m_model && m_model->isDirty()) {
        const auto answer = QMessageBox::question(this, QStringLiteral("Несохранённые правки"), QStringLiteral("Сохранить изменения перед закрытием?"),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
        if (answer == QMessageBox::Cancel || (answer == QMessageBox::Save && !saveChanges())) { event->ignore(); return; }
    }
    event->accept();
}