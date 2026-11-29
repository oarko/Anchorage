// SPDX-License-Identifier: GPL-3.0-or-later
// anchorage-login: mounts a person's own shares when they log in (SPEC §11a).
//
// Started by /etc/xdg/autostart in Plasma sessions. Reads the person's list
// (~/.config/anchoragerc), takes SMB passwords from their KWallet, and asks the helper to
// mount each share (no password prompt: polkit lets netmount, driveadmins and
// administrators do this one thing). Shares whose server can't be reached are tried again
// whenever the network changes (5A); a locked wallet or a refusal gives a notification
// (4A). It quits once nothing is left to do. Unmounting at logout is done by root
// (anchorage-logout), not here.
#include "caller.h"
#include "config-anchorage.h"
#include "helperclient.h"
#include "loginmount.h"
#include "loginshares.h"
#include "logging.h"
#include "mounterrors.h"
#include "mountplan.h"
#include "mounts.h"
#include "requests.h"
#include "wallet.h"

#include <KLocalizedString>
#include <KNotification>

#include <QApplication>
#include <QInputDialog>
#include <QLineEdit>
#include <QNetworkInformation>
#include <QPointer>
#include <QTimer>

#include <unistd.h>

using namespace anchorage;

namespace
{
QString typeOf(const login::Request &r)
{
    return r.protocol == login::Protocol::Smb ? QStringLiteral("cifs") : QStringLiteral("nfs");
}

class LoginAgent : public QObject
{
public:
    explicit LoginAgent(QObject *parent = nullptr)
        : QObject(parent)
    {
        // A fallback for when the network backend can't say that something changed.
        m_retry.setInterval(5 * 60 * 1000);
        connect(&m_retry, &QTimer::timeout, this, &LoginAgent::tryWaiting);
    }

    void start()
    {
        const auto me = resolveCaller(::getuid(), defaultGroupNames());
        if (!me || (!me->netMount && !me->fullAccess())) {
            finishIfIdle(); // not allowed to mount shares at login: nothing to do, quietly
            return;
        }
        m_waiting = loginshares::load();
        qCInfo(logging::network).noquote() << QStringLiteral("Login mounts: %1 in the list").arg(m_waiting.size());
        if (QNetworkInformation::loadBackendByFeatures(QNetworkInformation::Feature::Reachability)) {
            connect(QNetworkInformation::instance(), &QNetworkInformation::reachabilityChanged, this, [this](QNetworkInformation::Reachability r) {
                if (r != QNetworkInformation::Reachability::Disconnected) {
                    qCInfo(logging::network) << "Login mounts: the network changed, trying again";
                    tryWaiting();
                }
            });
        }
        m_retry.start();
        tryWaiting();
    }

private:
    void tryWaiting()
    {
        if (m_busy) {
            return;
        }
        const QList<loginshares::Share> now = m_waiting;
        m_waiting.clear();
        m_toTry = now;
        next();
    }

    void next()
    {
        if (m_toTry.isEmpty()) {
            m_busy = false;
            finishIfIdle();
            return;
        }
        m_busy = true;
        const loginshares::Share share = m_toTry.takeFirst();
        const auto current = mounts::readCurrent();
        if (current && mounting::mountedAt(*current, share.request.folder)) {
            next(); // already mounted (another session, or by hand)
            return;
        }
        login::Request r = share.request;
        if (r.protocol == login::Protocol::Smb && !r.user.isEmpty()) {
            const wallet::Password pw = wallet::read(r.server, r.user);
            if (pw.status != wallet::Status::Ok) {
                notifyNeedsPassword(share, pw.status == wallet::Status::NotSaved
                                               ? i18n("%1 wasn't mounted: its password isn't in your wallet.", share.title())
                                               : i18n("%1 wasn't mounted: the wallet is locked.", share.title()));
                next();
                return;
            }
            r.password = pw.password;
        }
        mount(share, r, false);
    }

