#include "DatabaseManager.h"

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QDebug>
#include <QUuid>
#include <QFileInfo>
#include <QDir>

DatabaseManager::~DatabaseManager()
{
    if (!m_connectionName.isEmpty()) {
        {
            QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
            if (db.isOpen()) {
                db.close();
            }
        }
        QSqlDatabase::removeDatabase(m_connectionName);
    }
}

bool DatabaseManager::open(const QString &path)
{
    QFileInfo fileInfo(path);
    QDir().mkpath(fileInfo.absolutePath());

    m_connectionName = QUuid::createUuid().toString(QUuid::WithoutBraces);
    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", m_connectionName);
    db.setDatabaseName(path);

    if (!db.open()) {
        qWarning() << "DB: Failed:" << db.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::createTables()
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return false;

    QSqlQuery q(db);

    if (!q.exec("CREATE TABLE IF NOT EXISTS history ("
                "id INTEGER PRIMARY KEY AUTOINCREMENT, "
                "name TEXT NOT NULL, "
                "url TEXT NOT NULL)")) {
        qWarning() << q.lastError().text();
        return false;
    }

    if (!q.exec("CREATE TABLE IF NOT EXISTS closeifalltabsclosed ("
        "id INTEGER PRIMARY KEY CHECK (id = 1), "
        "disableclose BOOLEAN NOT NULL DEFAULT 0)")) {
        qWarning() << q.lastError().text();
        return false;
                }

    if (!q.exec("CREATE TABLE IF NOT EXISTS invertlayout ("
        "id INTEGER PRIMARY KEY CHECK (id = 1), "
        "invertlayout BOOLEAN NOT NULL DEFAULT 0)")) {
        qWarning() << q.lastError().text();
        return false;
        }

    if (!q.exec("CREATE TABLE IF NOT EXISTS isfirstrun ("
        "id INTEGER PRIMARY KEY CHECK (id = 1), "
        "firstrun BOOLEAN NOT NULL DEFAULT 1)")) {
        qWarning() << q.lastError().text();
        return false;
        }

    if (!q.exec("CREATE TABLE IF NOT EXISTS adblockcount ("
        "id INTEGER PRIMARY KEY CHECK (id = 1), "
        "count INTEGER NOT NULL DEFAULT 0)")) {
        qWarning() << q.lastError().text();
        return false;
        }

    if (!q.exec("CREATE TABLE IF NOT EXISTS disabletabrestoring ("
        "id INTEGER PRIMARY KEY CHECK (id = 1), "
        "disabletabrestoring BOOLEAN NOT NULL DEFAULT 0)")) {
        qWarning() << q.lastError().text();
        return false;
        }

    if (!q.exec("CREATE TABLE IF NOT EXISTS savehistory ("
        "id INTEGER PRIMARY KEY CHECK (id = 1), "
        "savehistory BOOLEAN NOT NULL DEFAULT 1)")) {
        qWarning() << q.lastError().text();
        return false;
        }

    if (!q.exec("CREATE TABLE IF NOT EXISTS adblocker ("
        "id INTEGER PRIMARY KEY CHECK (id = 1), "
        "adblocker BOOLEAN NOT NULL DEFAULT 1)")) {
        qWarning() << q.lastError().text();
        return false;
        }

    if (!q.exec("CREATE TABLE IF NOT EXISTS searchengine ("
                "id INTEGER PRIMARY KEY CHECK (id = 1), "
                "searchengineurl TEXT NOT NULL)")) {
        qWarning() << q.lastError().text();
        return false;
    }

    if (!q.exec("CREATE TABLE IF NOT EXISTS hotkey ("
                "id INTEGER PRIMARY KEY CHECK (id = 1), "
                "hotkeyurl TEXT NOT NULL)")) {
        qWarning() << q.lastError().text();
        return false;
                }

    if (!q.exec("CREATE TABLE IF NOT EXISTS bookmarks ("
                "id INTEGER PRIMARY KEY AUTOINCREMENT, "
                "name TEXT NOT NULL, "
                "url TEXT NOT NULL)")) {
        qWarning() << q.lastError().text();
        return false;
                }

    if (!q.exec("CREATE TABLE IF NOT EXISTS hotkey_url_with_id ("
                "id INTEGER PRIMARY KEY, "
                "url TEXT NOT NULL)")) {
        qWarning() << q.lastError().text();
        return false;
                }

    if (!q.exec("CREATE TABLE IF NOT EXISTS colors ("
                "id INTEGER PRIMARY KEY, "
                "color TEXT NOT NULL)")) {
        qWarning() << q.lastError().text();
        return false;
                }

    if (!q.exec("CREATE TABLE IF NOT EXISTS lasttabs ("
                "id INTEGER PRIMARY KEY AUTOINCREMENT, "
                "name TEXT NOT NULL, "
                "url TEXT NOT NULL)")) {
        qWarning() << q.lastError().text();
        return false;
                }

    if (!q.exec("CREATE TABLE IF NOT EXISTS zoom ("
            "host TEXT PRIMARY KEY, factor REAL NOT NULL)")) {
        qWarning() << q.lastError().text();
        return false;
            }

    return true;
}

bool DatabaseManager::addurl(const QString &name, const QString &url)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return false;

    QSqlQuery q(db);
    q.prepare("INSERT INTO history (name, url) VALUES (:name, :url)");
    q.bindValue(":name", name);
    q.bindValue(":url", url);

    if (!q.exec()) {
        qWarning() << q.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::addlasturl(const QString &name, const QString &url)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return false;

    QSqlQuery q(db);
    q.prepare("INSERT INTO lasttabs (name, url) VALUES (:name, :url)");
    q.bindValue(":name", name);
    q.bindValue(":url", url);

    if (!q.exec()) {
        qWarning() << q.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::addbookmark(const QString &name, const QString &url)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return false;

    QSqlQuery q(db);
    q.prepare("INSERT INTO bookmarks (name, url) VALUES (:name, :url)");
    q.bindValue(":name", name);
    q.bindValue(":url", url);

    if (!q.exec()) {
        qWarning() << q.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::addHotkeyWithID(const int &id, const QString &url)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return false;

    QSqlQuery q(db);
    q.prepare("INSERT INTO hotkey_url_with_id (id, url) VALUES (:id, :url) "
          "ON CONFLICT(id) DO UPDATE SET url = excluded.url");
    q.bindValue(":id", id);
    q.bindValue(":url", url);

    if (!q.exec()) {
        qWarning() << q.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::addColor(const int &id, const QString &color)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return false;

    QSqlQuery q(db);
    q.prepare("INSERT INTO colors (id, color) VALUES (:id, :color) "
          "ON CONFLICT(id) DO UPDATE SET color = excluded.color");
    q.bindValue(":id", id);
    q.bindValue(":color", color);

    if (!q.exec()) {
        qWarning() << q.lastError().text();
        return false;
    }
    return true;
}

QString DatabaseManager::getColorById(const int &id)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return QString();

    QSqlQuery q(db);
    q.prepare("SELECT color FROM colors WHERE id = :id");
    q.bindValue(":id", id);

    if (!q.exec()) {
        qWarning() << q.lastError().text();
        return QString();
    }
    return q.next() ? q.value(0).toString() : QString();
}

QString DatabaseManager::getHotkeyURLByID(const int &id)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return QString();

    QSqlQuery q(db);
    q.prepare("SELECT url FROM hotkey_url_with_id WHERE id = :id");
    q.bindValue(":id", id);

    if (!q.exec()) {
        qWarning() << q.lastError().text();
        return QString();
    }
    return q.next() ? q.value(0).toString() : QString();
}

int DatabaseManager::getadBlockCount(const int &id)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return -1;

    QSqlQuery q(db);
    q.prepare("SELECT count FROM adblockcount WHERE id = :id");
    q.bindValue(":id", id);

    if (!q.exec()) {
        qWarning() << q.lastError().text();
        return -1;
    }
    return q.next() ? q.value(0).toInt() : int();
}

bool DatabaseManager::saveadblockcount(const int &count)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return false;

    QSqlQuery q(db);
    q.prepare("INSERT INTO adblockcount (id, count) "
              "VALUES (1, :count) "
              "ON CONFLICT(id) DO UPDATE SET count = excluded.count");
    q.bindValue(":count", count);

    if (!q.exec()) {
        qWarning() << q.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::saveisfirstrun(bool &firstrun) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return false;

    QSqlQuery q(db);
    q.prepare("INSERT INTO isfirstrun (id, firstrun) "
          "VALUES (1, :firstrun) "
          "ON CONFLICT(id) DO UPDATE SET firstrun = excluded.firstrun");
    q.bindValue(":firstrun", firstrun);

    if (!q.exec()) {
        qWarning() << q.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::isfirstrun()
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen())
        return false;

    QSqlQuery q(db);
    if (!q.exec("SELECT firstrun FROM isfirstrun WHERE id = 1")) {
        qWarning() << q.lastError().text();
        return false;
    }

    return q.next() ? q.value(0).toBool() : false;
}


int DatabaseManager::getHotkeybyUrl(const QString &url)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return int();

    QSqlQuery q(db);
    q.prepare("SELECT id FROM hotkey_url_with_id "
          "WHERE url = :url AND id BETWEEN 1 AND 9 "
          "ORDER BY id LIMIT 1");
    q.bindValue(":url", url);

    if (!q.exec()) {
        qWarning() << q.lastError().text();
        return int();
    }
    return q.next() ? q.value(0).toInt() : int();
}

