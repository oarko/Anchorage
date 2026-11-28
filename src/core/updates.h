// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "result.h"

#include <QByteArrayView>
#include <QList>
#include <QString>
#include <QStringView>

#include <optional>

// Checking GitHub for new versions (SPEC §12b). Only the pure parts live here: the
// channel setting, comparing versions and reading GitHub's list of releases. The app does
// the network request; the helper never touches the network.
namespace anchorage::updates
{

// Which releases to tell about. Unanswered: nobody with the right to choose (driveadmins
// or administrators) has answered yet, so nothing is checked.
enum class Channel { Unanswered, Off, Stable, Beta, Nightly };

// The word used in /etc/anchorage/config ("off", "stable", "beta", "nightly"); empty for
// Unanswered.
QString channelName(Channel channel);
// The channel for a word from the config file; nullopt if it isn't one.
std::optional<Channel> parseChannel(QStringView word);
// What a "yes" at the first question means: the channel of the installed build.
Channel defaultChannel(bool betaBuild);
// How often to check, in hours.
int intervalHours(Channel channel);

// Compares versions such as "0.9.0~beta2", "0.9.0-beta3", "v0.9.0" and "0.10.0".
// '~' and '-' start a pre-release part, which sorts before the release itself
// (0.9.0~beta2 < 0.9.0~rc1 < 0.9.0). Returns <0, 0 or >0.
int compareVersions(QStringView a, QStringView b);

struct Release {
    QString tag; // as on GitHub, e.g. "v0.9.0-beta3"
    QString version; // the tag without a leading "v"
    bool prerelease = false;
    bool nightly = false; // tag starts with "nightly"
    QString page; // https://github.com/<repository>/releases/tag/...

    bool operator==(const Release &) const = default;
};

// GitHub's reply to GET /repos/<repository>/releases. Drafts are left out, and so is any
// release whose page isn't on github.com under that repository (the notice opens it).
Result<QList<Release>> parseReleases(QByteArrayView json, QStringView repository);

// The newest release on `channel` that is newer than `installed`, if any.
// Stable: releases only. Beta: pre-releases too. Nightly: nightly builds too.
std::optional<Release> newerRelease(const QList<Release> &releases, QStringView installed, Channel channel);

} // namespace anchorage::updates
