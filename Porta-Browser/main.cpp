#include <QApplication>
#include <QIcon>
#include <QDir>
#include <QStandardPaths>
#include "MainWindow.h"

int main(int argc, char *argv[]) {
    QByteArray flags = qgetenv("QTWEBENGINE_CHROMIUM_FLAGS");
    flags += " --enable-blink-features=MiddleClickAutoscroll";
    qputenv("QTWEBENGINE_CHROMIUM_FLAGS", flags.trimmed());

    qputenv("QT_QPA_PLATFORM", "xcb");

    QString dir = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
    QDir().mkpath(dir);

    QApplication a(argc, argv);
    a.setWindowIcon(QIcon(":/icons/porta-browser.png"));
    MainWindow w;
    w.showMaximized();
    return QApplication::exec();
}