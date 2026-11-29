// SPDX-License-Identifier: GPL-3.0-or-later
// libFuzzer target for the helper's "mountlogin" rules (src/core/loginmount.cpp, SPEC §11a).
// Input: [flags byte] then NUL-separated fields: server, share, folder, user, password,
// domain, version. Whatever the input, an accepted plan must mount only in the caller's own
// places, with options the helper built (nothing from the request can add an option).
#include "loginmount.h"

#include <QStringList>

#include <cstdint>

using namespace anchorage;

namespace
{
[[noreturn]] void fail()
{
    __builtin_trap();
}
} // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    if (size < 1) {
        return 0;
    }
    const uint8_t flags = data[0];
    const QList<QByteArray> parts = QByteArray(reinterpret_cast<const char *>(data + 1), static_cast<qsizetype>(size - 1)).split('\0');
    const auto field = [&parts](int i) {
        return QString::fromUtf8(parts.value(i));
    };
    Caller c;
    c.uid = 1000;
    c.gid = 1000;
    c.name = QStringLiteral("anna");
    c.home = QStringLiteral("/home/anna");
    c.netMount = flags & 1;
    c.driveAdmin = flags & 2;
    c.sudo = flags & 4;
    login::Request r;
    r.protocol = (flags & 8) ? login::Protocol::Nfs : login::Protocol::Smb;
    r.readOnly = flags & 16;
    r.server = field(0);
    r.share = field(1);
    r.folder = field(2);
    r.user = field(3);
    r.password = field(4);
    r.domain = field(5);
    r.version = field(6);

    const login::Plan p = login::planMount(r, c, {}, login::mediaBases());
    if (!p.ok()) {
        return 0;
    }
    if (!c.netMount && !c.fullAccess()) {
        fail();
    }
    const bool media = r.folder.startsWith(QLatin1String("/run/media/anna/")) || r.folder.startsWith(QLatin1String("/media/anna/"));
    if (!media && !r.folder.startsWith(QLatin1String("/home/anna/"))) {
        fail();
    }
    if (r.folder.contains(QLatin1String("/../")) || r.folder.endsWith(QLatin1String("/..")) || r.folder.contains(QLatin1Char('\n'))) {
        fail();
    }
    // Options: exactly what the helper builds, and no field can smuggle a comma into them.
    QStringList allowed = {QStringLiteral("nosuid"), QStringLiteral("nodev"), QStringLiteral("ro"), QStringLiteral("rw"), QStringLiteral("uid=1000"),
                           QStringLiteral("gid=1000"), QStringLiteral("file_mode=0600"), QStringLiteral("dir_mode=0700"), QStringLiteral("guest"),
                           QStringLiteral("soft"), QStringLiteral("hard"), QStringLiteral("timeo=150"), QStringLiteral("retrans=3")};
    for (const QString &v : login::smbVersions() + login::nfsVersions()) {
        allowed.append(QStringLiteral("vers=") + v);
    }
    if (!p.options.contains(QLatin1String("nosuid")) || !p.options.contains(QLatin1String("nodev"))) {
        fail();
    }
    for (const QString &o : p.options) {
        if (!allowed.contains(o)) {
            fail();
        }
    }
    if (p.source.contains(QLatin1Char(',')) || p.source.contains(QLatin1Char('\n')) || p.source.startsWith(QLatin1Char('-'))) {
        fail();
    }
    if (p.needsCredentials && (r.password.contains(QLatin1Char('\n')) || r.user.contains(QLatin1Char('\n')) || r.domain.contains(QLatin1Char('\n')))) {
        fail(); // the credentials file has one "key=value" per line
    }
    return 0;
}
