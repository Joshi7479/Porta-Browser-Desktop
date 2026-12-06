#pragma once
#include <atomic>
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
    explicit AdBlocker(QObject *parent = nullptr)
        : QWebEngineUrlRequestInterceptor(parent) {}

    bool loadList(const QString &path);
    void install(QWebEngineProfile *profile);
    void interceptRequest(QWebEngineUrlRequestInfo &info) override;
    int blockedCount() const { return m_blockedCount.load(); }
    void resetCount() { m_blockedCount = 0; }

private:
    bool shouldBlock(const QUrl &url, const QUrl &firstParty) const;
    void injectCosmeticFilter(QWebEngineProfile *profile) const;

    std::atomic<int> m_blockedCount{0};
    QSet<QString> m_blocked;
    QSet<QString> m_blockedThirdParty;
    QSet<QString> m_allowed;
    QStringList m_substrings;
    QStringList m_genericSelectors;
    QHash<QString, QStringList> m_domainSelectors;
};