bool DatabaseManager::savesearchengine(const QString &searchengineurl)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return false;

    QSqlQuery q(db);
    q.prepare("INSERT INTO searchengine (id, searchengineurl) "
              "VALUES (1, :url) "
              "ON CONFLICT(id) DO UPDATE SET searchengineurl = excluded.searchengineurl");
    q.bindValue(":url", searchengineurl);

    if (!q.exec()) {
        qWarning() << q.lastError().text();
        return false;
    }
    return true;
}

QString DatabaseManager::loadsearchengine()
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return QString();

    QSqlQuery q(db);
    if (!q.exec("SELECT searchengineurl FROM searchengine WHERE id = 1")) {
        qWarning() << q.lastError().text();
        return QString();
    }
    return q.next() ? q.value(0).toString() : QString();
}

bool DatabaseManager::savehotkey(const QString &hotkey)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return false;

    QSqlQuery q(db);
    q.prepare("INSERT INTO hotkey (id, hotkeyurl) "
              "VALUES (1, :url) "
              "ON CONFLICT(id) DO UPDATE SET hotkeyurl = excluded.hotkeyurl");
    q.bindValue(":url", hotkey);

    if (!q.exec()) {
        qWarning() << q.lastError().text();
        return false;
    }
    return true;
}

QString DatabaseManager::loadhotkey()
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return QString();

    QSqlQuery q(db);
    if (!q.exec("SELECT hotkeyurl FROM hotkey WHERE id = 1")) {
        qWarning() << q.lastError().text();
        return QString();
    }
    return q.next() ? q.value(0).toString() : QString();
}

