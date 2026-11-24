#include "database.h"
#include "mainwindow.h"

#include <QComboBox>
#include <QDir>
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

        action(window, QStringLiteral("退出登录"))->trigger();
        QCOMPARE(stack->currentWidget()->objectName(), "loginPage");
        QVERIFY(field("password")->text().isEmpty());
    }
};

QTEST_MAIN(ClinicTests)
#include "clinic_tests.moc"
