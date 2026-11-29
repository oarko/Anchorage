// SPDX-License-Identifier: GPL-3.0-or-later
#include "loginmount.h"

#include "mountplan.h"
#include "mountpolicy.h"

#include <QRegularExpression>

#include <algorithm>

namespace anchorage::login
{

namespace
{
bool hasControl(const QString &s)
{
    return std::any_of(s.cbegin(), s.cend(), [](QChar c) {
        return c.category() == QChar::Other_Control || c.category() == QChar::Other_Format || c == QChar::LineSeparator
            || c == QChar::ParagraphSeparator;
    });
}

// A share name or one folder of it: what Connect to Server accepts (SPEC §12).
bool goodSegment(const QString &s)
{
    return !s.isEmpty() && s.size() <= 255 && s != QLatin1String(".") && s != QLatin1String("..") && !hasControl(s)
        && !s.contains(QLatin1Char('\\')) && !s.contains(QLatin1Char(',')) && !s.contains(QLatin1Char('#')) && s.trimmed() == s;
}
} // namespace

QStringList smbVersions()
{
    return {QStringLiteral("1.0"), QStringLiteral("2.0"), QStringLiteral("2.1"), QStringLiteral("3.0"), QStringLiteral("3.02"), QStringLiteral("3.1.1")};
}

QStringList nfsVersions()
{
    return {QStringLiteral("3"), QStringLiteral("4"), QStringLiteral("4.0"), QStringLiteral("4.1"), QStringLiteral("4.2")};
}

QStringList mediaBases()
{
    return {QStringLiteral("/run/media"), QStringLiteral("/media")};
}

QString mediaBaseOf(const QString &folder, const QString &user, const QStringList &bases)
{
    for (const QString &base : bases) {
        const QString mine = base + QLatin1Char('/') + user + QLatin1Char('/');
        if (folder.startsWith(mine) && !folder.mid(mine.size()).contains(QLatin1Char('/')) && goodSegment(folder.mid(mine.size()))) {
            return base;
        }
    }
    return {};
}

Plan planMount(const Request &r, const Caller &caller, const QList<mounts::Mount> &current, const QStringList &mediaBases)
{
    Plan p;
    if (!caller.fullAccess() && !caller.netMount) {
        p.errors.append(QStringLiteral("Only members of netmount or driveadmins and administrators can mount shares at login."));
        return p;
    }
    if (caller.name.isEmpty() || caller.name.contains(QLatin1Char('/')) || caller.home.isEmpty()) {
        p.errors.append(QStringLiteral("Could not tell who is asking."));
        return p;
    }

    static const QRegularExpression host(QRegularExpression::anchoredPattern(QStringLiteral("^[A-Za-z0-9](?:[A-Za-z0-9._-]{0,251}[A-Za-z0-9])?$|^\\[[0-9A-Fa-f:.]{2,45}\\]$")));
    if (!host.match(r.server).hasMatch()) {
        p.errors.append(QStringLiteral("The server name is not valid."));
    }

    if (r.protocol == Protocol::Smb) {
        const QStringList parts = r.share.split(QLatin1Char('/'));
        if (r.share.size() > 1024 || !std::all_of(parts.cbegin(), parts.cend(), goodSegment)) {
            p.errors.append(QStringLiteral("The share name is not valid."));
        }
        if (r.user.size() > 256 || hasControl(r.user) || r.user.contains(QLatin1Char('/')) || r.user.contains(QLatin1Char(',')) || r.user.trimmed() != r.user) {
            p.errors.append(QStringLiteral("The user name is not valid."));
        }
        if (r.password.size() > 1024 || hasControl(r.password)) {
            p.errors.append(QStringLiteral("The password can't contain line breaks."));
        }
        if (r.domain.size() > 256 || hasControl(r.domain) || r.domain.contains(QLatin1Char('/')) || r.domain.contains(QLatin1Char(','))) {
            p.errors.append(QStringLiteral("The domain is not valid."));
        }
        if (r.user.isEmpty() && (!r.password.isEmpty() || !r.domain.isEmpty())) {
            p.errors.append(QStringLiteral("A password needs a user name."));
        }
        if (!r.version.isEmpty() && !smbVersions().contains(r.version)) {
            p.errors.append(QStringLiteral("The SMB version must be one of %1.").arg(smbVersions().join(QStringLiteral(", "))));
        }
    } else {
        const QStringList parts = r.share.mid(1).split(QLatin1Char('/'));
        if (!r.share.startsWith(QLatin1Char('/')) || r.share.size() > 1024 || r.share == QLatin1String("/")
            || !std::all_of(parts.cbegin(), parts.cend(), [](const QString &s) {
                   // Export paths may have spaces; still no control characters, '.' or '..'.
                   return !s.isEmpty() && s != QLatin1String(".") && s != QLatin1String("..") && !hasControl(s) && !s.contains(QLatin1Char(','));
               })) {
            p.errors.append(QStringLiteral("The export must be an absolute path, such as /export/photos."));
        }
        if (!r.user.isEmpty() || !r.password.isEmpty() || !r.domain.isEmpty()) {
            p.errors.append(QStringLiteral("NFS shares don't take a user name or password."));
        }
        if (!r.version.isEmpty() && !nfsVersions().contains(r.version)) {
            p.errors.append(QStringLiteral("The NFS version must be one of %1.").arg(nfsVersions().join(QStringLiteral(", "))));
        }
    }

    // The folder: <mediaBase>/<caller>/<name>, or inside the caller's home folder.
    if (const QString e = policy::checkPathSyntax(r.folder); !e.isEmpty()) {
        p.errors.append(e);
    } else {
        const QString home = caller.home.endsWith(QLatin1Char('/')) ? caller.home : caller.home + QLatin1Char('/');
        if (!mediaBaseOf(r.folder, caller.name, mediaBases).isEmpty()) {
            p.place = Place::Media;
        } else if (r.folder.startsWith(home) && r.folder.size() > home.size() && home.size() > 1) {
            p.place = Place::Home;
        } else {
            p.errors.append(QStringLiteral("A share mounted at login goes in %1/%2/<name> or in a folder inside your home folder.")
                                .arg(mediaBases.value(0), caller.name));
        }
        if (mounting::mountedAt(current, r.folder)) {
            p.errors.append(QStringLiteral("Something is already mounted at %1.").arg(r.folder));
        }
    }
    if (!p.ok()) {
        return p;
    }

    // Built here, never taken from the request (SPEC §11a, CLAUDE.md rule 8).
    p.options = {QStringLiteral("nosuid"), QStringLiteral("nodev"), r.readOnly ? QStringLiteral("ro") : QStringLiteral("rw")};
    if (r.protocol == Protocol::Smb) {
        p.type = QStringLiteral("cifs");
        p.source = QStringLiteral("//%1/%2").arg(r.server, r.share);
        p.options << QStringLiteral("uid=%1").arg(caller.uid) << QStringLiteral("gid=%1").arg(caller.gid) << QStringLiteral("file_mode=0600")
                  << QStringLiteral("dir_mode=0700");
        if (r.user.isEmpty()) {
            p.options << QStringLiteral("guest");
        } else {
            p.needsCredentials = true;
        }
        if (!r.version.isEmpty()) {
            p.options << QStringLiteral("vers=") + r.version;
        }
    } else {
        p.type = QStringLiteral("nfs");
        p.source = r.server + QLatin1Char(':') + r.share;
        // 10C: a read-only share gives up after about a minute when the server is gone;
        // anything written to waits for the server, so no data is lost.
        if (r.readOnly) {
            p.options << QStringLiteral("soft") << QStringLiteral("timeo=150") << QStringLiteral("retrans=3");
        } else {
            p.options << QStringLiteral("hard");
        }
        if (!r.version.isEmpty()) {
            p.options << QStringLiteral("vers=") + r.version;
        }
    }
    return p;
}

QStringList parseRecord(const QByteArray &data)
{
    QStringList out;
    for (const QByteArray &line : data.split('\n')) {
        const QString folder = QString::fromUtf8(line);
        if (!folder.isEmpty() && policy::checkPathSyntax(folder).isEmpty() && !out.contains(folder)) {
            out.append(folder);
        }
    }
    return out;
}

QByteArray serializeRecord(const QStringList &folders)
{
    QByteArray out;
    for (const QString &f : folders) {
        out += f.toUtf8() + '\n';
    }
    return out;
}

bool isUnreachable(const QString &message)
{
    // mount.cifs: "mount error(113): Could not connect" / error(112) host is down /
    // error(101) network unreachable / error(110) timed out / error(111) refused (nothing
    // listening yet), "could not resolve address"; mount.nfs: the same words from libc.
    static const QRegularExpression re(QStringLiteral("error\\((101|110|111|112|113)\\)|could not resolve|unknown server|name or service not known"
                                                      "|no route to host|network is unreachable|host is down|connection timed out|timed out"
                                                      "|connection refused|temporary failure in name resolution"),
                                       QRegularExpression::CaseInsensitiveOption);
    return re.match(message).hasMatch();
}

bool isLoginMountType(const mounts::Mount &m)
{
    return policy::isNetworkType(m.fsType);
}

} // namespace anchorage::login