bool DatabaseManager::savedisableclosestate(const bool &disableclosestate)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return false;

    QSqlQuery q(db);
    q.prepare("INSERT INTO closeifalltabsclosed (id, disableclose) "
          "VALUES (1, :disableclosestate) "
          "ON CONFLICT(id) DO UPDATE SET disableclose = excluded.disableclose");
    q.bindValue(":disableclosestate", disableclosestate);

    if (!q.exec()) {
        qWarning() << q.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::loaddisableclosestate()
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen())
        return false;

    QSqlQuery q(db);
    if (!q.exec("SELECT disableclose FROM closeifalltabsclosed WHERE id = 1")) {
        qWarning() << q.lastError().text();
        return false;
    }

    return q.next() ? q.value(0).toBool() : false;
}

bool DatabaseManager::saveinvertlayoutstate(const bool &invertlayout)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return false;

    QSqlQuery q(db);
    q.prepare("INSERT INTO invertlayout (id, invertlayout) "
          "VALUES (1, :invertlayout) "
          "ON CONFLICT(id) DO UPDATE SET invertlayout = excluded.invertlayout");
    q.bindValue(":invertlayout", invertlayout);

    if (!q.exec()) {
        qWarning() << q.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::loadinvertlayoutstate()
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen())
        return false;

    QSqlQuery q(db);
    if (!q.exec("SELECT invertlayout FROM invertlayout WHERE id = 1")) {
        qWarning() << q.lastError().text();
        return false;
    }

    return q.next() ? q.value(0).toBool() : false;
}

