#include "database.h"

#include <QFile>
#include <QPasswordDigestor>
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QUuid>
#include <QDateTime>

namespace {
QString uuid()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

bool runScript(const QSqlDatabase &db, const QString &path, QString &error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        error = file.errorString();
        return false;
    }
    QSqlQuery query(db);
    // Bundled initialization scripts contain simple statements without embedded semicolons.
    for (const QString &part : QString::fromUtf8(file.readAll()).split(u';')) {
        const QString statement = part.trimmed();
        if (!statement.isEmpty() && !query.exec(statement)) {
            error = query.lastError().text();
            return false;
        }
    }
    return true;
}

bool executeChange(QSqlQuery &query, QString &error)
{
    if (!query.exec()) {
        const auto sqlError = query.lastError();
        const QString detail = sqlError.databaseText();
        if (detail.contains("Patient.ID_CARD"))
            error = QStringLiteral("该身份证号已登记，请检查后重试。");
        else if (detail.contains("Doctor.EMPLOYEENO"))
            error = QStringLiteral("该医生工号已使用，请检查后重试。");
        else if (detail.contains("Department.NAME"))
            error = QStringLiteral("该科室名称已存在，请检查后重试。");
        else
            error = sqlError.text();
        return false;
    }
    if (query.numRowsAffected() != 1) {
        error = QStringLiteral("记录已不存在，请返回列表刷新。");
        return false;
    }
    return true;
}

QVariant measurement(const std::optional<double> &value)
{
    return value ? QVariant(*value) : QVariant(QMetaType::fromType<double>());
}

bool validMeasurement(const std::optional<double> &value, double min, double max)
{
    return !value || (*value >= min && *value <= max);
}
}

ClinicDatabase::ClinicDatabase()
    : connectionName(uuid())
    , database(QSqlDatabase::addDatabase("QSQLITE", connectionName))
{
}

ClinicDatabase::~ClinicDatabase()
{
    database.close();
    database = {};
    QSqlDatabase::removeDatabase(connectionName);
}

bool ClinicDatabase::open(const QString &path, QString &error)
{
    error.clear();
    userId.clear();
    database.setConnectOptions("QSQLITE_BUSY_TIMEOUT=1500");
    database.setDatabaseName(path);
    if (!database.open()) {
        error = database.lastError().text();
        return false;
    }
    if (!initialize(error)) {
        database.close();
        return false;
    }
    return true;
}

bool ClinicDatabase::initialize(QString &error)
{
    // SQLite applies the foreign-key setting per connection, before a transaction starts.
    QSqlQuery query(database);
    if (!query.exec("PRAGMA foreign_keys = ON")) {
        error = query.lastError().text();
        return false;
    }
    // Schema creation and migration share a transaction, including the demo data.
    if (!query.exec("BEGIN IMMEDIATE")) {
        error = query.lastError().text();
        return false;
    }
    const bool readable = query.exec(
        "SELECT COUNT(*) FROM sqlite_schema WHERE type='table' AND name NOT LIKE 'sqlite_%'")
        && query.next();
    const bool empty = readable && query.value(0).toInt() == 0;
    if (!readable)
        error = query.lastError().text();
    query.finish();

    if (readable
        && (!empty || (runScript(database, ":/clinic/sql/schema.sql", error)
                       && runScript(database, ":/clinic/sql/demo.sql", error)))
        && query.exec("SELECT ID, FULLNAME, USERNAME, PASSWORD_SALT, PASSWORD_HASH FROM User LIMIT 0")
        && query.exec("SELECT ID, ID_CARD, NAME, SEX, DOB, HEIGHT, WEIGHT, MOBILEPHONE, "
                      "CREATEDTIMESTAMP FROM Patient LIMIT 0")) {
        query.finish();
        if (upgrade(error) && query.exec("COMMIT"))
            return true;
    }
    if (error.isEmpty())
        error = query.lastError().text();
    query.exec("ROLLBACK");
    return false;
}

