#include "database.h"
#include "mainwindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QFile>
#include <QFileInfo>
#include <QLibraryInfo>
#include <QMessageBox>
#include <QTranslator>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("ClinicManager"));
    QTranslator translator;
    if (translator.load("qtbase_zh_CN", QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        app.installTranslator(&translator);

    QFile style(":/clinic/clinic.qss");
    if (style.open(QIODevice::ReadOnly))
        app.setStyleSheet(QString::fromUtf8(style.readAll()));

    QCommandLineParser parser;
    parser.addHelpOption();
    const QCommandLineOption dbOption("db", "Use the specified SQLite database.", "file");
    parser.addOption(dbOption);
    parser.process(app);
    const QString defaultPath = QString::fromUtf8(CLINIC_DEFAULT_DB);
    const QString path = QFileInfo(parser.isSet(dbOption) ? parser.value(dbOption) : defaultPath).absoluteFilePath();

    ClinicDatabase database;
    QString error;
    if (!database.open(path, error)) {
        QMessageBox::critical(nullptr, QStringLiteral("数据库连接失败"),
            QStringLiteral("无法打开或初始化诊疗数据库。\n\n文件：%1\n原因：%2").arg(path, error));
        return 1;
    }

    MainWindow window(database);
    window.show();
    return app.exec();
}
