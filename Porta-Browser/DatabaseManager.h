#ifndef PORTA_BROWSER_DATABASEMANAGER_H
#define PORTA_BROWSER_DATABASEMANAGER_H

#include <QString>
#include <QList>

struct HistoryEntry {
    int id;
    QString name;
    QString url;
};

struct bookmarks {
    int id;
    QString name;
    QString url;
};

struct LastTabs {
    int id;
    QString name;
    QString url;
};

class DatabaseManager
{
public:
    DatabaseManager() = default;
    ~DatabaseManager();

    bool open(const QString &path);
    bool createTables();
    bool addurl(const QString &name, const QString &url);
    bool savesearchengine(const QString &searchengineurl);
    QString loadsearchengine();
    void printHistory();
    QList <HistoryEntry> loadhistory();
    bool deletehistory(int id);
    QList <bookmarks> loadbookmarks();
    bool deletebookmarks(QString url);
    bool addbookmark(const QString &name, const QString &url);
    bool bookmarkExists(const QString &url);
    bool savedisableclosestate(const bool &disableclosestate);
    bool loaddisableclosestate();
    bool savehotkey(const QString &hotkey);
    QString loadhotkey();
    bool saveinvertlayoutstate(const bool &saveinvertlayoutstate);
    bool loadinvertlayoutstate();
    bool savedisablerestorestate(const bool &disablerestorestate);
    bool loaddisablerestorestate();
    bool deleteallhistory();
    bool savesavehistorystate(const bool &saveinvertlayoutstate);
    bool loadsavehistorystate();
    bool saveadblockstate(const bool &adblockstate);
    bool loadadblockstate();
    bool addlasturl(const QString &name, const QString &url);
    QList<LastTabs> loadlasttabs();
    bool deletealllasttabs();
    bool deletelasttab(QString url);
    QList<QPair<QString, QString>> suggest(const QString &text);
    void savezoom(const QString &host, double factor);
    double loadzoom(const QString &host);
    bool addHotkeyWithID(const int &id, const QString &url);
    QString getHotkeyURLByID(const int &id);
    int getHotkeybyUrl(const QString &url);
    bool deleteshortcut(QString url);
    bool addColor(const int &id, const QString &color);
    QString getColorById(const int &id);
    int getadBlockCount(const int &id);
    bool saveadblockcount(const int &count);
    bool isfirstrun();
    bool saveisfirstrun(bool &firstrun);

private:
    QString m_connectionName;
};

#endif // PORTA_BROWSER_DATABASEMANAGER_H
