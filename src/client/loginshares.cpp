// SPDX-License-Identifier: GPL-3.0-or-later
#include "loginshares.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <QFileInfo>
#include <QUuid>

namespace anchorage::loginshares
{

namespace
{
KConfigGroup root()
{
    return KSharedConfig::openConfig(QStringLiteral("anchoragerc"))->group(QStringLiteral("Login Mounts"));
}
} // namespace

QString Share::title() const
{
    const QString name = request.share.section(QLatin1Char('/'), -1, -1, QString::SectionSkipEmpty);
    return QStringLiteral("%1 on %2").arg(name.isEmpty() ? request.share : name, request.server);
}

QString Share::source() const
{
    return request.protocol == login::Protocol::Smb ? QStringLiteral("//%1/%2").arg(request.server, request.share)
                                                    : request.server + QLatin1Char(':') + request.share;
}

QList<Share> load()
{
    QList<Share> out;
    KConfigGroup g = root();
    QStringList ids = g.groupList();
    ids.sort();
    for (const QString &id : std::as_const(ids)) {
        const KConfigGroup s = g.group(id);
        Share share;
        share.id = id;
        login::Request &r = share.request;
        r.protocol = s.readEntry("Protocol", QString()) == QLatin1String("nfs") ? login::Protocol::Nfs : login::Protocol::Smb;
        r.server = s.readEntry("Server", QString());
        r.share = s.readEntry("Share", QString());
        r.folder = s.readEntry("Folder", QString());
        r.user = s.readEntry("User", QString());
        r.domain = s.readEntry("Domain", QString());
        r.readOnly = s.readEntry("ReadOnly", false);
        r.version = s.readEntry("Version", QString());
        if (!r.server.isEmpty() && !r.share.isEmpty() && !r.folder.isEmpty()) {
            out.append(share);
        }
    }
    return out;
}

void save(const QList<Share> &shares)
{
    KConfigGroup g = root();
    g.deleteGroup();
    for (const Share &share : shares) {
        KConfigGroup s = g.group(share.id);
        const login::Request &r = share.request;
        s.writeEntry("Protocol", r.protocol == login::Protocol::Nfs ? QStringLiteral("nfs") : QStringLiteral("smb"));
        s.writeEntry("Server", r.server);
        s.writeEntry("Share", r.share);
        s.writeEntry("Folder", r.folder);
        s.writeEntry("User", r.user);
        s.writeEntry("Domain", r.domain);
        s.writeEntry("ReadOnly", r.readOnly);
        s.writeEntry("Version", r.version);
    }
    g.sync();
}

Share put(Share share)
{
    share.request.password.clear();
    if (share.id.isEmpty()) {
        share.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }
    QList<Share> all = load();
    const auto it = std::find_if(all.begin(), all.end(), [&](const Share &s) {
        return s.id == share.id;
    });
    if (it != all.end()) {
        *it = share;
    } else {
        all.append(share);
    }
    save(all);
    return share;
}

void remove(const QString &id)
{
    QList<Share> all = load();
    all.erase(std::remove_if(all.begin(), all.end(),
                             [&](const Share &s) {
                                 return s.id == id;
                             }),
              all.end());
    save(all);
}

QString defaultFolder(const QString &mediaBase, const QString &user, const QString &share)
{
    QString name = share.section(QLatin1Char('/'), -1, -1, QString::SectionSkipEmpty);
    if (name.isEmpty()) {
        name = QStringLiteral("share");
    }
    return mediaBase + QLatin1Char('/') + user + QLatin1Char('/') + name;
}

QString mediaBase(const QString &user)
{
    const bool oldStyle = QFileInfo::exists(QStringLiteral("/media/") + user) && !QFileInfo::exists(QStringLiteral("/run/media/") + user);
    return oldStyle ? QStringLiteral("/media") : QStringLiteral("/run/media");
}

} // namespace anchorage::loginshares