bool ClinicDatabase::upgrade(QString &error)
{
    QSqlQuery query(database);
    if (!query.exec("PRAGMA user_version") || !query.next()) {
        error = query.lastError().text();
        return false;
    }
    const int version = query.value(0).toInt();
    query.finish();

    if (version == 0) {
        if (!runScript(database, ":/clinic/sql/optional_schema.sql", error)
            || !runScript(database, ":/clinic/sql/optional_demo.sql", error)) {
            return false;
        }
        if (!query.exec("PRAGMA user_version = 1")) {
            error = query.lastError().text();
            return false;
        }
    } else if (version != 1) {
        error = QStringLiteral("此数据库的结构版本不受支持。");
        return false;
    }

    for (const auto table : {ManagementTable::Departments, ManagementTable::Doctors, ManagementTable::History}) {
        const QSqlQuery check = managementQuery(table, {});
        if (check.lastError().isValid()) {
            error = check.lastError().text();
            return false;
        }
    }
    return true;
}

ClinicDatabase::LoginResult ClinicDatabase::authenticate(
    const QString &username, const QString &password, QString &fullName, QString &error)
{
    userId.clear();
    QSqlQuery query(database);
    query.prepare("SELECT FULLNAME, PASSWORD_SALT, PASSWORD_HASH, ID FROM User WHERE USERNAME = ?");
    query.addBindValue(username.trimmed());
    if (!query.exec()) {
        error = query.lastError().text();
        return LoginResult::Error;
    }
    if (!query.next() || query.value(2).toByteArray() != QPasswordDigestor::deriveKeyPbkdf2(
            QCryptographicHash::Sha256, password.toUtf8(),
            QByteArray::fromHex(query.value(1).toByteArray()), 120000, 32).toHex()) {
        return LoginResult::Rejected;
    }
    const QString name = query.value(0).toString();
    userId = query.value(3).toString();
    query.finish();
    if (!appendHistory(QStringLiteral("登录"), QStringLiteral("系统"), {}, error)) {
        userId.clear();
        return LoginResult::Error;
    }
    fullName = name;
    return LoginResult::Accepted;
}

bool ClinicDatabase::save(Patient &patient, QString &error) const
{
    patient.name = patient.name.trimmed();
    patient.idCard = patient.idCard.trimmed().toUpper();
    patient.mobile = patient.mobile.trimmed();
    static const QRegularExpression idFormat("^[0-9]{17}[0-9X]$");
    static const QRegularExpression mobileFormat("^[0-9]{11}$");
    if (patient.name.isEmpty() || patient.name.size() > 40)
        error = QStringLiteral("请输入患者姓名（1–40 个字符）。");
    else if (!idFormat.match(patient.idCard).hasMatch())
        error = QStringLiteral("身份证号须为 18 位，最后一位可以是 X。");
    else if (patient.sex != 1 && patient.sex != 2)
        error = QStringLiteral("请选择性别。");
    else if (!patient.birthDate.isValid() || patient.birthDate > QDate::currentDate())
        error = QStringLiteral("请输入有效的出生日期，且不能晚于今天。");
    else if (!validMeasurement(patient.height, 20, 300) || !validMeasurement(patient.weight, 0.1, 500))
        error = QStringLiteral("身高范围为 20–300 cm，体重范围为 0.1–500 kg。");
    else if (!patient.mobile.isEmpty() && !mobileFormat.match(patient.mobile).hasMatch())
        error = QStringLiteral("手机号须为 11 位数字。");
    else
        error.clear();
    if (!error.isEmpty())
        return false;

    const bool adding = patient.id.isEmpty();
    const QString id = adding ? uuid() : patient.id;
    const QString createdAt = adding ? QDateTime::currentDateTime().toString(Qt::ISODate) : patient.createdAt;
    QSqlQuery query(database);
    if (adding) {
        query.prepare("INSERT INTO Patient (NAME, ID_CARD, SEX, DOB, HEIGHT, WEIGHT, MOBILEPHONE, "
                      "ID, CREATEDTIMESTAMP) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)");
    } else {
        query.prepare("UPDATE Patient SET NAME=?, ID_CARD=?, SEX=?, DOB=?, HEIGHT=?, WEIGHT=?, "
                      "MOBILEPHONE=? WHERE ID=?");
    }
    query.addBindValue(patient.name);
    query.addBindValue(patient.idCard);
    query.addBindValue(patient.sex);
    query.addBindValue(patient.birthDate.toString(Qt::ISODate));
    query.addBindValue(measurement(patient.height));
    query.addBindValue(measurement(patient.weight));
    query.addBindValue(patient.mobile.isEmpty() ? QStringLiteral("") : patient.mobile);
    query.addBindValue(id);
    if (adding)
        query.addBindValue(createdAt);
    if (!changeWithHistory(query, adding ? QStringLiteral("新增") : QStringLiteral("修改"),
                           QStringLiteral("患者"), id, error)) {
        return false;
    }

    patient.id = id;
    patient.createdAt = createdAt;
    return true;
}

