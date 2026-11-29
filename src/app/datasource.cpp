// SPDX-License-Identifier: GPL-3.0-or-later
#include "datasource.h"

#include "config-anchorage.h"

#include "fstabservice.h"
#include "logging.h"
#include "packagekit.h"
#include "paths.h"
#include "safefs.h"

#include <Solid/DeviceNotifier>

#include "automount.h"

#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QFileSystemWatcher>
#include <QFutureWatcher>
#include <QProcess>
#include <QtConcurrent/QtConcurrentRun>
#include <QWindow>
#include <QSocketNotifier>
#include <QWidget>

#include <algorithm>

#include <fcntl.h>
#include <pwd.h>
#include <unistd.h>

using namespace anchorage;

namespace
{
QList<Account> regularAccounts()
{
    QList<Account> users;
    setpwent();
    while (const passwd *pw = getpwent()) {
        const QString shell = QString::fromLocal8Bit(pw->pw_shell);
        if (pw->pw_uid < 1000 || pw->pw_uid >= 60000 || shell.endsWith(QLatin1String("nologin")) || shell.endsWith(QLatin1String("false"))) {
            continue;
        }
        users.append({pw->pw_uid, pw->pw_gid, QString::fromLocal8Bit(pw->pw_name), QString::fromLocal8Bit(pw->pw_gecos).section(QLatin1Char(','), 0, 0)});
    }
    endpwent();
    std::sort(users.begin(), users.end(), [](const Account &a, const Account &b) {
        return a.uid < b.uid;
    });
    return users;
}
} // namespace

SystemDataSource::SystemDataSource(QObject *parent)
    : DataSource(parent)
{
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(400);
    connect(&m_debounce, &QTimer::timeout, this, &DataSource::changed);

    // Drives plugged in or removed.
    auto *notifier = Solid::DeviceNotifier::instance();
    connect(notifier, &Solid::DeviceNotifier::deviceAdded, &m_debounce, qOverload<>(&QTimer::start));
    connect(notifier, &Solid::DeviceNotifier::deviceRemoved, &m_debounce, qOverload<>(&QTimer::start));

    // Anything mounted or unmounted: the kernel flags /proc/self/mountinfo (POLLPRI).
    m_mountInfoFd = ::open("/proc/self/mountinfo", O_RDONLY | O_CLOEXEC);
    if (m_mountInfoFd >= 0) {
        m_mountNotifier = new QSocketNotifier(m_mountInfoFd, QSocketNotifier::Exception, this);
        connect(m_mountNotifier, &QSocketNotifier::activated, this, [this] {
            char buf[4096];
            ::lseek(m_mountInfoFd, 0, SEEK_SET);
            while (::read(m_mountInfoFd, buf, sizeof(buf)) > 0) {
            }
            m_debounce.start();
        });
    }

    // /etc/fstab is replaced atomically (new inode), so watch the folder too.
    m_watcher = new QFileSystemWatcher(this);
    connect(m_watcher, &QFileSystemWatcher::fileChanged, &m_debounce, qOverload<>(&QTimer::start));
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, &m_debounce, qOverload<>(&QTimer::start));
    connect(this, &DataSource::changed, this, &SystemDataSource::watchFiles);
    watchFiles();
}

SystemDataSource::~SystemDataSource()
{
    if (m_mountInfoFd >= 0) {
        ::close(m_mountInfoFd);
    }
}

void SystemDataSource::watchFiles()
{
    const QString fstab = QString::fromUtf8(paths::fstab);
    const QString backups = QString::fromUtf8(paths::backupDir);
    const QString config = QString::fromUtf8(paths::configFile);
    for (const QString &p : {fstab, backups, config}) {
        if (QFile::exists(p) && !m_watcher->files().contains(p) && !m_watcher->directories().contains(p)) {
            m_watcher->addPath(p);
        }
    }
}

Snapshot SystemDataSource::load()
{
    Snapshot s;
    QFile f(QString::fromUtf8(paths::fstab));
    if (f.open(QIODevice::ReadOnly)) {
        s.fstab = f.read(fstab::maxFileSize + 1);
        if (s.fstab.size() > fstab::maxFileSize) {
            s.fstab.clear();
            s.fstabError = QStringLiteral("/etc/fstab is unusually large and was not read.");
        }
    } else {
        s.fstabError = f.errorString();
    }

    if (auto v = drives::scan()) {
        s.volumes = *v;
    } else {
        s.drivesError = v.error();
    }
    if (auto m = mounts::readCurrent()) {
        s.mounts = *m;
    }
    if (auto b = service::listBackups(service::systemPaths())) {
        s.backups = *b;
    }
    if (auto me = resolveCaller(getuid(), defaultGroupNames())) {
        s.me = *me;
    }
    s.accounts = regularAccounts();
    s.settings = service::readSettings(service::systemPaths());
    s.logins = loginshares::load();
    s.mediaBase = loginshares::mediaBase(s.me.name);
    return s;
}