bool DatabaseManager::savedisablerestorestate(const bool &disableclosestate)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return false;

    QSqlQuery q(db);
    q.prepare("INSERT INTO disabletabrestoring (id, disabletabrestoring) "
          "VALUES (1, :disabletabrestoring) "
          "ON CONFLICT(id) DO UPDATE SET disabletabrestoring = excluded.disabletabrestoring");
    q.bindValue(":disabletabrestoring", disableclosestate);

    if (!q.exec()) {
        qWarning() << q.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::loaddisablerestorestate()
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen())
        return false;

    QSqlQuery q(db);
    if (!q.exec("SELECT disabletabrestoring FROM disabletabrestoring WHERE id = 1")) {
        qWarning() << q.lastError().text();
        return false;
    }

    return q.next() ? q.value(0).toBool() : false;
}

bool DatabaseManager::savesavehistorystate(const bool &savehistory)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return false;

    QSqlQuery q(db);
    q.prepare("INSERT INTO savehistory (id, savehistory) "
          "VALUES (1, :savehistory) "
          "ON CONFLICT(id) DO UPDATE SET savehistory = excluded.savehistory");
    q.bindValue(":savehistory", savehistory);

    if (!q.exec()) {
        qWarning() << q.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::loadsavehistorystate()
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen())
        return false;

    QSqlQuery q(db);
    if (!q.exec("SELECT savehistory FROM savehistory WHERE id = 1")) {
        qWarning() << q.lastError().text();
        return false;
    }

    return q.next() ? q.value(0).toBool() : true;
}

bool DatabaseManager::saveadblockstate(const bool &adblocker)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return false;

    QSqlQuery q(db);
    q.prepare("INSERT INTO adblocker (id, adblocker) "
          "VALUES (1, :adblocker) "
          "ON CONFLICT(id) DO UPDATE SET adblocker = excluded.adblocker");
    q.bindValue(":adblocker", adblocker);

    if (!q.exec()) {
        qWarning() << q.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::loadadblockstate()
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen())
        return false;

    QSqlQuery q(db);
    if (!q.exec("SELECT adblocker FROM adblocker WHERE id = 1")) {
        qWarning() << q.lastError().text();
        return false;
    }

    return q.next() ? q.value(0).toBool() : true;
}

void DatabaseManager::printHistory()
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return;

    QSqlQuery q(db);
    q.exec("SELECT id, name, url FROM history");
    while (q.next()) {
        qDebug() << q.value(0).toInt()
                 << q.value(1).toString()
                 << q.value(2).toString();
    }
}

QList<LastTabs> DatabaseManager::loadlasttabs()
{
    QList<LastTabs> result;

    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return result;

    QSqlQuery q(db);
    if (!q.exec("SELECT id, name, url FROM lasttabs")) {
        qWarning() << "loadlasttabs failed:" << q.lastError().text();
        return result;
    }

    while (q.next()) {
        result.append({ q.value(0).toInt(),
                        q.value(1).toString(),
                        q.value(2).toString() });
    }
    return result;
}

QList<HistoryEntry> DatabaseManager::loadhistory()
{
    QList<HistoryEntry> result;

    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return result;

    QSqlQuery q(db);
    if (!q.exec("SELECT id, name, url FROM history ORDER BY id DESC")) {
        qWarning() << q.lastError().text();
        return result;
    }

    while (q.next()) {
        HistoryEntry e;
        e.id   = q.value(0).toInt();
        e.name = q.value(1).toString();
        e.url  = q.value(2).toString();
        result.append(e);
    }
    return result;
}

