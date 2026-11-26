#include "mainwindow.h"
#include "managementpage.h"
#include "ui_mainwindow.h"

#include <QDataWidgetMapper>
#include <QHeaderView>
#include <QMessageBox>
#include <QStandardItemModel>
#include <QStatusBar>
#include <QStyledItemDelegate>
#include <QToolBar>

namespace {
enum DraftField { PatientId, PatientName, IdCard, Sex, BirthDate, Height, Weight, Mobile, CreatedAt };

class PatientEditorDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void setEditorData(QWidget *editor, const QModelIndex &index) const override
    {
        if (auto *sex = qobject_cast<QComboBox *>(editor)) {
            sex->setCurrentIndex(sex->findData(index.data(Qt::EditRole)));
            return;
        }
        QStyledItemDelegate::setEditorData(editor, index);
    }

    void setModelData(QWidget *editor, QAbstractItemModel *model,
                      const QModelIndex &index) const override
    {
        if (auto *sex = qobject_cast<QComboBox *>(editor)) {
            model->setData(index, sex->currentData());
            return;
        }
        QStyledItemDelegate::setModelData(editor, model, index);
    }
};
}

MainWindow::MainWindow(ClinicDatabase &database, QWidget *parent)
    : QMainWindow(parent)
    , database(database)
    , ui(std::make_unique<Ui::MainWindow>())
    , patients(new PatientModel)
{
    patients->setParent(this);
    ui->setupUi(this);
    for (auto *label : {ui->welcomeUser, ui->loginFeedback, ui->editFeedback, ui->tableStatus})
        label->setTextFormat(Qt::PlainText);
    setMinimumSize(950, 725);
    statusBar()->setSizeGripEnabled(false);
    statusBar()->addPermanentWidget(new QLabel(tr("开发者  龙智森  ·  学号 2024414290224"), this));
    createToolBars();
    configureEditor();
    configureManagement();

    auto *table = ui->patientTable;
    table->setModel(patients);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setAlternatingRowColors(true);
    table->setWordWrap(false);
    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize(40);
    table->horizontalHeader()->setStretchLastSection(true);

    connect(table->selectionModel(), &QItemSelectionModel::selectionChanged, this, &MainWindow::updateSelection);
    connect(table, &QTableView::doubleClicked, this, [this] { editPatient(false); });
    connect(ui->loginButton, &QPushButton::clicked, this, &MainWindow::login);
    connect(ui->password, &QLineEdit::returnPressed, this, &MainWindow::login);
    connect(ui->username, &QLineEdit::returnPressed, ui->password, qOverload<>(&QLineEdit::setFocus));
    connect(ui->patientButton, &QPushButton::clicked, this, [this] {
        showPage(ui->tablePage);
        refresh();
    });
    connect(ui->cancelButton, &QPushButton::clicked, this, [this] { showPage(ui->tablePage); });
    connect(ui->saveButton, &QPushButton::clicked, this, &MainWindow::savePatient);
    showPage(ui->loginPage);
}

MainWindow::~MainWindow() = default;

void MainWindow::createToolBars()
{
    auto *navigation = addToolBar(tr("页面导航"));
    navigation->setMovable(false);
    navigation->setFloatable(false);
    backAction = navigation->addAction(tr("返回"));
    auto *brand = new QLabel(tr("医院诊疗信息管理系统"), navigation);
    brand->setObjectName("brand");
    brand->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    navigation->addWidget(brand);
    logoutAction = navigation->addAction(tr("退出登录"));
    connect(backAction, &QAction::triggered, this, [this] {
        showPage(ui->pages->currentWidget() == ui->editPage ? ui->tablePage : ui->welcomePage);
    });
    connect(logoutAction, &QAction::triggered, this, &MainWindow::logout);

    addToolBarBreak();
    patientTools = addToolBar(tr("患者操作"));
    patientTools->setObjectName("patientTools");
    patientTools->setMovable(false);
    patientTools->setFloatable(false);
    searchInput = new QLineEdit(patientTools);
    searchInput->setObjectName("searchInput");
    searchInput->setPlaceholderText(tr("搜索姓名、身份证号或手机号"));
    searchInput->setAccessibleName(tr("患者查询关键词"));
    searchInput->setMinimumWidth(250);
    searchInput->setMaximumWidth(350);
    searchInput->setMaxLength(80);
    searchInput->setClearButtonEnabled(true);
    patientTools->addWidget(searchInput);
    const auto search = [this] {
        keyword = searchInput->text().trimmed();
        refresh();
    };
    connect(patientTools->addAction(tr("查询")), &QAction::triggered, this, search);
    connect(searchInput, &QLineEdit::returnPressed, this, search);
    connect(patientTools->addAction(tr("查看全部")), &QAction::triggered, this, [this, search] {
        searchInput->clear();
        search();
    });
    patientTools->addSeparator();
    connect(patientTools->addAction(tr("新增患者")), &QAction::triggered, this, [this] { editPatient(true); });
    editAction = patientTools->addAction(tr("修改"));
    editAction->setObjectName("editAction");
    deleteAction = patientTools->addAction(tr("删除"));
    deleteAction->setObjectName("deleteAction");
    connect(editAction, &QAction::triggered, this, [this] { editPatient(false); });
    connect(deleteAction, &QAction::triggered, this, &MainWindow::deletePatient);
}

