QT += core network
QT -= gui
CONFIG += console c++11
CONFIG -= app_bundle
TEMPLATE = app
TARGET = arm_client_demo

SOURCES += main.cpp \
           ../armtcpclient.cpp
HEADERS += ../armtcpclient.h
INCLUDEPATH += ..