#ifndef PORTA_BROWSER_MAINWINDOW_H
#define PORTA_BROWSER_MAINWINDOW_H

#include <QMainWindow>
#include <QString>
#include <QVBoxLayout>
#include <QWebEngineView>
#include <QWebEngineProfile>
#include <QMainWindow>
#include <QEvent>
#include <QCloseEvent>

#include "DatabaseManager.h"
#include "adblocker.h"

class AdBlocker;
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;
    void openUrl(const QUrl &url);
    void saveCurrentPage();
    int blockedads = 0;

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    void refreshHistory();
    void refreshBookmarks();
    std::function<void(const QUrl &)> m_openUrl;
    QString text = "";
    QString text2 = "";
    QString currenturl = "https://duckduckgo.com";
    QString currentsearchengine = QStringLiteral("https://www.duckduckgo.com");
    QString currenthotkeyurl = currentsearchengine;
    bool disableclose = false;
    bool disableclosestate = false;
    bool disabletabrestoringstate = false;
    bool invertlayout = false;
    bool invertlayoutstate = false;
    bool m_wasMaximized = false;
    bool savehistory = true;
    bool currentsavehistorystate = true;
    bool curreentadblockerstate = true;
    bool isfirstrun = true;
    void checkForUpdates(bool manual);
    int currentcolorid = 1;
    QString currentprimarycolor = "#000000";
    QString currentsecondarycolor = "#0050F0";
    QString currenttextcolor = "#FFFFFF";
    AdBlocker *m_adBlocker = nullptr;
    QVBoxLayout *m_historyLayout = nullptr;
    QVBoxLayout *m_bookmarkLayout = nullptr;
    QWebEngineProfile *m_profile = nullptr;
    DatabaseManager m_db;
    int m_savedBlockCount = 0;
    int totalBlocked() const {
        return m_savedBlockCount + (m_adBlocker ? m_adBlocker->blockedCount() : 0);
    }
};

#endif // PORTA_BROWSER_MAINWINDOW_H