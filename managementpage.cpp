#include "managementpage.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSqlError>
#include <QTableView>
#include <QVBoxLayout>

using Table = ClinicDatabase::ManagementTable;

namespace {
enum DoctorColumn { DoctorId, EmployeeNo, DoctorName, DepartmentName, DepartmentId };
enum DepartmentColumn { DeptId, DeptName };
}

ManagementPage::ManagementPage(ClinicDatabase &database, Table section, QWidget *parent)
    : QWidget(parent), database(database), section(section), model(new QSqlQueryModel(this)),
      table(new QTableView(this)), search(new QLineEdit(this)), status(new QLabel(this))
{
    QString prompt;
    switch (section) {
    case Table::Departments:
        title = tr("科室");
        columns = {tr("编号"), tr("科室名称")};
        prompt = tr("搜索科室名称");
        setObjectName("departmentPage");
        break;
    case Table::Doctors:
        title = tr("医生");
        columns = {tr("编号"), tr("工号"), tr("姓名"), tr("所属科室"), tr("科室编号")};
        prompt = tr("搜索工号、姓名或科室");
        setObjectName("doctorPage");
        break;
    case Table::History:
        title = tr("操作记录");
        columns = {tr("操作时间"), tr("用户名"), tr("操作"), tr("模块"), tr("记录编号")};
        prompt = tr("搜索用户名、操作、模块或日期");
        setObjectName("historyPage");
        break;
    }

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(14);
    auto *heading = new QLabel(section == Table::History ? title : tr("%1信息").arg(title), this);
    heading->setObjectName("tableTitle");
    layout->addWidget(heading);

    auto *controls = new QHBoxLayout;
    search->setObjectName("managementSearch");
    search->setAccessibleName(prompt);
    search->setPlaceholderText(prompt);
    search->setClearButtonEnabled(true);
    search->setMaxLength(80);
    controls->addWidget(search, 1);

    auto *find = new QPushButton(tr("查询"), this);
    find->setObjectName("managementFind");
    auto *all = new QPushButton(tr("查看全部"), this);
    controls->addWidget(find);
    controls->addWidget(all);
    connect(search, &QLineEdit::returnPressed, this, [this] { refresh(); });
    connect(find, &QPushButton::clicked, this, [this] { refresh(); });
    connect(all, &QPushButton::clicked, this, [this] {
        search->clear();
        refresh();
    });

    table->setObjectName("managementTable");
    table->setModel(model);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setAlternatingRowColors(true);
    table->setWordWrap(false);
    table->verticalHeader()->hide();
    table->verticalHeader()->setDefaultSectionSize(40);
    table->horizontalHeader()->setStretchLastSection(true);

    if (section != Table::History) {
        auto *add = new QPushButton(tr("新增%1").arg(title), this);
        add->setObjectName("managementAdd");
        auto *editButton = new QPushButton(tr("修改"), this);
        editButton->setObjectName("managementEdit");
        auto *removeButton = new QPushButton(tr("删除"), this);
        removeButton->setObjectName("managementDelete");
        for (auto *button : {add, editButton, removeButton})
            controls->addWidget(button);
        editButton->setEnabled(false);
        removeButton->setEnabled(false);
        connect(table->selectionModel(), &QItemSelectionModel::selectionChanged, this,
                [this, editButton, removeButton] {
            const bool selected = table->selectionModel()->hasSelection();
            editButton->setEnabled(selected);
            removeButton->setEnabled(selected);
        });
        connect(add, &QPushButton::clicked, this, [this] { edit(true); });
        connect(editButton, &QPushButton::clicked, this, [this] { edit(false); });
        connect(table, &QTableView::doubleClicked, this, [this] { edit(false); });
        connect(removeButton, &QPushButton::clicked, this, &ManagementPage::removeSelected);
    }

    layout->addLayout(controls);
    layout->addWidget(table, 1);
    status->setObjectName("managementStatus");
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    layout->addWidget(status);
}

void ManagementPage::refresh(const QString &message)
{
    auto query = database.managementQuery(section, search->text().trimmed());
    const QSqlError queryError = query.lastError();
    if (!queryError.isValid()) {
        model->setQuery(std::move(query));
        while (model->canFetchMore())
            model->fetchMore();
    }
    const QSqlError failure = queryError.isValid() ? queryError : model->lastError();
    if (failure.isValid()) {
        const QString error = failure.text();
        model->clear();
        status->setText(tr("%1加载失败（%2）").arg(title, error));
        return;
    }
    for (int column = 0; column < columns.size(); ++column)
        model->setHeaderData(column, Qt::Horizontal, columns.at(column));
    if (section != Table::History)
        table->hideColumn(0);
    if (section == Table::Doctors)
        table->hideColumn(DepartmentId);
    auto *header = table->horizontalHeader();
    header->setSectionResizeMode(QHeaderView::Stretch);
    if (section == Table::History) {
        for (int column = 0; column < columns.size() - 1; ++column)
            header->setSectionResizeMode(column, QHeaderView::ResizeToContents);
    }
    table->clearSelection();
    table->setCurrentIndex({});
    const QString summary = model->rowCount() == 0 ? tr("没有符合条件的记录。")
                                                 : tr("共 %1 条记录").arg(model->rowCount());
    status->setText(message.isEmpty() ? summary : message + QStringLiteral("  ·  ") + summary);
}

