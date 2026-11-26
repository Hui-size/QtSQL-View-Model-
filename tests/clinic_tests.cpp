#include "database.h"
#include "mainwindow.h"

#include <QComboBox>
#include <QDir>
#include <QDialog>
#include <functional>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSqlQuery>
#include <QStackedWidget>
#include <QTableView>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

namespace {
template<class T>
T *widget(QObject &window, const char *name)
{
    auto *result = window.findChild<T *>(QString::fromLatin1(name));
    Q_ASSERT(result);
    return result;
}

QAction *action(MainWindow &window, const QString &text)
{
    for (auto *candidate : window.findChildren<QAction *>()) {
        if (candidate->text() == text)
            return candidate;
    }
    qFatal("Missing action: %s", qPrintable(text));
    return nullptr;
}

QVariant scalar(const QSqlDatabase &db, const QString &sql)
{
    QSqlQuery query(db);
    if (!query.exec(sql) || !query.next())
        qFatal("Failed verification query: %s", qPrintable(sql));
    return query.value(0);
}
}

class ClinicTests : public QObject {
    Q_OBJECT

private slots:
    void connectionFailure()
    {
        QTemporaryDir temp(QDir::tempPath() + "/clinic-test-XXXXXX");
        QVERIFY(temp.isValid());
        ClinicDatabase clinic;
        QString error;
        QVERIFY(!clinic.open(temp.filePath("missing/fail.sqlite"), error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!clinic.connection().isOpen());
    }

    void workflow()
    {
        QTemporaryDir temp(QDir::tempPath() + "/clinic-test-XXXXXX");
        QVERIFY(temp.isValid());
        const QString path = temp.filePath("clinic.sqlite");
        ClinicDatabase clinic;
        ClinicDatabase observer;
        QString error;
        QVERIFY2(clinic.open(path, error), qPrintable(error));
        QVERIFY2(observer.open(path, error), qPrintable(error));
        const auto db = observer.connection();
        QCOMPARE(scalar(db, "SELECT COUNT(*) FROM Patient").toInt(), 3);

        MainWindow window(clinic);
        QFile style(":/clinic/clinic.qss");
        if (style.open(QIODevice::ReadOnly))
            qApp->setStyleSheet(QString::fromUtf8(style.readAll()));
        window.show();
        auto *stack = widget<QStackedWidget>(window, "pages");
        const auto screenshot = [&](const QString &name) {
            const QString dir = qEnvironmentVariable("CLINIC_QA_DIR");
            if (!dir.isEmpty()) {
                QApplication::processEvents();
                QVERIFY(window.grab().save(QDir(dir).filePath(name + ".png")));
            }
        };
        const auto click = [&](const char *name) {
            QTest::mouseClick(widget<QPushButton>(window, name), Qt::LeftButton);
        };
        const auto field = [&](const char *name) { return widget<QLineEdit>(window, name); };
        const auto label = [&](const char *name) { return widget<QLabel>(window, name)->text(); };
        auto *table = widget<QTableView>(window, "patientTable");
        auto *model = table->model();
        const auto search = [&](const QString &term) {
            field("searchInput")->setText(term);
            QTest::keyClick(field("searchInput"), Qt::Key_Return);
        };

        screenshot("login");
        click("loginButton");
        QVERIFY(label("loginFeedback").contains(QStringLiteral("请输入")));
        field("username")->setText("admin");
        field("password")->setText("wrong");
        click("loginButton");
        QCOMPARE(stack->currentWidget()->objectName(), "loginPage");
        QVERIFY(label("loginFeedback").contains(QStringLiteral("错误")));
        field("password")->setText("123456");
        click("loginButton");
        QCOMPARE(stack->currentWidget()->objectName(), "welcomePage");
        click("patientButton");
        QCOMPARE(model->rowCount(), 3);
        screenshot("patients");

        search("00000000002");
        QCOMPARE(model->rowCount(), 1);
        QCOMPARE(model->index(0, PatientModel::Name).data().toString(), QStringLiteral("李明远"));
        search("%' OR 1=1 --");
        QCOMPARE(model->rowCount(), 0);
        QVERIFY(label("tableStatus").contains(QStringLiteral("未找到")));
        QVERIFY(!widget<QAction>(window, "deleteAction")->isEnabled());
        action(window, QStringLiteral("查看全部"))->trigger();

        auto *add = action(window, QStringLiteral("新增患者"));
        add->trigger();
        QCOMPARE(stack->currentWidget()->objectName(), "editPage");
        field("patientName")->setText(QStringLiteral("临时名称"));
        click("cancelButton");
        QCOMPARE(model->rowCount(), 3);
        add->trigger();
        QVERIFY(field("patientName")->text().isEmpty());
        click("saveButton");
        QVERIFY(label("editFeedback").contains(QStringLiteral("姓名")));
        field("patientName")->setText(QStringLiteral("验证患者"));
        field("idCard")->setText("000000199605160011");
        widget<QComboBox>(window, "sex")->setCurrentIndex(2);
        auto *dateEdit = field("birthDate");
        click("saveButton");
        QVERIFY(label("editFeedback").contains(QStringLiteral("出生日期")));
        QTest::keyClicks(dateEdit, "1999-06-12");
        click("saveButton");
        QCOMPARE(dateEdit->text(), "1999-06-12");
        QVERIFY(label("editFeedback").contains(QStringLiteral("已登记")));
        QCOMPARE(scalar(db, "SELECT COUNT(*) FROM Patient").toInt(), 3);

        field("idCard")->setText("00000019990612001x");
        click("saveButton");
        QCOMPARE(stack->currentWidget()->objectName(), "tablePage");
        QCOMPARE(model->rowCount(), 4);
        QCOMPARE(scalar(db, "SELECT SEX FROM Patient WHERE ID_CARD='00000019990612001X'").toInt(), 2);
        const QString id = scalar(db, "SELECT ID FROM Patient WHERE ID_CARD='00000019990612001X'").toString();
        const QString created = scalar(db, "SELECT CREATEDTIMESTAMP FROM Patient WHERE ID_CARD='00000019990612001X'").toString();
        QCOMPARE(id.size(), 36);
        QVERIFY(QDateTime::fromString(created, Qt::ISODate).isValid());
        QVERIFY(scalar(db, "SELECT HEIGHT FROM Patient WHERE ID_CARD='00000019990612001X'").isNull());

        search("00000019990612001x");
        QCOMPARE(model->rowCount(), 1);
        table->selectRow(0);
        widget<QAction>(window, "editAction")->trigger();
        QCOMPARE(field("patientId")->text(), id);
        QCOMPARE(dateEdit->text(), "1999-06-12");
        QCOMPARE(widget<QComboBox>(window, "sex")->currentData().toInt(), 2);
        for (const char *name : {"height", "weight"}) {
            auto *box = widget<QDoubleSpinBox>(window, name);
            box->setValue(160.0);
            const auto press = [box](int distanceFromRight, int y) {
                const QPoint point(box->width() - distanceFromRight, y);
                QWidget *receiver = box->childAt(point);
                if (!receiver)
                    receiver = box;
                QTest::mouseClick(receiver, Qt::LeftButton, Qt::NoModifier,
                                  receiver->mapFrom(box, point));
            };
            for (int y : {4, box->height() / 2, box->height() - 5}) {
                press(57, y);
                QCOMPARE(box->value(), 161.0);
                press(19, y);
                QCOMPARE(box->value(), 160.0);
            }
        }
        screenshot("editor");
        field("patientName")->setText(QStringLiteral("改名后的患者"));
        widget<QComboBox>(window, "sex")->setCurrentIndex(1);
        click("saveButton");
        QCOMPARE(stack->currentWidget()->objectName(), "tablePage");
        QCOMPARE(model->rowCount(), 4);
        QVERIFY(label("tableStatus").contains(QStringLiteral("已保存")));
        search(QStringLiteral("改名后的患者"));
        QCOMPARE(model->rowCount(), 1);
        QCOMPARE(model->index(0, PatientModel::Sex).data().toString(), QStringLiteral("男"));
        QCOMPARE(scalar(db, "SELECT NAME FROM Patient WHERE ID_CARD='00000019990612001X'").toString(),
                 QStringLiteral("改名后的患者"));
        QCOMPARE(scalar(db, "SELECT HEIGHT FROM Patient WHERE ID_CARD='00000019990612001X'").toDouble(), 160.0);
        QCOMPARE(scalar(db, "SELECT WEIGHT FROM Patient WHERE ID_CARD='00000019990612001X'").toDouble(), 160.0);
        QCOMPARE(scalar(db, "SELECT ID FROM Patient WHERE ID_CARD='00000019990612001X'").toString(), id);
        QCOMPARE(scalar(db, "SELECT CREATEDTIMESTAMP FROM Patient WHERE ID_CARD='00000019990612001X'").toString(), created);

        const auto answerDelete = [&](const QString &buttonText) {
            QTimer::singleShot(0, &window, [buttonText] {
                auto *modal = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                QVERIFY(modal);
                for (auto *button : modal->buttons()) {
                    if (button->text() == buttonText) {
                        button->click();
                        return;
                    }
                }
                modal->reject();
                QFAIL("Delete dialog button missing");
            });
            table->selectRow(0);
            widget<QAction>(window, "deleteAction")->trigger();
        };
        answerDelete(QStringLiteral("取消"));
        QCOMPARE(model->rowCount(), 1);
        QCOMPARE(scalar(db, "SELECT COUNT(*) FROM Patient").toInt(), 4);
        answerDelete(QStringLiteral("删除"));
        QCOMPARE(model->rowCount(), 0);
        QCOMPARE(scalar(db, "SELECT COUNT(*) FROM Patient").toInt(), 3);
        QCOMPARE(scalar(db, "PRAGMA integrity_check").toString(), "ok");

        QCOMPARE(scalar(db, "SELECT COUNT(*) FROM History WHERE ENTITY='患者'").toInt(), 3);
        action(window, QStringLiteral("退出登录"))->trigger();
        QCOMPARE(stack->currentWidget()->objectName(), "loginPage");
        QVERIFY(field("password")->text().isEmpty());
    }
    void optionalManagement()
    {
        QTemporaryDir temp(QDir::tempPath() + "/clinic-management-XXXXXX");
        QVERIFY(temp.isValid());
        const QString path = temp.filePath("clinic.sqlite");
        QString error;
        {
            ClinicDatabase fixture;
            QVERIFY2(fixture.open(path, error), qPrintable(error));
            QSqlQuery q(fixture.connection());
            // Recreate the previous release's schema without touching the delivery database.
            QVERIFY(q.exec("DROP TABLE History"));
            QVERIFY(q.exec("DROP TABLE Doctor"));
            QVERIFY(q.exec("DROP TABLE Department"));
            QVERIFY(q.exec("PRAGMA user_version = 0"));
            QVERIFY(q.exec("UPDATE Patient SET NAME='Legacy patient' WHERE MOBILEPHONE='00000000001'"));
        }

        ClinicDatabase clinic;
        ClinicDatabase observer;
        QVERIFY2(clinic.open(path, error), qPrintable(error));
        QVERIFY2(observer.open(path, error), qPrintable(error));
        auto db = observer.connection();
        QCOMPARE(scalar(db, "PRAGMA user_version").toInt(), 1);
        QCOMPARE(scalar(db, "PRAGMA foreign_keys").toInt(), 1);
        QCOMPARE(scalar(db, "SELECT NAME FROM Patient WHERE MOBILEPHONE='00000000001'").toString(), "Legacy patient");
        QCOMPARE(scalar(db, "SELECT COUNT(*) FROM User").toInt(), 1);
        QCOMPARE(scalar(db, "SELECT COUNT(*) FROM Doctor").toInt(), 3);
        QCOMPARE(scalar(db, "SELECT COUNT(*) FROM Department").toInt(), 3);
        QCOMPARE(scalar(db, "SELECT COUNT(*) FROM History").toInt(), 0);
        QVERIFY(!clinic.saveDepartment({}, "Unauthenticated", error));

        MainWindow window(clinic);
        window.show();
        auto *stack = widget<QStackedWidget>(window, "pages");
        const auto click = [](QObject &parent, const char *name) {
            QTest::mouseClick(widget<QPushButton>(parent, name), Qt::LeftButton);
        };
        widget<QLineEdit>(window, "username")->setText("admin");
        widget<QLineEdit>(window, "password")->setText("123456");
        click(window, "loginButton");
        QCOMPARE(stack->currentWidget()->objectName(), "welcomePage");
        click(window, "departmentButton");
        auto *department = stack->currentWidget();
        QCOMPARE(department->objectName(), "departmentPage");
        auto *departmentTable = widget<QTableView>(*department, "managementTable");
        const auto search = [&](QWidget &page, const QString &text) {
            widget<QLineEdit>(page, "managementSearch")->setText(text);
            click(page, "managementFind");
        };
        const auto selectFirst = [&](QTableView &view) {
            view.selectRow(0);
        };
        const auto edit = [&](QWidget &page, const char *button,
                              const std::function<void(QDialog &)> &fill) {
            QTimer::singleShot(0, &window, [fill] {
                auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
                QVERIFY(dialog);
                fill(*dialog);
            });
            click(page, button);
        };

        edit(*department, "managementAdd", [&](QDialog &dialog) {
            widget<QLineEdit>(dialog, "managementName")->setText(QStringLiteral("测试科室"));
            click(dialog, "managementSave");
            if (dialog.isVisible())
                dialog.reject();
        });
        QCOMPARE(departmentTable->model()->rowCount(), 4);
        search(*department, QStringLiteral("测试科室"));
        QCOMPARE(departmentTable->model()->rowCount(), 1);
        selectFirst(*departmentTable);
        edit(*department, "managementEdit", [&](QDialog &dialog) {
            widget<QLineEdit>(dialog, "managementName")->setText(QStringLiteral("测试门诊"));
            click(dialog, "managementSave");
            if (dialog.isVisible())
                dialog.reject();
        });
        QCOMPARE(scalar(db, "SELECT COUNT(*) FROM Department WHERE NAME='测试门诊'").toInt(), 1);
        const auto deptId = scalar(db, "SELECT ID FROM Department WHERE NAME='测试门诊'").toString();

        action(window, QStringLiteral("返回"))->trigger();
        QCOMPARE(stack->currentWidget()->objectName(), "welcomePage");
        click(window, "doctorButton");
        auto *doctor = stack->currentWidget();
        QCOMPARE(doctor->objectName(), "doctorPage");
        auto *doctorTable = widget<QTableView>(*doctor, "managementTable");
        edit(*doctor, "managementAdd", [&](QDialog &dialog) {
            widget<QLineEdit>(dialog, "managementEmployeeNo")->setText("D999");
            widget<QLineEdit>(dialog, "managementName")->setText(QStringLiteral("测试医生"));
            auto *combo = widget<QComboBox>(dialog, "managementDepartment");
            combo->setCurrentIndex(combo->findData(deptId));
            click(dialog, "managementSave");
            if (dialog.isVisible())
                dialog.reject();
        });
        QCOMPARE(doctorTable->model()->rowCount(), 4);
        search(*doctor, "d999");
        QCOMPARE(doctorTable->model()->rowCount(), 1);
        QCOMPARE(doctorTable->model()->index(0, 3).data().toString(), QStringLiteral("测试门诊"));
        selectFirst(*doctorTable);
        edit(*doctor, "managementEdit", [&](QDialog &dialog) {
            widget<QLineEdit>(dialog, "managementName")->setText(QStringLiteral("已修改医生"));
            click(dialog, "managementSave");
            if (dialog.isVisible())
                dialog.reject();
        });
        QCOMPARE(scalar(db, "SELECT NAME FROM Doctor WHERE EMPLOYEENO='D999'").toString(), QStringLiteral("已修改医生"));
        QVERIFY(!clinic.saveDoctor({}, "d999", "Duplicate", deptId, error));
        QVERIFY(error.contains(QStringLiteral("工号已使用")));

        const auto confirm = [&](QWidget &page, const QString &answer) {
            QTimer::singleShot(0, &window, [answer] {
                auto *modal = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                QVERIFY(modal);
                for (auto *button : modal->buttons()) {
                    if (button->text() == answer) {
                        button->click();
                        return;
                    }
                }
                modal->reject();
                QFAIL("Management delete button missing");
            });
            click(page, "managementDelete");
        };
        action(window, QStringLiteral("返回"))->trigger();
        click(window, "departmentButton");
        search(*department, QStringLiteral("测试门诊"));
        QCOMPARE(departmentTable->model()->rowCount(), 1);
        selectFirst(*departmentTable);
        confirm(*department, QStringLiteral("删除"));
        QVERIFY(widget<QLabel>(*department, "managementStatus")->text().contains(QStringLiteral("仍有医生")));
        QCOMPARE(scalar(db, "SELECT COUNT(*) FROM Department").toInt(), 4);

        action(window, QStringLiteral("返回"))->trigger();
        click(window, "doctorButton");
        search(*doctor, "d999");
        QCOMPARE(doctorTable->model()->rowCount(), 1);
        selectFirst(*doctorTable);
        confirm(*doctor, QStringLiteral("取消"));
        QCOMPARE(scalar(db, "SELECT COUNT(*) FROM Doctor").toInt(), 4);
        confirm(*doctor, QStringLiteral("删除"));
        QCOMPARE(doctorTable->model()->rowCount(), 0);
        QCOMPARE(scalar(db, "SELECT COUNT(*) FROM Doctor").toInt(), 3);

        action(window, QStringLiteral("返回"))->trigger();
        click(window, "departmentButton");
        search(*department, QStringLiteral("测试门诊"));
        QCOMPARE(departmentTable->model()->rowCount(), 1);
        selectFirst(*departmentTable);
        confirm(*department, QStringLiteral("删除"));
        QCOMPARE(departmentTable->model()->rowCount(), 0);
        QCOMPARE(scalar(db, "SELECT COUNT(*) FROM Department").toInt(), 3);

        {
            QSqlQuery fault(db);
            QVERIFY(fault.exec("CREATE TRIGGER history_unavailable BEFORE INSERT ON History "
                               "BEGIN SELECT RAISE(ABORT, 'simulated write failure'); END"));
            QVERIFY(!clinic.saveDepartment({}, "Rolled back", error));
            QVERIFY(error.contains(QStringLiteral("操作记录保存失败")));
            QCOMPARE(scalar(db, "SELECT COUNT(*) FROM Department").toInt(), 3);
            QCOMPARE(scalar(db, "SELECT COUNT(*) FROM History").toInt(), 7);
            QVERIFY(fault.exec("DROP TRIGGER history_unavailable"));
        }
        action(window, QStringLiteral("返回"))->trigger();
        click(window, "historyButton");
        auto *history = stack->currentWidget();
        QCOMPARE(history->objectName(), "historyPage");
        auto *historyModel = widget<QTableView>(*history, "managementTable")->model();
        QCOMPARE(historyModel->rowCount(), 7);
        search(*history, QStringLiteral("医生"));
        QCOMPARE(historyModel->rowCount(), 3);
        QCOMPARE(historyModel->index(0, 1).data().toString(), "admin");
        search(*history, "no matching record");
        QCOMPARE(historyModel->rowCount(), 0);
        action(window, QStringLiteral("退出登录"))->trigger();
        QCOMPARE(stack->currentWidget()->objectName(), "loginPage");
        QCOMPARE(scalar(db, "SELECT COUNT(*) FROM History WHERE EVENT='退出登录'").toInt(), 1);
        ClinicDatabase reopened;
        QVERIFY2(reopened.open(path, error), qPrintable(error));
        QCOMPARE(scalar(reopened.connection(), "SELECT COUNT(*) FROM History").toInt(), 8);
        QCOMPARE(scalar(db, "SELECT COUNT(*) FROM pragma_foreign_key_check").toInt(), 0);
        QCOMPARE(scalar(db, "PRAGMA integrity_check").toString(), "ok");
    }

};

QTEST_MAIN(ClinicTests)
#include "clinic_tests.moc"
