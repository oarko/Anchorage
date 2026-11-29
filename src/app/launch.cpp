// SPDX-License-Identifier: GPL-3.0-or-later
#include "launch.h"

#include "logging.h"
#include "mainwindow.h"

#include <KLocalizedString>

#include <QCommandLineParser>

namespace
{
const QString kAddShare = QStringLiteral("add-share");
const QString kMountShare = QStringLiteral("mount-share");
const QString kConnect = QStringLiteral("connect");
const QString kLoginShare = QStringLiteral("login-share");
const QString kShow = QStringLiteral("show");
const QString kDevice = QStringLiteral("device");
} // namespace

namespace launch
{
void addOptions(QCommandLineParser &parser)
{
    parser.addOption({kAddShare, i18n("Open Connect to Server for the share at <url> (smb:// or nfs://), to add it to fstab."), QStringLiteral("url")});
    parser.addOption({kMountShare, i18n("Open Connect to Server for the share at <url>, to mount it at a folder."), QStringLiteral("url")});
    parser.addOption({kLoginShare, i18n("Open Connect to Server for the share at <url>, to mount it for you at every login."), QStringLiteral("url")});
    parser.addOption({kConnect, i18n("Open Connect to Server (for the server in [url], if given).")});
    parser.addOption({kShow, i18n("Show the drive or share that holds <folder>."), QStringLiteral("folder")});
    parser.addOption({kDevice, i18n("Set up the drive <device> (/dev/… or a Solid device ID)."), QStringLiteral("device")});
    parser.addPositionalArgument(QStringLiteral("url"), i18n("With --connect: the server's address."), QStringLiteral("[url]"));
}

void apply(const QCommandLineParser &parser, MainWindow &window)
{
    // Only which request, never its address: a URL could carry a user name or password.
    for (const QString &o : {kAddShare, kMountShare, kLoginShare, kConnect, kShow, kDevice}) {
        if (parser.isSet(o)) {
            qCInfo(anchorage::logging::helper).noquote() << QStringLiteral("Opened from the desktop: --%1").arg(o);
        }
    }
    if (parser.isSet(kAddShare)) {
        window.openShareUrl(parser.value(kAddShare), ConnectDialog::Goal::AddToFstab);
    } else if (parser.isSet(kMountShare)) {
        window.openShareUrl(parser.value(kMountShare), ConnectDialog::Goal::MountAt);
    } else if (parser.isSet(kLoginShare)) {
        window.openShareUrl(parser.value(kLoginShare), ConnectDialog::Goal::MountAtLogin);
    } else if (parser.isSet(kConnect)) {
        window.openShareUrl(parser.positionalArguments().value(0), ConnectDialog::Goal::None);
    } else if (parser.isSet(kShow)) {
        window.showPath(parser.value(kShow));
    } else if (parser.isSet(kDevice)) {
        window.setUpDevice(parser.value(kDevice));
    }
}

void apply(const QStringList &arguments, MainWindow &window)
{
    QCommandLineParser parser;
    addOptions(parser);
    if (parser.parse(arguments)) {
        apply(parser, window);
    }
}
} // namespace launch
