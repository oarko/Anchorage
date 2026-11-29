// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "caller.h"
#include "mounts.h"

#include <QList>
#include <QString>
#include <QStringList>

// Mount at login (SPEC §11a): the rules for the helper's "mountlogin" and "unmountlogin"
// actions. Pure functions; the service (fstabservice.cpp) does the file and mount work.
//
// A login mount is a person's own SMB or NFS share, mounted without an fstab line at
// /run/media/<user>/<name> or at an empty folder of theirs inside their home folder.
// Everything here is checked again in the helper: the request comes from the person's
// own login program, which they control.
namespace anchorage::login
{

enum class Protocol { Smb, Nfs };

struct Request {
    Protocol protocol = Protocol::Smb;
    QString server; // nas.local, 192.168.1.20, [fd00::20]
    QString share; // SMB: "Media" or "Media/Films"; NFS: "/export/photos"
    QString folder; // where to mount it (absolute)
    QString user; // SMB only; empty = guest
    QString password; // SMB only; never logged or returned
    QString domain; // SMB only, optional
    bool readOnly = false;
    QString version; // SMB "1.0".."3.1.1" or NFS "3".."4.2"; empty = negotiate
};

// Where a folder may be.
enum class Place {
    Media, // <mediaBase>/<caller>/<one name>: made by the helper
    Home, // an existing empty folder owned by the caller inside their home folder
};

struct Plan {
    QStringList errors;
    Place place = Place::Media;
    QString type; // cifs or nfs
    QString source; // //server/share or server:/export
    QStringList options; // without credentials= (added by the service, SMB with a user only)
    bool needsCredentials = false; // SMB with a user name
    bool ok() const { return errors.isEmpty(); }
};

// Where UDisks puts a person's drives: /run/media/<user> (Fedora, Kubuntu 26.04) or
// /media/<user> (older Ubuntu). Either is the person's own, so both are accepted.
QStringList mediaBases();

// Checks a request and builds the mount command. `mediaBases`: mediaBases(), or test folders.
Plan planMount(const Request &request, const Caller &caller, const QList<mounts::Mount> &current, const QStringList &mediaBases);
// The media base `folder` is in (for the caller), or empty.
QString mediaBaseOf(const QString &folder, const QString &user, const QStringList &mediaBases);

// SMB and NFS versions the person may choose (9A).
QStringList smbVersions();
QStringList nfsVersions();

// The record of a person's login mounts (/run/anchorage/login/<uid>): one folder per line.
QStringList parseRecord(const QByteArray &data);
QByteArray serializeRecord(const QStringList &folders);

// Whether a failed mount means "the server can't be reached" (no network yet, away from
// home): the login program then waits and tries again when the network changes (5A).
// Anything else (wrong password, no such share, refused) is told to the person.
bool isUnreachable(const QString &mountMessage);

// Whether `m` is a network mount the login actions may unmount.
bool isLoginMountType(const mounts::Mount &m);

} // namespace anchorage::login
