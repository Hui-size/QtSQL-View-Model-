#pragma once

#include "database.h"

#include <QWidget>

class QLabel;
class QLineEdit;
class QPushButton;
class QTableView;

class ManagementPage : public QWidget {
    Q_OBJECT
public:
    ManagementPage(ClinicDatabase &database, ClinicDatabase::ManagementTable section,
                   QWidget *parent = nullptr);
    void refresh(const QString &message = {});
    void clear();

private:
    void edit(bool adding);
    void removeSelected();

    ClinicDatabase &database;
    ClinicDatabase::ManagementTable section;
    QString title;
    QStringList columns;
    QSqlQueryModel *model;
    QTableView *table;
    QLineEdit *search;
    QLabel *status;
};
