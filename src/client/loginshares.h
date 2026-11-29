// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "loginmount.h"

#include <QList>
#include <QString>

// A person's shares to mount at login (SPEC §11a), kept in their own
// ~/.config/anchoragerc ("Login Mounts"). Shared by the window and anchorage-login.
// Passwords are never kept here: they are in KWallet (wallet.h).
namespace anchorage::loginshares
{

struct Share {
    QString id; // stable key in the file
    login::Request request; // without the password
    QString title() const; // "Media on nas.local"
    QString source() const; // //nas.local/Media or nas.local:/export/photos
};

QList<Share> load();
void save(const QList<Share> &shares);
// Adds or replaces (by id; a new id is made when empty). Returns the stored share.
Share put(Share share);
void remove(const QString &id);

// The default folder for a new login mount: <mediaBase>/<user>/<last part of the share>.
QString defaultFolder(const QString &mediaBase, const QString &user, const QString &share);
// Where to put a new login mount: /run/media (UDisks on Fedora and Kubuntu 26.04), or
// /media when the person already has /media/<user> but no /run/media/<user> (older Ubuntu).
// The helper accepts both.
QString mediaBase(const QString &user);

} // namespace anchorage::loginshares
