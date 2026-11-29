// SPDX-License-Identifier: GPL-3.0-or-later
#include "wallet.h"

#include <KWallet>

#include <memory>

namespace anchorage::wallet
{

namespace
{
const QString folder = QStringLiteral("Anchorage");

std::unique_ptr<KWallet::Wallet> open(WId window, bool create)
{
    if (!KWallet::Wallet::isEnabled()) {
        return nullptr;
    }
    std::unique_ptr<KWallet::Wallet> w(KWallet::Wallet::openWallet(KWallet::Wallet::NetworkWallet(), window, KWallet::Wallet::Synchronous));
    if (!w || !w->isOpen()) {
        return nullptr;
    }
    if (!w->hasFolder(folder)) {
        if (!create || !w->createFolder(folder)) {
            return create ? nullptr : std::move(w);
        }
    }
    if (w->hasFolder(folder) && !w->setFolder(folder)) {
        return nullptr;
    }
    return w;
}
} // namespace

QString key(const QString &server, const QString &user)
{
    return QStringLiteral("smb://%1@%2").arg(user, server);
}

Password read(const QString &server, const QString &user, WId window)
{
    Password out;
    auto w = open(window, false);
    if (!w) {
        return out;
    }
    out.status = Status::NotSaved;
    if (w->currentFolder() != folder || !w->hasEntry(key(server, user))) {
        return out;
    }
    QString password;
    if (w->readPassword(key(server, user), password) == 0) {
        out.status = Status::Ok;
        out.password = password;
    }
    return out;
}

bool store(const QString &server, const QString &user, const QString &password, WId window)
{
    auto w = open(window, true);
    return w && w->writePassword(key(server, user), password) == 0;
}

void forget(const QString &server, const QString &user, WId window)
{
    auto w = open(window, false);
    if (w && w->currentFolder() == folder) {
        (void)w->removeEntry(key(server, user));
    }
}

} // namespace anchorage::wallet
