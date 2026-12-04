#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>
#include <QDir>
#include <QStandardPaths>
#include <QUrl>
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

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addPositionalArgument("url", "url to open");
    parser.process(a);

    MainWindow w;
    w.showMaximized();

    const QStringList args = parser.positionalArguments();
    for (const QString &arg : args)
        w.openUrl(QUrl::fromUserInput(arg, QDir::currentPath()));

    return QApplication::exec();
}