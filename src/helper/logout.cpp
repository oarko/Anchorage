// SPDX-License-Identifier: GPL-3.0-or-later
// anchorage-logout <uid>: unmounts a person's login mounts when their last session has
// ended (SPEC §11a). Run as root by systemd, from a drop-in for user@.service
// (ExecStopPost=+...), so it works even though the closing session can't ask polkit.
//
// It takes nothing but a user ID, reads only the fixed root-only record
// /run/anchorage/login/<uid> written by the helper, and unmounts only folders listed there
// that are still network mounts.
#include "fstabservice.h"
#include "logging.h"

#include <QCoreApplication>

#include <cstdio>
#include <unistd.h>

using namespace anchorage;

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    bool ok = false;
    const uint uid = args.size() == 2 ? args.at(1).toUInt(&ok) : 0;
    if (!ok || args.at(1) != QString::number(uid)) {
        (void)std::fputs("usage: anchorage-logout <uid>\n", stderr);
        return 2;
    }
    if (::geteuid() != 0) {
        (void)std::fputs("anchorage-logout: must be run as root (by systemd)\n", stderr);
        return 1;
    }
    const auto paths = service::systemPaths();
    for (const QString &line : service::logoutCleanup(paths, static_cast<uid_t>(uid), service::systemRunner())) {
        (void)std::fprintf(stderr, "anchorage-logout: uid %u: %s\n", uid, qPrintable(line));
    }
    return 0;
}
