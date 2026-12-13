#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QWidget>
#include <QVariant>
#include "database.h"

class QSqlTableModel;
class QTableView;
class QLineEdit;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class QCloseEvent;

class MainWindow : public QWidget
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;
protected:
    void closeEvent(QCloseEvent* event) override;
private slots:
    void addContact();
    void removeSelected();
    void submitChanges();
    void revertChanges();
    void refresh();
    void applyFilter();
    void bulkInsertDemo();
    void rollbackDemo();
    void missingTableDemo();
private:
    bool cleanModel();
    bool saveChanges();
    void reload();
    void refreshGroups();
    void refreshStatus();
    void log(const QString& text);
    void warn(const QString& text);

    Database m_db;
    QSqlTableModel* m_model = nullptr;
    QTableView* m_view;
    QLineEdit* m_search;
    QComboBox* m_groupFilter;
    QLabel* m_status;
    QPlainTextEdit* m_log;
    QString m_appliedSearch;
    QVariant m_appliedGroup;
    int m_demoSerial = 0;
};

#endif