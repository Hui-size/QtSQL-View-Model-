#pragma once

#include "database.h"

#include <QMainWindow>
#include <array>
#include <memory>

class QAction;
class ManagementPage;
class QDataWidgetMapper;
class QLineEdit;
class QStandardItemModel;
class QToolBar;
class QWidget;

namespace Ui { class MainWindow; }

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(ClinicDatabase &database, QWidget *parent = nullptr);
    ~MainWindow() override;

private:
    void showPage(QWidget *page);
    void createToolBars();
    void configureEditor();
    void configureManagement();
    void login();
    void logout();
    void refresh(const QString &message = {});
    void updateSelection();
    void editPatient(bool adding);
    void savePatient();
    void deletePatient();

    ClinicDatabase &database;
    std::unique_ptr<Ui::MainWindow> ui;
    PatientModel *patients;
    std::array<ManagementPage *, 3> managementPages{};
    QStandardItemModel *draft = nullptr;
    QDataWidgetMapper *mapper = nullptr;
    QToolBar *patientTools = nullptr;
    QAction *backAction = nullptr;
    QAction *logoutAction = nullptr;
    QAction *editAction = nullptr;
    QAction *deleteAction = nullptr;
    QLineEdit *searchInput = nullptr;
    QString keyword;
};
