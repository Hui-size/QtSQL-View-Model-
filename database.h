#pragma once

#include <QDate>
#include <QSqlDatabase>
#include <QSqlQueryModel>
#include <optional>

struct Patient {
    QString id;
    QString name;
    QString idCard;
    int sex = 0;
    QDate birthDate;
    std::optional<double> height;
    std::optional<double> weight;
    QString mobile;
    QString createdAt;
};

class PatientModel : public QSqlQueryModel {
public:
    enum Column { Name, Sex, BirthDate, Age, Height, Weight, Mobile, IdCard, CreatedAt, Id };
    bool reload(const QSqlDatabase &db, const QString &keyword, QString &error);
    Patient patientAt(int row) const;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
};

class ClinicDatabase {
public:
    enum class LoginResult { Accepted, Rejected, Error };
    ClinicDatabase();
    ~ClinicDatabase();
    ClinicDatabase(const ClinicDatabase &) = delete;
    ClinicDatabase &operator=(const ClinicDatabase &) = delete;

    bool open(const QString &path, QString &error);
    QSqlDatabase connection() const { return database; }
    LoginResult authenticate(const QString &username, const QString &password,
                             QString &fullName, QString &error) const;
    bool save(Patient &patient, QString &error) const;
    bool remove(const QString &id, QString &error) const;

private:
    bool initialize(QString &error);
    QString connectionName;
    QSqlDatabase database;
};
