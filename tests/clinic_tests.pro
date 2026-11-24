QT += widgets sql network testlib
CONFIG += c++17 testcase console
TEMPLATE = app
TARGET = clinic_tests
include(../clinic.pri)
SOURCES += clinic_tests.cpp
