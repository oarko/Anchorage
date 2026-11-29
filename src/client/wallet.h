// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>
#include <QtGui/qwindowdefs.h>

// Passwords for login mounts (SPEC §11a), in the person's KWallet: folder "Anchorage",
// one entry per server name and user name. Never written anywhere else, never logged.
namespace anchorage::wallet
{

enum class Status {
    Ok,
    NotSaved, // the wallet opened, but has no password for this server and user
    Unavailable, // KWallet is off, or the wallet stayed locked (closed unlock prompt)
};

struct Password {
    Status status = Status::Unavailable;
    QString password;
};

// Opening a locked wallet shows KWallet's own unlock prompt; `window` is its parent (0: none).
Password read(const QString &server, const QString &user, WId window = 0);
bool store(const QString &server, const QString &user, const QString &password, WId window = 0);
void forget(const QString &server, const QString &user, WId window = 0);

// The entry name: "smb://<user>@<server>".
QString key(const QString &server, const QString &user);

} // namespace anchorage::wallet
