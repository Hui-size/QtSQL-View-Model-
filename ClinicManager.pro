QT += widgets sql network
CONFIG += c++17
TEMPLATE = app
TARGET = ClinicManager
include(clinic.pri)
SOURCES += main.cpp
DEFINES += CLINIC_DEFAULT_DB=\\\"$$PWD/data/clinic.sqlite\\\"
