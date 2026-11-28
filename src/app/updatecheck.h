// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "result.h"
#include "updates.h"

#include <QByteArray>

#include <QDateTime>
#include <QObject>
#include <QTimer>

#include <functional>
#include <optional>

class DataSource;

// Checks GitHub for a newer Anchorage (SPEC §12b): at start-up when the last check is
// older than the channel's interval, then again whenever it comes due while Anchorage
// stays open. When and what it last found is kept per user (anchoragestaterc), so the
// notice comes back after a restart without asking GitHub again. It never downloads.
class UpdateChecker : public QObject
{
    Q_OBJECT

public:
    UpdateChecker(DataSource *source, QString installedVersion, QObject *parent = nullptr);

    // From the system-wide settings; Unanswered and Off stop all checks and hide the notice.
    void setChannel(anchorage::updates::Channel channel);
    anchorage::updates::Channel channel() const { return m_channel; }
    const std::optional<anchorage::updates::Release> &available() const { return m_available; }
    // Asks GitHub if the last check is older than the channel's interval (also hourly).
    void checkIfDue();
    // For tests: the clock.
    void setNow(std::function<QDateTime()> now) { m_now = std::move(now); }

Q_SIGNALS:
    // A newer release to show, or nullopt to hide the notice.
    void availableChanged();

private:
    void check();
    void finished(anchorage::updates::Channel channel, const anchorage::Result<QByteArray> &reply);
    void show(const std::optional<anchorage::updates::Release> &release);

    DataSource *m_source;
    QString m_installed;
    anchorage::updates::Channel m_channel = anchorage::updates::Channel::Unanswered;
    std::optional<anchorage::updates::Release> m_available;
    QTimer m_timer;
    bool m_busy = false;
    std::function<QDateTime()> m_now = [] { return QDateTime::currentDateTimeUtc(); };
};
