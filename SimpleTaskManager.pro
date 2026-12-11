QT += core gui widgets

CONFIG += c++17

win32 {
    LIBS += -lpsapi -lntdll
}

SOURCES += \
    main.cpp \
    mainwindow.cpp

HEADERS += \
    mainwindow.h