void ManagementPage::clear()
{
    search->clear();
    model->clear();
    status->clear();
}

void ManagementPage::edit(bool adding)
{
    const auto selected = table->selectionModel()->selectedRows();
    if (!adding && selected.isEmpty())
        return;

    const bool doctor = section == Table::Doctors;
    const int row = adding ? -1 : selected.first().row();
    const auto value = [this, row](int column) {
        return model->index(row, column).data().toString();
    };
    const QString id = value(0);
    QDialog dialog(this);
    dialog.setObjectName("managementEditor");
    dialog.setWindowTitle(adding ? tr("新增%1").arg(title) : tr("修改%1").arg(title));
    dialog.setMinimumWidth(440);
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    auto *name = new QLineEdit(value(doctor ? int(DoctorName) : int(DeptName)), &dialog);
    name->setObjectName("managementName");
    name->setMaxLength(40);
    QLineEdit *employee = nullptr;
    QComboBox *department = nullptr;
    if (doctor) {
        employee = new QLineEdit(value(EmployeeNo), &dialog);
        employee->setObjectName("managementEmployeeNo");
        employee->setMaxLength(20);
        form->addRow(tr("工号"), employee);
    }
    form->addRow(doctor ? tr("姓名") : tr("科室名称"), name);
    if (doctor) {
        auto departments = database.managementQuery(Table::Departments, {});
        if (departments.lastError().isValid()) {
            status->setText(tr("科室读取失败（%1）").arg(departments.lastError().text()));
            return;
        }
        department = new QComboBox(&dialog);
        department->setObjectName("managementDepartment");
        department->addItem(tr("请选择科室"), QString());
        while (departments.next())
            department->addItem(departments.value(DeptName).toString(), departments.value(DeptId));
        if (departments.lastError().isValid()) {
            status->setText(tr("科室读取失败（%1）").arg(departments.lastError().text()));
            return;
        }
        if (department->count() == 1) {
            status->setText(tr("请先在科室管理中新增科室。"));
            return;
        }
        department->setCurrentIndex(qMax(0, department->findData(value(DepartmentId))));
        form->addRow(tr("所属科室"), department);
    }
    layout->addLayout(form);
    auto *feedback = new QLabel(&dialog);
    feedback->setObjectName("editFeedback");
    feedback->setWordWrap(true);
    feedback->setTextFormat(Qt::PlainText);
    layout->addWidget(feedback);
    auto *buttons = new QDialogButtonBox(&dialog);
    auto *save = buttons->addButton(tr("保存"), QDialogButtonBox::AcceptRole);
    save->setObjectName("managementSave");
    buttons->addButton(tr("取消"), QDialogButtonBox::RejectRole);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        QString error;
        const bool saved = doctor
            ? database.saveDoctor(id, employee->text(), name->text(), department->currentData().toString(), error)
            : database.saveDepartment(id, name->text(), error);
        if (saved)
            dialog.accept();
        else
            feedback->setText(error);
    });
    if (dialog.exec() == QDialog::Accepted) {
        search->clear();
        refresh(adding ? tr("已新增%1").arg(title) : tr("已保存%1修改").arg(title));
    }
}

void ManagementPage::removeSelected()
{
    const auto selected = table->selectionModel()->selectedRows();
    if (selected.isEmpty())
        return;
    const int row = selected.first().row();
    const bool doctor = section == Table::Doctors;
    const QString id = model->index(row, 0).data().toString();
    const QString name = model->index(row, doctor ? int(DoctorName) : int(DeptName)).data().toString();
    QMessageBox dialog(QMessageBox::Question, tr("确认删除"), tr("确定删除「%1」吗？").arg(name),
                       QMessageBox::NoButton, this);
    dialog.setTextFormat(Qt::PlainText);
    auto *remove = dialog.addButton(tr("删除"), QMessageBox::DestructiveRole);
    auto *cancel = dialog.addButton(tr("取消"), QMessageBox::RejectRole);
    dialog.setDefaultButton(cancel);
    dialog.setEscapeButton(cancel);
    dialog.exec();
    if (dialog.clickedButton() != remove)
        return;

    QString error;
    const bool deleted = doctor ? database.removeDoctor(id, error) : database.removeDepartment(id, error);
    if (deleted)
        refresh(tr("已删除%1").arg(title));
    else
        status->setText(error);
}