void MainWindow::configureEditor()
{
    ui->sex->addItem(tr("请选择"), 0);
    ui->sex->addItem(tr("男"), 1);
    ui->sex->addItem(tr("女"), 2);
    ui->height->setRange(0.0, 300.0);
    ui->weight->setRange(0.0, 500.0);
    for (auto *box : {ui->height, ui->weight}) {
        box->setDecimals(1);
        box->setSpecialValueText(tr("未填写"));
    }
    ui->editFeedback->setWordWrap(true);

    draft = new QStandardItemModel(1, 9, this);
    mapper = new QDataWidgetMapper(this);
    mapper->setModel(draft);
    mapper->setItemDelegate(new PatientEditorDelegate(mapper));
    mapper->setSubmitPolicy(QDataWidgetMapper::ManualSubmit);
    mapper->addMapping(ui->patientId, PatientId);
    mapper->addMapping(ui->patientName, PatientName);
    mapper->addMapping(ui->idCard, IdCard);
    mapper->addMapping(ui->sex, Sex);
    mapper->addMapping(ui->birthDate, BirthDate);
    mapper->addMapping(ui->height, Height, "value");
    mapper->addMapping(ui->weight, Weight, "value");
    mapper->addMapping(ui->mobile, Mobile);
    mapper->addMapping(ui->createdAt, CreatedAt);
}

void MainWindow::configureManagement()
{
    using Table = ClinicDatabase::ManagementTable;
    const std::array sections{Table::Doctors, Table::Departments, Table::History};
    const std::array buttons{ui->doctorButton, ui->departmentButton, ui->historyButton};
    for (size_t i = 0; i < sections.size(); ++i) {
        auto *page = new ManagementPage(database, sections[i], ui->pages);
        managementPages[i] = page;
        ui->pages->addWidget(page);
        connect(buttons[i], &QPushButton::clicked, this, [this, page] {
            showPage(page);
            page->refresh();
        });
    }
}

void MainWindow::showPage(QWidget *page)
{
    ui->pages->setCurrentWidget(page);
    patientTools->setVisible(page == ui->tablePage);
    backAction->setVisible(page != ui->loginPage && page != ui->welcomePage);
    logoutAction->setVisible(page != ui->loginPage);
    updateSelection();
    if (page == ui->loginPage)
        ui->username->setFocus();
}

void MainWindow::login()
{
    if (ui->username->text().trimmed().isEmpty() || ui->password->text().isEmpty()) {
        ui->loginFeedback->setText(tr("请输入用户名和密码。"));
        return;
    }
    QString fullName;
    QString error;
    const auto result = database.authenticate(ui->username->text(), ui->password->text(), fullName, error);
    ui->password->clear();
    if (result == ClinicDatabase::LoginResult::Accepted) {
        ui->loginFeedback->clear();
        ui->welcomeUser->setText(tr("%1，您好。").arg(fullName));
        showPage(ui->welcomePage);
    } else {
        ui->loginFeedback->setText(result == ClinicDatabase::LoginResult::Rejected
            ? tr("用户名或密码错误。") : tr("登录查询失败（%1）").arg(error));
        ui->password->setFocus();
    }
}

void MainWindow::logout()
{
    QString error;
    const bool logged = database.endSession(error);
    for (auto *page : managementPages)
        page->clear();
    patients->clear();
    keyword.clear();
    searchInput->clear();
    ui->password->clear();
    ui->username->clear();
    ui->loginFeedback->clear();
    ui->welcomeUser->clear();
    showPage(ui->loginPage);
    if (!logged)
        ui->loginFeedback->setText(error);
}