bool ClinicDatabase::remove(const QString &id, QString &error) const
{
    QSqlQuery query(database);
    query.prepare("DELETE FROM Patient WHERE ID = ?");
    query.addBindValue(id);
    return changeWithHistory(query, QStringLiteral("删除"), QStringLiteral("患者"), id, error);
}

bool ClinicDatabase::changeWithHistory(QSqlQuery &query, const QString &event, const QString &entity,
                                       const QString &id, QString &error) const
{
    if (userId.isEmpty()) {
        error = QStringLiteral("请先登录再执行操作。");
        return false;
    }

    QSqlQuery transaction(database);
    if (!transaction.exec("BEGIN IMMEDIATE")) {
        error = transaction.lastError().text();
        return false;
    }
    if (executeChange(query, error) && appendHistory(event, entity, id, error)) {
        if (transaction.exec("COMMIT"))
            return true;
        error = transaction.lastError().text();
    }
    transaction.exec("ROLLBACK");
    return false;
}

bool PatientModel::reload(const QSqlDatabase &db, const QString &keyword, QString &error)
{
    QSqlQuery query(db);
    query.prepare("SELECT NAME, SEX, DOB, "
                  "CAST(strftime('%Y','now','localtime') AS INTEGER) - CAST(strftime('%Y', DOB) AS INTEGER)"
                  " - (strftime('%m-%d','now','localtime') < strftime('%m-%d', DOB)), "
                  "HEIGHT, WEIGHT, MOBILEPHONE, ID_CARD, CREATEDTIMESTAMP, ID "
                  "FROM Patient WHERE instr(NAME, :term) > 0 OR instr(ID_CARD, upper(:term)) > 0 "
                  "OR instr(MOBILEPHONE, :term) > 0 ORDER BY NAME, ID");
    query.bindValue(":term", keyword.isEmpty() ? QStringLiteral("") : keyword);
    if (!query.exec()) {
        error = query.lastError().text();
        clear();
        return false;
    }
    setQuery(std::move(query));
    while (canFetchMore())
        fetchMore();
    if (lastError().isValid()) {
        error = lastError().text();
        clear();
        return false;
    }
    const QStringList labels{QStringLiteral("姓名"), QStringLiteral("性别"), QStringLiteral("出生日期"),
        QStringLiteral("年龄"), QStringLiteral("身高 cm"), QStringLiteral("体重 kg"),
        QStringLiteral("手机号"), QStringLiteral("身份证号"), QStringLiteral("创建时间"), QStringLiteral("编号")};
    for (int column = 0; column < labels.size(); ++column)
        setHeaderData(column, Qt::Horizontal, labels.at(column));
    return true;
}

Patient PatientModel::patientAt(int row) const
{
    const QSqlRecord record = this->record(row);
    Patient p;
    p.id = record.value(Id).toString();
    p.name = record.value(Name).toString();
    p.idCard = record.value(IdCard).toString();
    p.sex = record.value(Sex).toInt();
    p.birthDate = QDate::fromString(record.value(BirthDate).toString(), Qt::ISODate);
    if (!record.isNull(Height))
        p.height = record.value(Height).toDouble();
    if (!record.isNull(Weight))
        p.weight = record.value(Weight).toDouble();
    p.mobile = record.value(Mobile).toString();
    p.createdAt = record.value(CreatedAt).toString();
    return p;
}

QVariant PatientModel::data(const QModelIndex &index, int role) const
{
    const QVariant value = QSqlQueryModel::data(index, role);
    if (role != Qt::DisplayRole || !index.isValid())
        return value;
    switch (index.column()) {
    case Sex:
        return value.toInt() == 1 ? QStringLiteral("男") : QStringLiteral("女");
    case Height:
    case Weight:
        return value.isNull() ? QStringLiteral("—") : QString::number(value.toDouble(), 'f', 1);
    case Mobile:
        return value.toString().isEmpty() ? QStringLiteral("—") : value;
    case CreatedAt:
        return QDateTime::fromString(value.toString(), Qt::ISODate).toString("yyyy-MM-dd HH:mm:ss");
    default:
        return value;
    }
}
