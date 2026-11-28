// SPDX-License-Identifier: GPL-3.0-or-later
#include "updatecheck.h"

#include "config-anchorage.h"
#include "datasource.h"
#include "logging.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <QPointer>

using namespace anchorage;

namespace
{
KConfigGroup state()
{
    return KSharedConfig::openStateConfig()->group(QStringLiteral("Updates"));
}
} // namespace

UpdateChecker::UpdateChecker(DataSource *source, QString installedVersion, QObject *parent)
    : QObject(parent)
    , m_source(source)
    , m_installed(std::move(installedVersion))
{
    // Look once an hour whether a check is due: a timer for the whole interval would be
    // late after the computer has been asleep.
    m_timer.setInterval(60 * 60 * 1000);
    connect(&m_timer, &QTimer::timeout, this, &UpdateChecker::checkIfDue);
}

void UpdateChecker::setChannel(updates::Channel channel)
{
    if (!ANCHORAGE_UPDATE_CHECK) {
        channel = updates::Channel::Off;
    }
    if (channel == m_channel) {
        return;
    }
    const bool changed = m_channel != updates::Channel::Unanswered && m_channel != updates::Channel::Off;
    m_channel = channel;
    if (channel == updates::Channel::Unanswered || channel == updates::Channel::Off) {
        m_timer.stop();
        show(std::nullopt);
        return;
    }
    // What was found last time, if it is still newer and on this channel.
    KConfigGroup g = state();
    updates::Release last;
    last.tag = g.readEntry("Tag", QString());
    last.version = g.readEntry("Version", QString());
    last.prerelease = g.readEntry("Prerelease", false);
    last.page = g.readEntry("Page", QString());
    show(last.tag.isEmpty() ? std::nullopt : updates::newerRelease({last}, m_installed, channel));
    m_timer.start();
    if (changed || g.readEntry("Channel", QString()) != updates::channelName(channel)) {
        // Another channel: what counts as newer changed, so ask now.
        g.deleteEntry("LastCheck");
    }
    // After the window is up, never in the middle of building it.
    QTimer::singleShot(0, this, &UpdateChecker::checkIfDue);
}

void UpdateChecker::checkIfDue()
{
    if (m_channel == updates::Channel::Unanswered || m_channel == updates::Channel::Off || m_busy) {
        return;
    }
    const QDateTime last = state().readEntry("LastCheck", QDateTime());
    const QDateTime now = m_now();
    // A last check in the future means the clock was changed: check again.
    if (last.isValid() && last <= now && last.secsTo(now) < qint64(updates::intervalHours(m_channel)) * 3600) {
        return;
    }
    check();
}

void UpdateChecker::check()
{
    m_busy = true;
    const updates::Channel channel = m_channel;
    m_source->fetchReleases([self = QPointer<UpdateChecker>(this), channel](const Result<QByteArray> &reply) {
        if (self) {
            self->finished(channel, reply);
        }
    });
}

void UpdateChecker::finished(updates::Channel channel, const Result<QByteArray> &reply)
{
    {
        m_busy = false;
        if (channel != m_channel) {
            QTimer::singleShot(0, this, &UpdateChecker::checkIfDue); // changed while asking
            return;
        }
        KConfigGroup g = state();
        // Failed checks are retried at the next hourly look, not hammered.
        g.writeEntry("LastCheck", m_now());
        g.writeEntry("Channel", updates::channelName(channel));
        if (!reply.ok()) {
            qCInfo(logging::helper).noquote() << "Couldn't check for new versions:" << reply.error();
            g.writeEntry("LastCheck", m_now().addSecs(qint64(1 - updates::intervalHours(channel)) * 3600));
            g.sync();
            return;
        }
        const auto releases = updates::parseReleases(*reply, QStringLiteral(ANCHORAGE_REPOSITORY));
        if (!releases.ok()) {
            qCInfo(logging::helper).noquote() << "Couldn't check for new versions:" << releases.error();
            g.sync();
            return;
        }
        const auto newer = updates::newerRelease(*releases, m_installed, channel);
        g.writeEntry("Tag", newer ? newer->tag : QString());
        g.writeEntry("Version", newer ? newer->version : QString());
        g.writeEntry("Prerelease", newer ? newer->prerelease : false);
        g.writeEntry("Page", newer ? newer->page : QString());
        g.sync();
        qCInfo(logging::helper).noquote() << (newer ? QStringLiteral("A new version is available: %1").arg(newer->tag)
                                                    : QStringLiteral("Checked for new versions: this is the newest."));
        show(newer);
    }
}

void UpdateChecker::show(const std::optional<updates::Release> &release)
{
    if (release == m_available) {
        return;
    }
    m_available = release;
    Q_EMIT availableChanged();
}