bool DatabaseManager::deletehistory(int id)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return false;

    QSqlQuery q(db);
    q.prepare("DELETE FROM history WHERE id = :id");
    q.bindValue(":id", id);

    if (!q.exec()) {
        qWarning() << q.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::deletelasttab(QString url)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return false;

    QSqlQuery q(db);
    q.prepare("DELETE FROM lasttabs WHERE url = :url");
    q.bindValue(":url", url);

    if (!q.exec()) {
        qWarning() << q.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::deleteshortcut(QString url)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return false;

    QSqlQuery q(db);
    q.prepare("DELETE FROM hotkey_url_with_id WHERE url = :url");
    q.bindValue(":url", url);

    if (!q.exec()) {
        qWarning() << q.lastError().text();
        return false;
    }
    return true;
}


bool DatabaseManager::deletealllasttabs() {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return false;

    QSqlQuery q(db);
    q.prepare("DELETE FROM lasttabs");
    if (!q.exec()) {
        qWarning() << q.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::deleteallhistory() {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return false;

    QSqlQuery q(db);
    q.prepare("DELETE FROM history");
    if (!q.exec()) {
        qWarning() << q.lastError().text();
        return false;
    }
    return true;
}


QList<bookmarks> DatabaseManager::loadbookmarks()
{
    QList<bookmarks> result;

    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return result;

    QSqlQuery q(db);
    if (!q.exec("SELECT id, name, url FROM bookmarks ORDER BY id DESC")) {
        qWarning() << q.lastError().text();
        return result;
    }

    while (q.next()) {
        bookmarks e;
        e.id   = q.value(0).toInt();
        e.name = q.value(1).toString();
        e.url  = q.value(2).toString();
        result.append(e);
    }
    return result;
}

bool DatabaseManager::deletebookmarks(QString url)
{
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return false;

    QSqlQuery q(db);
    q.prepare("DELETE FROM bookmarks WHERE url = :url");
    q.bindValue(":url", url);

    if (!q.exec()) {
        qWarning() << q.lastError().text();
        return false;
    }
    return true;
}
bool DatabaseManager::bookmarkExists(const QString &url) {
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return false;

    QSqlQuery q(db);
    q.prepare("SELECT 1 FROM bookmarks WHERE url = :url LIMIT 1");
    q.bindValue(":url", url);
    if (!q.exec()) {
        qWarning() << q.lastError().text();
        return false;
    }
    return q.next();
}
QList<QPair<QString, QString>> DatabaseManager::suggest(const QString &text)
{
    QList<QPair<QString, QString>> result;
    QSqlDatabase db = QSqlDatabase::database(m_connectionName);
    if (!db.isOpen()) return result;

    QSqlQuery q(db);
    if (!q.prepare(R"sql(
            SELECT url, MAX(name) FROM (
                SELECT url, name, 1 AS w FROM history
                UNION ALL
                SELECT url, name, 5 AS w FROM bookmarks
            )
            WHERE instr(lower(url || ' ' || name), lower(:q)) > 0
            GROUP BY url
            ORDER BY SUM(w) DESC
            LIMIT 8
        )sql")) {
        qWarning() << "suggest prepare:" << q.lastError().text();
        return result;
    }

    q.bindValue(":q", text);
    if (!q.exec()) {
        qWarning() << "suggest exec:" << q.lastError().text();
        return result;
    }

    while (q.next())
        result.append({ q.value(0).toString(), q.value(1).toString() });
    return result;
}
void DatabaseManager::savezoom(const QString &host, double factor)
{
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare("INSERT INTO zoom (host, factor) VALUES (:h, :f) "
              "ON CONFLICT(host) DO UPDATE SET factor = excluded.factor");
    q.bindValue(":h", host);
    q.bindValue(":f", factor);
    q.exec();
}

double DatabaseManager::loadzoom(const QString &host)
{
    QSqlQuery q(QSqlDatabase::database(m_connectionName));
    q.prepare("SELECT factor FROM zoom WHERE host = :h");
    q.bindValue(":h", host);
    return q.exec() && q.next() ? q.value(0).toDouble() : 1.0;
}
