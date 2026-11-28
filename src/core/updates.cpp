// SPDX-License-Identifier: GPL-3.0-or-later
#include "updates.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

namespace anchorage::updates
{

namespace
{
// Splits "v0.9.0~beta2" into {"0.9.0", "beta2"}.
std::pair<QStringView, QStringView> split(QStringView v)
{
    if (v.startsWith(QLatin1Char('v')) || v.startsWith(QLatin1Char('V'))) {
        v = v.mid(1);
    }
    for (qsizetype i = 0; i < v.size(); ++i) {
        if (v[i] == QLatin1Char('~') || v[i] == QLatin1Char('-')) {
            return {v.left(i), v.mid(i + 1)};
        }
    }
    return {v, {}};
}

// Compares runs of digits as numbers and everything else as text: beta2 < beta10 < rc1.
int compareParts(QStringView a, QStringView b)
{
    qsizetype i = 0;
    qsizetype j = 0;
    while (i < a.size() && j < b.size()) {
        const bool da = a[i].isDigit();
        const bool db = b[j].isDigit();
        qsizetype ei = i;
        qsizetype ej = j;
        while (ei < a.size() && a[ei].isDigit() == da && a[ei] != QLatin1Char('.')) {
            ++ei;
        }
        while (ej < b.size() && b[ej].isDigit() == db && b[ej] != QLatin1Char('.')) {
            ++ej;
        }
        const QStringView ra = a.mid(i, ei - i);
        const QStringView rb = b.mid(j, ej - j);
        int c = 0;
        if (da && db) {
            // Numbers: drop leading zeros, then the longer one is larger.
            QStringView na = ra;
            QStringView nb = rb;
            while (na.size() > 1 && na.front() == QLatin1Char('0')) {
                na = na.mid(1);
            }
            while (nb.size() > 1 && nb.front() == QLatin1Char('0')) {
                nb = nb.mid(1);
            }
            c = na.size() != nb.size() ? (na.size() < nb.size() ? -1 : 1) : na.compare(nb);
        } else if (da != db) {
            c = da ? 1 : -1; // "1.0.1" > "1.0.a"
        } else {
            c = ra.compare(rb, Qt::CaseInsensitive);
        }
        if (c != 0) {
            return c < 0 ? -1 : 1;
        }
        i = ei;
        j = ej;
        if (i < a.size() && a[i] == QLatin1Char('.')) {
            ++i;
        }
        if (j < b.size() && b[j] == QLatin1Char('.')) {
            ++j;
        }
    }
    if (i < a.size()) {
        return 1; // 1.0.1 > 1.0
    }
    return j < b.size() ? -1 : 0;
}
} // namespace

QString channelName(Channel channel)
{
    switch (channel) {
    case Channel::Unanswered:
        return {};
    case Channel::Off:
        return QStringLiteral("off");
    case Channel::Stable:
        return QStringLiteral("stable");
    case Channel::Beta:
        return QStringLiteral("beta");
    case Channel::Nightly:
        return QStringLiteral("nightly");
    }
    return {};
}

std::optional<Channel> parseChannel(QStringView word)
{
    for (Channel c : {Channel::Off, Channel::Stable, Channel::Beta, Channel::Nightly}) {
        if (word == channelName(c)) {
            return c;
        }
    }
    return std::nullopt;
}

Channel defaultChannel(bool betaBuild)
{
    return betaBuild ? Channel::Beta : Channel::Stable;
}

int intervalHours(Channel channel)
{
    return channel == Channel::Nightly ? 6 : 24;
}

int compareVersions(QStringView a, QStringView b)
{
    const auto [baseA, preA] = split(a);
    const auto [baseB, preB] = split(b);
    if (const int c = compareParts(baseA, baseB); c != 0) {
        return c;
    }
    if (preA.isEmpty() || preB.isEmpty()) {
        return preA.isEmpty() == preB.isEmpty() ? 0 : (preA.isEmpty() ? 1 : -1);
    }
    return compareParts(preA, preB);
}

Result<QList<Release>> parseReleases(QByteArrayView json, QStringView repository)
{
    using R = Result<QList<Release>>;
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(json.toByteArray(), &error);
    if (error.error != QJsonParseError::NoError || !doc.isArray()) {
        return R::failure(QStringLiteral("GitHub's reply wasn't a list of releases."));
    }
    const QString pagePrefix = QStringLiteral("https://github.com/") + repository + QStringLiteral("/releases/");
    QList<Release> out;
    for (const QJsonValue &v : doc.array()) {
        const QJsonObject o = v.toObject();
        Release r;
        r.tag = o.value(QLatin1String("tag_name")).toString();
        r.page = o.value(QLatin1String("html_url")).toString();
        r.prerelease = o.value(QLatin1String("prerelease")).toBool();
        if (o.value(QLatin1String("draft")).toBool() || r.tag.isEmpty() || r.tag.size() > 64 || !r.page.startsWith(pagePrefix)) {
            continue;
        }
        // Tags are shown in the status bar: plain version characters only.
        bool plain = true;
        for (const QChar c : std::as_const(r.tag)) {
            plain = plain && (c.isLetterOrNumber() || c == QLatin1Char('.') || c == QLatin1Char('-') || c == QLatin1Char('_')) && c.unicode() < 128;
        }
        if (!plain) {
            continue;
        }
        r.nightly = r.tag.startsWith(QLatin1String("nightly"), Qt::CaseInsensitive);
        r.version = (r.tag.startsWith(QLatin1Char('v')) || r.tag.startsWith(QLatin1Char('V'))) ? r.tag.mid(1) : r.tag;
        out.append(r);
    }
    return out;
}

std::optional<Release> newerRelease(const QList<Release> &releases, QStringView installed, Channel channel)
{
    if (channel == Channel::Unanswered || channel == Channel::Off) {
        return std::nullopt;
    }
    std::optional<Release> best;
    for (const Release &r : releases) {
        if (r.nightly) {
            // Nightly builds have no version order of their own yet (SPEC §12b): they are
            // only offered once CI publishes them, and only on the Nightly channel.
            continue;
        }
        const bool isPre = r.prerelease || !split(r.version).second.isEmpty();
        if (isPre && channel == Channel::Stable) {
            continue;
        }
        if (compareVersions(r.version, installed) > 0 && (!best || compareVersions(r.version, best->version) > 0)) {
            best = r;
        }
    }
    return best;
}

} // namespace anchorage::updates
