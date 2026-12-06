#include "adblocker.h"
#include "MainWindow.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTextStream>
#include <QWebEngineCookieStore>
#include <QWebEngineProfile>
#include <QWebEngineScript>
#include <QWebEngineScriptCollection>
#include <QWebEngineUrlRequestInfo>

static bool matchesDomain(const QSet<QString> &set, QString host)
{
    while (!host.isEmpty()) {
        if (set.contains(host))
            return true;
        const auto dot = host.indexOf('.');
        if (dot < 0)
            break;
        host = host.sliced(dot + 1);
    }
    return false;
}

static QString baseDomain(const QString &host)
{
    const QStringList p = host.split('.');
    if (p.size() <= 2)
        return host;
    static const QSet<QString> second { "co", "com", "org", "net", "ac", "gov" };
    const int n = (p.last().size() == 2 && second.contains(p[p.size() - 2])) ? 3 : 2;
    return p.mid(p.size() - n).join('.');
}

bool AdBlocker::loadList(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;

    static const QRegularExpression domainRule(
        R"(^(@@)?\|\|([a-z0-9.\-_]+)\^(\$third-party)?$)");
    static const QRegularExpression special(R"([*^|$#@])");

    QTextStream in(&file);
    QString line;
    while (in.readLineInto(&line)) {
        line = line.trimmed();
        if (line.isEmpty() || line.startsWith('!') || line.startsWith('['))
            continue;

        if (line.contains("#@#") || line.contains("#?#") || line.contains("#$#"))
            continue;

        const auto hash = line.indexOf("##");
        if (hash >= 0) {
            const QString selector = line.sliced(hash + 2);
            if (selector.startsWith('+'))
                continue;
            if (hash == 0) {
                m_genericSelectors << selector;
            } else {
                const QStringList domains = line.first(hash).split(',');
                for (const QString &d : domains)
                    if (!d.startsWith('~'))
                        m_domainSelectors[d] << selector;
            }
            continue;
        }

        const auto match = domainRule.match(line);
        if (match.hasMatch()) {
            const QString domain = match.captured(2);
            if (!match.captured(1).isEmpty())
                m_allowed.insert(domain);
            else if (!match.captured(3).isEmpty())
                m_blockedThirdParty.insert(domain);
            else
                m_blocked.insert(domain);
            continue;
        }

        const bool isRegex = line.startsWith('/') && line.endsWith('/');
        if (!isRegex && line.size() >= 5 && !line.contains(special))
            m_substrings << line;
    }
    return true;
}

bool AdBlocker::shouldBlock(const QUrl &url, const QUrl &firstParty) const
{
    const QString host = url.host();
    if (matchesDomain(m_allowed, host))
        return false;
    if (matchesDomain(m_blocked, host))

        return true;
    if (baseDomain(host) != baseDomain(firstParty.host())
        && matchesDomain(m_blockedThirdParty, host))
        return true;

    const QString full = QString::fromLatin1(url.toEncoded());
    for (const QString &s : m_substrings)
        if (full.contains(s, Qt::CaseInsensitive))
            return true;
    return false;
}

void AdBlocker::interceptRequest(QWebEngineUrlRequestInfo &info)
{
    info.setHttpHeader("Sec-GPC", "1");
    info.setHttpHeader("DNT", "1");

    if (info.resourceType() == QWebEngineUrlRequestInfo::ResourceTypeMainFrame)
        return;

    if (shouldBlock(info.requestUrl(), info.firstPartyUrl())) {
        info.block(true);
        ++m_blockedCount;
    }
}

void AdBlocker::injectCosmeticFilter(QWebEngineProfile *profile) const
{
    QJsonObject byDomain;
    for (auto it = m_domainSelectors.cbegin(); it != m_domainSelectors.cend(); ++it)
        byDomain.insert(it.key(), QJsonArray::fromStringList(it.value()));

    const QJsonObject data {
        { "generic", QJsonArray() },
        { "domains", byDomain }
    };

    const QString js = QStringLiteral(R"JS(
(function (data) {
    let selectors = data.generic;
    const parts = location.hostname.split('.');
    for (let i = 0; i < parts.length; i++) {
        const d = parts.slice(i).join('.');
        if (Object.hasOwn(data.domains, d))
            selectors = selectors.concat(data.domains[d]);
    }
    const style = document.createElement('style');
    style.textContent = selectors
        .map(s => s + '{display:none !important}').join('\n');
    const add = () => (document.head || document.documentElement).appendChild(style);
    if (document.documentElement) add();
    else document.addEventListener('DOMContentLoaded', add);
})(
)JS") + QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact))
      + QStringLiteral(");");

    QWebEngineScript script;
    script.setName("adblock-cosmetic");
    script.setSourceCode(js);
    script.setInjectionPoint(QWebEngineScript::DocumentCreation);
    script.setWorldId(QWebEngineScript::ApplicationWorld);
    script.setRunsOnSubFrames(true);
    profile->scripts()->insert(script);
}

void AdBlocker::install(QWebEngineProfile *profile)
{
    profile->setUrlRequestInterceptor(this);

    profile->cookieStore()->setCookieFilter(
        [](const QWebEngineCookieStore::FilterRequest &r) {
            return !r.thirdParty;
        });

    injectCosmeticFilter(profile);

    QWebEngineScript yt;
    yt.setName("youtube-ad-skip");
    yt.setInjectionPoint(QWebEngineScript::DocumentReady);
    yt.setWorldId(QWebEngineScript::ApplicationWorld);
    yt.setSourceCode(QStringLiteral(R"JS(
(function () {
    if (!/(^|\.)youtube\.com$/.test(location.hostname)) return;
    let wasMuted = null;
    setInterval(() => {
        const video = document.querySelector('#movie_player video');
        if (!video) return;
        if (document.querySelector('#movie_player.ad-showing')) {
            if (wasMuted === null) wasMuted = video.muted;
            video.muted = true;
            if (Number.isFinite(video.duration))
                video.currentTime = video.duration;
            document.querySelector(
                '.ytp-skip-ad-button, .ytp-ad-skip-button-modern')?.click();
        } else if (wasMuted !== null) {
            video.muted = wasMuted;
            wasMuted = null;
        }
    }, 300);
})();
)JS"));
    profile->scripts()->insert(yt);
}