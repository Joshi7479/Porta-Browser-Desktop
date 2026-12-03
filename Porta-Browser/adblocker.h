//
// Created by joshua on 03.12.26.
//

#pragma once
#include <QHash>
#include <QSet>
#include <QStringList>
#include <QUrl>
#include <QWebEngineUrlRequestInterceptor>

class QWebEngineProfile;

class AdBlocker : public QWebEngineUrlRequestInterceptor
{
    Q_OBJECT
public:
    using QWebEngineUrlRequestInterceptor::QWebEngineUrlRequestInterceptor;

    bool loadList(const QString &path);
    void install(QWebEngineProfile *profile);
    void interceptRequest(QWebEngineUrlRequestInfo &info) override;

private:
    bool shouldBlock(const QUrl &url, const QUrl &firstParty) const;
    void injectCosmeticFilter(QWebEngineProfile *profile) const;

    QSet<QString> m_blocked;
    QSet<QString> m_blockedThirdParty;
    QSet<QString> m_allowed;
    QStringList m_substrings;
    QStringList m_genericSelectors;
    QHash<QString, QStringList> m_domainSelectors;
};

