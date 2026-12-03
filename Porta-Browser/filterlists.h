#pragma once
#include <QDateTime>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QStringList>
#include <QUrl>

inline void updateFilterLists(const QString &dir, QObject *parent)
{
    auto *net = new QNetworkAccessManager(parent);
    const QStringList names { "easylist.txt", "easyprivacy.txt" };

    for (const QString &name : names) {
        const QFileInfo info(dir + "/" + name);
        if (info.exists() && info.lastModified().daysTo(QDateTime::currentDateTime()) < 4)
            continue;

        QNetworkReply *reply = net->get(
            QNetworkRequest(QUrl("https://easylist.to/easylist/" + name)));

        QObject::connect(reply, &QNetworkReply::finished, reply,
                         [reply, path = info.filePath()] {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError)
                return;
            const QByteArray data = reply->readAll();
            if (!data.startsWith("[Adblock"))  
                return;
            QSaveFile file(path);
            if (file.open(QIODevice::WriteOnly)) {
                file.write(data);
                file.commit();
            }
        });
    }
}