void MainWindow::refresh(const QString &message)
{
    QString error;
    if (!patients->reload(database.connection(), keyword, error)) {
        ui->tableStatus->setText(tr("患者列表加载失败。"));
        QMessageBox::warning(this, tr("查询失败"), message.isEmpty() ? error : message + "\n" + error);
        updateSelection();
        return;
    }

    auto *table = ui->patientTable;
    table->hideColumn(PatientModel::Id);
    table->horizontalHeader()->setSectionResizeMode(PatientModel::Name, QHeaderView::Stretch);
    for (int column : {PatientModel::Sex, PatientModel::BirthDate, PatientModel::Age, PatientModel::Height,
                       PatientModel::Weight, PatientModel::Mobile, PatientModel::IdCard, PatientModel::CreatedAt}) {
        table->horizontalHeader()->setSectionResizeMode(column, QHeaderView::ResizeToContents);
    }
    table->clearSelection();
    table->setCurrentIndex({});

    QString summary = tr("共 %1 条记录").arg(patients->rowCount());
    if (patients->rowCount() == 0)
        summary = keyword.isEmpty() ? tr("暂无患者记录，可点击“新增患者”。")
                                    : tr("未找到匹配的患者，可更换关键词或查看全部。");
    if (!keyword.isEmpty())
        summary = tr("查询「%1」  ·  %2").arg(keyword, summary);
    ui->tableStatus->setText(message.isEmpty() ? summary : message + QStringLiteral("  ·  ") + summary);
    updateSelection();
}

void MainWindow::updateSelection()
{
    const bool selected = ui->pages->currentWidget() == ui->tablePage
        && ui->patientTable->selectionModel()->hasSelection();
    editAction->setEnabled(selected);
    deleteAction->setEnabled(selected);
}

void MainWindow::editPatient(bool adding)
{
    Patient patient;
    if (!adding) {
        const auto rows = ui->patientTable->selectionModel()->selectedRows();
        if (rows.isEmpty())
            return;
        patient = patients->patientAt(rows.first().row());
    }
    ui->editTitle->setText(adding ? tr("新增患者") : tr("修改患者"));
    ui->editFeedback->clear();
    ui->patientId->setPlaceholderText(tr("保存时自动生成"));
    ui->createdAt->setPlaceholderText(tr("保存时自动生成"));
    const QList<QVariant> values{patient.id, patient.name, patient.idCard, patient.sex,
        patient.birthDate.toString(Qt::ISODate), patient.height.value_or(0.0),
        patient.weight.value_or(0.0), patient.mobile, patient.createdAt};
    for (int column = 0; column < values.size(); ++column)
        draft->setData(draft->index(0, column), values.at(column));
    mapper->toFirst();
    showPage(ui->editPage);
    ui->patientName->setFocus();
}

void MainWindow::savePatient()
{
    if (ui->pages->currentWidget() != ui->editPage)
        return;
    if (!mapper->submit()) {
        ui->editFeedback->setText(tr("表单提交失败，请检查字段。"));
        return;
    }
    const auto value = [this](int field) { return draft->index(0, field).data(Qt::EditRole); };
    Patient patient;
    patient.id = value(PatientId).toString();
    patient.name = value(PatientName).toString();
    patient.idCard = value(IdCard).toString();
    patient.sex = value(Sex).toInt();
    const QString birthDate = value(BirthDate).toString().trimmed();
    patient.birthDate = QDate::fromString(birthDate, Qt::ISODate);
    if (patient.birthDate.toString(Qt::ISODate) != birthDate)
        patient.birthDate = {};
    if (value(Height).toDouble() != 0.0)
        patient.height = value(Height).toDouble();
    if (value(Weight).toDouble() != 0.0)
        patient.weight = value(Weight).toDouble();
    patient.mobile = value(Mobile).toString();
    patient.createdAt = value(CreatedAt).toString();

    QString error;
    const bool adding = patient.id.isEmpty();
    if (!database.save(patient, error)) {
        ui->editFeedback->setText(error);
        return;
    }
    keyword.clear();
    searchInput->clear();
    showPage(ui->tablePage);
    refresh(adding ? tr("已新增「%1」").arg(patient.name) : tr("已保存「%1」的修改").arg(patient.name));
    for (int row = 0; row < patients->rowCount(); ++row) {
        if (patients->index(row, PatientModel::Id).data().toString() == patient.id) {
            ui->patientTable->selectRow(row);
            ui->patientTable->scrollTo(patients->index(row, PatientModel::Name));
            break;
        }
    }
}

void MainWindow::deletePatient()
{
    const auto rows = ui->patientTable->selectionModel()->selectedRows();
    if (rows.isEmpty())
        return;
    const Patient patient = patients->patientAt(rows.first().row());
    QMessageBox dialog(QMessageBox::Question, tr("确认删除"),
        tr("确定删除患者「%1」的记录吗？").arg(patient.name), QMessageBox::NoButton, this);
    dialog.setTextFormat(Qt::PlainText);
    auto *confirm = dialog.addButton(tr("删除"), QMessageBox::DestructiveRole);
    auto *cancel = dialog.addButton(tr("取消"), QMessageBox::RejectRole);
    dialog.setDefaultButton(cancel);
    dialog.setEscapeButton(cancel);
    dialog.exec();
    if (dialog.clickedButton() != confirm)
        return;

    QString error;
    if (!database.remove(patient.id, error)) {
        QMessageBox::warning(this, tr("删除失败"), error);
        refresh();
        return;
    }
    refresh(tr("已删除「%1」").arg(patient.name));
}