QByteArray SystemDataSource::readBackup(const QString &name)
{
    if (!service::isBackupName(name)) {
        return {};
    }
    auto data = safefs::readFile(QString::fromUtf8(paths::backupDir), name, fstab::maxFileSize);
    return data ? *data : QByteArray();
}

void SystemDataSource::writeFstab(const requests::WriteFstab &request, QWidget *window, Done done)
{
    client::run(client::Action::WriteFstab, requests::encodeWriteFstab(request), window ? window->window()->windowHandle() : nullptr, this,
                std::move(done));
}

QList<verify::Finding> SystemDataSource::verify(const QByteArray &content)
{
    auto f = verify::findmnt(content);
    return f ? *f : QList<verify::Finding>{};
}

void SystemDataSource::restoreBackup(const requests::Restore &request, QWidget *window, Done done)
{
    client::run(client::Action::RestoreBackup, requests::encodeRestore(request), window ? window->window()->windowHandle() : nullptr, this,
                std::move(done));
}

void SystemDataSource::writeSettings(const settings::Settings &s, QWidget *window, Done done)
{
    client::run(client::Action::WriteSettings, requests::encodeSettings(s), window ? window->window()->windowHandle() : nullptr, this,
                std::move(done));
}

namespace
{
QWindow *windowOf(QWidget *w)
{
    return w ? w->window()->windowHandle() : nullptr;
}
} // namespace

void SystemDataSource::mountEntry(const QStringList &mountPoints, QWidget *window, Done done)
{
    client::run(client::Action::MountEntry, requests::encodeMountPoints(mountPoints), windowOf(window), this, std::move(done));
}

void SystemDataSource::mountTemporary(const requests::TemporaryMount &request, QWidget *window, Done done)
{
    client::run(client::Action::MountTemporary, requests::encodeTemporaryMount(request), windowOf(window), this, std::move(done));
}

void SystemDataSource::unmount(const requests::Unmount &request, QWidget *window, Done done)
{
    client::run(client::Action::Unmount, requests::encodeUnmount(request), windowOf(window), this, std::move(done));
}

void SystemDataSource::userMount(const QString &mountPoint, bool mount, Done done)
{
    // Exactly what the person could do in a terminal; mount and umount check the
    // user/users options themselves.
    auto *p = new QProcess(this);
    p->setProcessChannelMode(QProcess::MergedChannels);
    qCInfo(logging::mount).noquote() << (mount ? "Mounting" : "Unmounting") << mountPoint << "as the user (no helper)";
    connect(p, &QProcess::finished, this, [p, done = std::move(done)](int code, QProcess::ExitStatus status) {
        client::Reply r;
        r.status = (status == QProcess::NormalExit && code == 0) ? client::Reply::Status::Ok : client::Reply::Status::Failed;
        r.message = QString::fromUtf8(p->readAll()).trimmed();
        qCInfo(logging::mount).noquote() << p->program() << p->arguments().join(QLatin1Char(' ')) << "exited with" << code << logging::scrub(r.message);
        if (r.message.contains(QLatin1String("busy"))) {
            r.data.insert(QStringLiteral("busy"), true);
        }
        p->deleteLater();
        done(r);
    });
    connect(p, &QProcess::errorOccurred, this, [p](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            Q_EMIT p->finished(127, QProcess::CrashExit);
        }
    });
    p->start(mount ? QStringLiteral("/usr/bin/mount") : QStringLiteral("/usr/bin/umount"), {mountPoint});
}

void SystemDataSource::writeCredentials(const requests::Credentials &request, QWidget *window, Done done)
{
    client::run(client::Action::WriteCredentials, requests::encodeCredentials(request), windowOf(window), this, std::move(done));
}

