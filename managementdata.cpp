#include "database.h"

#include <QDateTime>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>

QSqlQuery ClinicDatabase::managementQuery(ManagementTable table, const QString &keyword) const
{
    QSqlQuery query(database);
    switch (table) {
    case ManagementTable::Departments:
        query.prepare("SELECT ID, NAME FROM Department WHERE instr(NAME, :term) > 0 "
                      "ORDER BY NAME, ID");
        break;
    case ManagementTable::Doctors:
        query.prepare("SELECT d.ID, d.EMPLOYEENO, d.NAME, p.NAME, d.DEPARTMENT_ID "
                      "FROM Doctor d JOIN Department p ON p.ID = d.DEPARTMENT_ID "
                      "WHERE instr(lower(d.EMPLOYEENO), lower(:term)) > 0 "
                      "OR instr(d.NAME, :term) > 0 OR instr(p.NAME, :term) > 0 "
                      "ORDER BY d.EMPLOYEENO COLLATE NOCASE, d.ID");
        break;
    case ManagementTable::History:
        query.prepare("SELECT h.TIMESTAMP, u.USERNAME, h.EVENT, h.ENTITY, h.TARGET_ID "
                      "FROM History h JOIN User u ON u.ID = h.USER_ID "
                      "WHERE instr(lower(u.USERNAME), lower(:term)) > 0 OR instr(h.EVENT, :term) > 0 "
                      "OR instr(h.ENTITY, :term) > 0 OR instr(h.TIMESTAMP, :term) > 0 "
                      "OR instr(h.TARGET_ID, lower(:term)) > 0 "
                      "ORDER BY h.TIMESTAMP DESC, h.rowid DESC");
        break;
    }
    if (query.lastError().isValid())
        return query;
    query.bindValue(":term", keyword.isEmpty() ? QStringLiteral("") : keyword);
    query.exec();
    return query;
}

bool ClinicDatabase::saveDepartment(const QString &id, const QString &name, QString &error) const
{
    const QString cleanedName = name.trimmed();
    if (cleanedName.isEmpty() || cleanedName.size() > 40) {
        error = QStringLiteral("请输入科室名称（1–40 个字符）。");
        return false;
    }
    const bool adding = id.isEmpty();
    const QString key = adding ? QUuid::createUuid().toString(QUuid::WithoutBraces) : id;
    QSqlQuery query(database);
    query.prepare(adding ? "INSERT INTO Department (NAME, ID) VALUES (?, ?)"
                         : "UPDATE Department SET NAME = ? WHERE ID = ?");
    query.addBindValue(cleanedName);
    query.addBindValue(key);
    return changeWithHistory(query, adding ? QStringLiteral("新增") : QStringLiteral("修改"),
                             QStringLiteral("科室"), key, error);
}

bool ClinicDatabase::removeDepartment(const QString &id, QString &error) const
{
    QSqlQuery query(database);
    query.prepare("DELETE FROM Department WHERE ID = ?");
    query.addBindValue(id);
    if (changeWithHistory(query, QStringLiteral("删除"), QStringLiteral("科室"), id, error))
        return true;
    if (error.contains("FOREIGN KEY constraint failed"))
        error = QStringLiteral("该科室仍有医生。请先将医生转至其他科室或删除相应医生记录。");
    return false;
}

bool ClinicDatabase::saveDoctor(const QString &id, const QString &employeeNo, const QString &name,
                                const QString &departmentId, QString &error) const
{
    const QString cleanedNo = employeeNo.trimmed();
    const QString cleanedName = name.trimmed();
    if (cleanedNo.isEmpty() || cleanedNo.size() > 20) {
        error = QStringLiteral("请输入医生工号（1–20 个字符）。");
        return false;
    }
    if (cleanedName.isEmpty() || cleanedName.size() > 40) {
        error = QStringLiteral("请输入医生姓名（1–40 个字符）。");
        return false;
    }
    if (departmentId.isEmpty()) {
        error = QStringLiteral("请选择所属科室。");
        return false;
    }
    const bool adding = id.isEmpty();
    const QString key = adding ? QUuid::createUuid().toString(QUuid::WithoutBraces) : id;
    QSqlQuery query(database);
    query.prepare(adding ? "INSERT INTO Doctor (EMPLOYEENO, NAME, DEPARTMENT_ID, ID) VALUES (?, ?, ?, ?)"
                         : "UPDATE Doctor SET EMPLOYEENO = ?, NAME = ?, DEPARTMENT_ID = ? WHERE ID = ?");
    query.addBindValue(cleanedNo);
    query.addBindValue(cleanedName);
    query.addBindValue(departmentId);
    query.addBindValue(key);
    if (changeWithHistory(query, adding ? QStringLiteral("新增") : QStringLiteral("修改"),
                          QStringLiteral("医生"), key, error))
        return true;
    if (error.contains("FOREIGN KEY constraint failed"))
        error = QStringLiteral("所选科室已不存在，请重新打开编辑窗口选择科室。");
    return false;
}

bool ClinicDatabase::removeDoctor(const QString &id, QString &error) const
{
    QSqlQuery query(database);
    query.prepare("DELETE FROM Doctor WHERE ID = ?");
    query.addBindValue(id);
    return changeWithHistory(query, QStringLiteral("删除"), QStringLiteral("医生"), id, error);
}

bool ClinicDatabase::appendHistory(const QString &event, const QString &entity, const QString &targetId,
                                   QString &error) const
{
    QSqlQuery query(database);
    query.prepare("INSERT INTO History (ID, USER_ID, EVENT, ENTITY, TARGET_ID, TIMESTAMP) "
                  "VALUES (?, ?, ?, ?, ?, ?)");
    query.addBindValue(QUuid::createUuid().toString(QUuid::WithoutBraces));
    query.addBindValue(userId);
    query.addBindValue(event);
    query.addBindValue(entity);
    query.addBindValue(targetId.isEmpty() ? QStringLiteral("") : targetId);
    query.addBindValue(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"));
    if (query.exec())
        return true;
    error = QStringLiteral("操作记录保存失败（%1）").arg(query.lastError().text());
    return false;
}

bool ClinicDatabase::endSession(QString &error)
{
    if (userId.isEmpty())
        return true;
    const bool logged = appendHistory(QStringLiteral("退出登录"), QStringLiteral("系统"), {}, error);
    userId.clear();
    return logged;
}