    // `typed`: the person typed the password in answer to a notification.
    void mount(const loginshares::Share &share, const login::Request &r, bool typed)
    {
        ++m_inFlight;
        client::run(client::Action::MountLogin, requests::encodeLoginMount(r), nullptr, this, [this, share, typed](const client::Reply &reply) {
            --m_inFlight;
            if (reply.ok()) {
                qCInfo(logging::network).noquote() << QStringLiteral("Login mounts: mounted %1 at %2").arg(share.title(), share.request.folder);
            } else if (reply.status == client::Reply::Status::Failed && login::isUnreachable(reply.message)) {
                qCInfo(logging::network).noquote() << QStringLiteral("Login mounts: %1 can't be reached yet; waiting for the network").arg(share.title());
                m_waiting.append(share);
            } else {
                qCInfo(logging::network).noquote() << QStringLiteral("Login mounts: %1 was not mounted").arg(share.title());
                const QString why = mounterrors::explain(typeOf(share.request), reply.message);
                const QString text = i18n("%1 wasn't mounted.", share.title()) + QLatin1Char('\n') + (why.isEmpty() ? reply.message : why);
                if (share.request.protocol == login::Protocol::Smb && !share.request.user.isEmpty() && reply.message.contains(QLatin1String("error(13)"))) {
                    notifyNeedsPassword(share, text); // a changed password: let them type the new one
                } else {
                    notify(text, {});
                }
            }
            if (!typed) {
                next();
            } else {
                finishIfIdle();
            }
        });
    }

    void notify(const QString &text, const std::function<void(KNotification *)> &addActions)
    {
        auto *n = new KNotification(QStringLiteral("mountFailed"), KNotification::Persistent);
        n->setTitle(i18n("Mount at Login"));
        n->setText(text);
        n->setIconName(QStringLiteral("network-server"));
        if (addActions) {
            addActions(n);
        }
        ++m_open;
        connect(n, &KNotification::closed, this, [this] {
            --m_open;
            QTimer::singleShot(0, this, &LoginAgent::finishIfIdle);
        });
        n->sendEvent();
    }

    // 4A: "Mount…" asks for the password once (and offers nothing else).
    void notifyNeedsPassword(const loginshares::Share &share, const QString &text)
    {
        notify(text, [this, share](KNotification *n) {
            KNotificationAction *action = n->addAction(i18n("Mount…"));
            connect(action, &KNotificationAction::activated, this, [this, share] {
                ++m_open; // keep running while the dialog is open
                bool ok = false;
                const QString password = QInputDialog::getText(nullptr, i18n("Mount %1", share.title()),
                                                               i18n("Password for %1 on %2:", share.request.user, share.request.server),
                                                               QLineEdit::Password, QString(), &ok);
                --m_open;
                if (!ok) {
                    finishIfIdle();
                    return;
                }
                login::Request r = share.request;
                r.password = password;
                mount(share, r, true);
            });
        });
    }

    void finishIfIdle()
    {
        // Still waiting for a server, a notification or a dialog: keep running.
        if (m_busy || m_open > 0 || m_inFlight > 0 || !m_waiting.isEmpty()) {
            return;
        }
        qCInfo(logging::network) << "Login mounts: done";
        QCoreApplication::quit();
    }

    QList<loginshares::Share> m_waiting; // can't be reached yet
    QList<loginshares::Share> m_toTry;
    QTimer m_retry;
    bool m_busy = false;
    int m_open = 0; // notifications and dialogs still open
    int m_inFlight = 0; // mount requests the helper hasn't answered yet
};
} // namespace

int main(int argc, char *argv[])
{
    anchorage::logging::setMessagePattern();
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral(ANCHORAGE_APP_BINARY "-login"));
    app.setQuitOnLastWindowClosed(false); // the password dialog is the only window, briefly
    KLocalizedString::setApplicationDomain(ANCHORAGE_APP_BINARY);
    LoginAgent agent;
    QTimer::singleShot(0, &agent, &LoginAgent::start);
    return app.exec();
}