void SystemDataSource::browse(const QString &host, bool smb, bool nfs, const shares::Login &login, BrowseDone done)
{
    auto *watcher = new QFutureWatcher<Browse>(this);
    connect(watcher, &QFutureWatcher<Browse>::finished, this, [watcher, done = std::move(done)] {
        done(watcher->result());
        watcher->deleteLater();
    });
    watcher->setFuture(QtConcurrent::run([host, smb, nfs, login] {
        Browse b;
        if (smb) {
            b.smbTried = true;
            b.smb = shares::listSmb(host, login);
        }
        if (nfs) {
            b.nfsTried = true;
            if (auto list = shares::listNfs(host)) {
                b.nfs = *list;
            } else {
                b.nfsError = list.error();
            }
            b.nfsVersions = shares::nfsVersions(host);
        }
        return b;
    }));
}

namespace
{
bool fileExists(const QString &p)
{
    return QFile::exists(p);
}

clienttools::Manager packageManager()
{
    QFile f(QStringLiteral("/etc/os-release"));
    const QByteArray data = f.open(QIODevice::ReadOnly) ? f.read(16384) : QByteArray();
    return clienttools::detectManager(clienttools::parseOsRelease(data), fileExists);
}
} // namespace

bool SystemDataSource::toolInstalled(clienttools::Protocol protocol)
{
    return clienttools::isInstalled(protocol, fileExists);
}

QString SystemDataSource::installCommand(clienttools::Protocol protocol)
{
    return clienttools::installCommand(packageManager(), protocol);
}

bool SystemDataSource::canInstall()
{
    return packagekit::available();
}

void SystemDataSource::installTool(clienttools::Protocol protocol, InstallDone done)
{
    packagekit::install(clienttools::packageName(packageManager(), protocol), this, [done = std::move(done)](const packagekit::Result &r) {
        done(r.ok, r.cancelled, r.message);
    });
}

void SystemDataSource::fetchReleases(ReleasesDone done)
{
    // Only GitHub's public API is asked; the request carries nothing about this computer
    // or its user beyond what any HTTPS request does (SPEC §12b).
    if (!m_network) {
        m_network = new QNetworkAccessManager(this);
        m_network->setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
    }
    QNetworkRequest request(QUrl(QStringLiteral("https://api.github.com/repos/" ANCHORAGE_REPOSITORY "/releases?per_page=30")));
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral(ANCHORAGE_APP_NAME "/" ANCHORAGE_VERSION));
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setRawHeader("X-GitHub-Api-Version", "2022-11-28");
    request.setTransferTimeout(30000);
    // No cookies either way.
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    QNetworkReply *reply = m_network->get(request);
    constexpr qint64 maxSize = qint64(2) * 1024 * 1024; // the real list is a few tens of KB
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
        if (received > maxSize) {
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [reply, done = std::move(done)] {
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError || status != 200) {
            done(Result<QByteArray>::failure(reply->error() == QNetworkReply::OperationCanceledError
                                                 ? QStringLiteral("GitHub's reply was too large.")
                                                 : QStringLiteral("HTTP %1: %2").arg(status).arg(reply->errorString())));
            return;
        }
        done(reply->read(maxSize));
    });
}

void SystemDataSource::mountLogin(const login::Request &request, QWidget *window, Done done)
{
    client::run(client::Action::MountLogin, requests::encodeLoginMount(request), windowOf(window), this, std::move(done));
}

void SystemDataSource::unmountLogin(const QString &folder, QWidget *window, Done done)
{
    client::run(client::Action::UnmountLogin, requests::encodeMountPoint(folder), windowOf(window), this, std::move(done));
}

loginshares::Share SystemDataSource::saveLoginShare(const loginshares::Share &share)
{
    return loginshares::put(share);
}

void SystemDataSource::removeLoginShare(const QString &id)
{
    loginshares::remove(id);
}

wallet::Password SystemDataSource::readPassword(const QString &server, const QString &user, QWidget *window)
{
    return wallet::read(server, user, window ? window->window()->winId() : 0);
}

bool SystemDataSource::storePassword(const QString &server, const QString &user, const QString &password, QWidget *window)
{
    return wallet::store(server, user, password, window ? window->window()->winId() : 0);
}

void SystemDataSource::forgetPassword(const QString &server, const QString &user, QWidget *window)
{
    wallet::forget(server, user, window ? window->window()->winId() : 0);
}

bool SystemDataSource::driveAtLogin(const QString &devicePath)
{
    return automount::atLogin(automount::udiFor(devicePath));
}

void SystemDataSource::setDriveAtLogin(const QString &devicePath, bool on, const QString &name)
{
    automount::setAtLogin(automount::udiFor(devicePath), on, name);
}
