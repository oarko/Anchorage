// SPDX-License-Identifier: GPL-3.0-or-later
// Mount at login (SPEC §11a): the helper's rules (src/core/loginmount.cpp), the request
// format, and the service's file work and commands with a fake runner
// (src/core/fstabservice.cpp). Real mounts: tests/vm (Samba and NFS in the VM).
#include "fstabservice.h"
#include "loginmount.h"
#include "requests.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

#include <sys/stat.h>
#include <unistd.h>

using namespace anchorage;
using login::Protocol;
using login::Request;

namespace
{
Caller makeCaller(bool sudo, bool driveAdmin, bool netMount)
{
    Caller c;
    c.uid = ::getuid(); // folders made by the tests belong to whoever runs them
    c.gid = ::getgid();
    c.name = QStringLiteral("anna");
    c.home = QStringLiteral("/home/anna");
    c.sudo = sudo;
    c.driveAdmin = driveAdmin;
    c.netMount = netMount;
    return c;
}
const Caller standard = makeCaller(false, false, false);
const Caller netmount = makeCaller(false, false, true);
const Caller driveadmin = makeCaller(false, true, false);
const Caller sudoer = makeCaller(true, false, false);
const QStringList media = login::mediaBases();

Request smb(const QString &folder = QStringLiteral("/run/media/anna/Media"))
{
    Request r;
    r.protocol = Protocol::Smb;
    r.server = QStringLiteral("nas.local");
    r.share = QStringLiteral("Media");
    r.folder = folder;
    r.user = QStringLiteral("anna");
    r.password = QStringLiteral("s3cret, pass=word");
    return r;
}

Request nfs(bool readOnly)
{
    Request r;
    r.protocol = Protocol::Nfs;
    r.server = QStringLiteral("nas.local");
    r.share = QStringLiteral("/export/photos");
    r.folder = QStringLiteral("/run/media/anna/photos");
    r.readOnly = readOnly;
    return r;
}

QString errors(const login::Plan &p)
{
    return p.errors.join(QLatin1Char(' '));
}

void write(const QString &path, const QByteArray &data)
{
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(data);
}
} // namespace

class LoginMountTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void whoMayUseIt()
    {
        QVERIFY(!login::planMount(smb(), standard, {}, media).ok());
        QVERIFY(errors(login::planMount(smb(), standard, {}, media)).contains(QLatin1String("netmount")));
        for (const Caller &c : {netmount, driveadmin, sudoer}) {
            const auto p = login::planMount(smb(), c, {}, media);
            QVERIFY2(p.ok(), qPrintable(errors(p)));
        }
    }

    void theFolder_data()
    {
        QTest::addColumn<QString>("folder");
        QTest::addColumn<bool>("ok");
        QTest::addColumn<int>("place");
        QTest::newRow("media") << "/run/media/anna/Media" << true << int(login::Place::Media);
        QTest::newRow("media with a space") << "/run/media/anna/My Media" << true << int(login::Place::Media);
        QTest::newRow("old Ubuntu media") << "/media/anna/Media" << true << int(login::Place::Media);
        QTest::newRow("someone else's old media") << "/media/bob/Media" << false << 0;
        QTest::newRow("in home") << "/home/anna/NAS/Media" << true << int(login::Place::Home);
        QTest::newRow("home itself") << "/home/anna" << false << 0;
        QTest::newRow("another home") << "/home/annabel/x" << false << 0;
        QTest::newRow("someone else's media") << "/run/media/bob/Media" << false << 0;
        QTest::newRow("media, deeper") << "/run/media/anna/a/b" << false << 0;
        QTest::newRow("media itself") << "/run/media/anna" << false << 0;
        QTest::newRow("mnt") << "/mnt/media" << false << 0;
        QTest::newRow("etc") << "/etc/x" << false << 0;
        QTest::newRow("dot dot") << "/home/anna/../bob/x" << false << 0;
        QTest::newRow("relative") << "home/anna/x" << false << 0;
        QTest::newRow("newline") << "/home/anna/x\ny" << false << 0;
        QTest::newRow("trailing slash") << "/home/anna/x/" << false << 0;
    }
    void theFolder()
    {
        QFETCH(QString, folder);
        QFETCH(bool, ok);
        QFETCH(int, place);
        const auto p = login::planMount(smb(folder), netmount, {}, media);
        QCOMPARE(p.ok(), ok);
        if (ok) {
            QCOMPARE(int(p.place), place);
        }
    }

    void notOnTopOfAnotherMount()
    {
        const QList<mounts::Mount> now = {{QStringLiteral("//nas/x"), QStringLiteral("/run/media/anna/Media"), QStringLiteral("cifs"), QStringLiteral("/"), QStringLiteral("rw")}};
        const auto p = login::planMount(smb(), netmount, now, media);
        QVERIFY(!p.ok());
        QVERIFY(errors(p).contains(QLatin1String("already mounted")));
    }

    void badServersSharesAndLogins()
    {
        const auto refused = [](const std::function<void(Request &)> &change) {
            Request r = smb();
            change(r);
            return !login::planMount(r, netmount, {}, media).ok();
        };
        QVERIFY(refused([](Request &r) { r.server = QStringLiteral("-oProxyCommand=x"); }));
        QVERIFY(refused([](Request &r) { r.server = QStringLiteral("nas,uid=0"); }));
        QVERIFY(refused([](Request &r) { r.server = QStringLiteral("nas local"); }));
        // Found by login_fuzzer: "$" also matched before a final newline.
        QVERIFY(refused([](Request &r) { r.server = QStringLiteral("nas\n"); }));
        QVERIFY(refused([](Request &r) { r.server = QStringLiteral("[fd00::1]\n"); }));
        QVERIFY(refused([](Request &r) { r.version = QStringLiteral("3.0\n"); }));
        QVERIFY(refused([](Request &r) { r.share = QStringLiteral("Media,uid=0"); }));
        QVERIFY(refused([](Request &r) { r.share = QStringLiteral("Media/../x"); }));
        QVERIFY(refused([](Request &r) { r.share = QStringLiteral("a\\b"); }));
        QVERIFY(refused([](Request &r) { r.share = QString(); }));
        QVERIFY(refused([](Request &r) { r.share = QStringLiteral("Media//x"); }));
        QVERIFY(refused([](Request &r) { r.user = QStringLiteral("anna,uid=0"); }));
        QVERIFY(refused([](Request &r) { r.password = QStringLiteral("a\nusername=root"); }));
        QVERIFY(refused([](Request &r) { r.domain = QStringLiteral("W\nX"); }));
        QVERIFY(refused([](Request &r) { r.version = QStringLiteral("3.0,uid=0"); }));
        QVERIFY(refused([](Request &r) { r.user.clear(); })); // a password without a user
        QVERIFY(!refused([](Request &r) { r.share = QStringLiteral("Media/Films 2024"); }));
        QVERIFY(!refused([](Request &r) { r.server = QStringLiteral("[fd00::20]"); }));
        QVERIFY(!refused([](Request &r) { r.version = QStringLiteral("3.1.1"); }));
        QVERIFY(!refused([](Request &r) { r.user.clear(); r.password.clear(); })); // guest
        // NFS: an absolute export, no login.
        Request n = nfs(false);
        n.share = QStringLiteral("export");
        QVERIFY(!login::planMount(n, netmount, {}, media).ok());
        n = nfs(false);
        n.user = QStringLiteral("anna");
        QVERIFY(!login::planMount(n, netmount, {}, media).ok());
        n = nfs(false);
        n.version = QStringLiteral("5");
        QVERIFY(!login::planMount(n, netmount, {}, media).ok());
        n = nfs(false);
        n.share = QStringLiteral("/srv/with space");
        QVERIFY(login::planMount(n, netmount, {}, media).ok());
    }

    void theOptionsAreBuiltByTheHelper()
    {
        auto p = login::planMount(smb(), netmount, {}, media);
        QCOMPARE(p.type, QStringLiteral("cifs"));
        QCOMPARE(p.source, QStringLiteral("//nas.local/Media"));
        QCOMPARE(p.options, QStringList({QStringLiteral("nosuid"), QStringLiteral("nodev"), QStringLiteral("rw"), QStringLiteral("uid=%1").arg(netmount.uid),
                                         QStringLiteral("gid=%1").arg(netmount.gid), QStringLiteral("file_mode=0600"), QStringLiteral("dir_mode=0700")}));
        QVERIFY(p.needsCredentials);
        Request guest = smb();
        guest.user.clear();
        guest.password.clear();
        guest.readOnly = true;
        guest.version = QStringLiteral("3.0");
        p = login::planMount(guest, netmount, {}, media);
        QVERIFY(!p.needsCredentials);
        QVERIFY(p.options.contains(QLatin1String("guest")) && p.options.contains(QLatin1String("ro")) && p.options.contains(QLatin1String("vers=3.0")));

        // 10C: soft for read-only NFS, hard otherwise.
        p = login::planMount(nfs(true), netmount, {}, media);
        QCOMPARE(p.source, QStringLiteral("nas.local:/export/photos"));
        QCOMPARE(p.options, QStringList({QStringLiteral("nosuid"), QStringLiteral("nodev"), QStringLiteral("ro"), QStringLiteral("soft"), QStringLiteral("timeo=150"),
                                         QStringLiteral("retrans=3")}));
        p = login::planMount(nfs(false), netmount, {}, media);
        QCOMPARE(p.options, QStringList({QStringLiteral("nosuid"), QStringLiteral("nodev"), QStringLiteral("rw"), QStringLiteral("hard")}));
    }

    void theRequestFormat()
    {
        const Request r = smb();
        const auto back = requests::decodeLoginMount(requests::encodeLoginMount(r));
        QVERIFY(back.ok());
        QCOMPARE(back->share, r.share);
        QCOMPARE(back->password, r.password);
        QCOMPARE(back->protocol, Protocol::Smb);
        QCOMPARE(requests::decodeLoginMount(requests::encodeLoginMount(nfs(true)))->readOnly, true);
        QVariantMap args = requests::encodeLoginMount(r);
        args[QStringLiteral("protocol")] = QStringLiteral("ftp");
        QVERIFY(!requests::decodeLoginMount(args).ok());
        args = requests::encodeLoginMount(r);
        args[QStringLiteral("options")] = QStringLiteral("uid=0");
        QVERIFY(!requests::decodeLoginMount(args).ok()); // no options from the caller
        args = requests::encodeLoginMount(r);
        args[QStringLiteral("readOnly")] = QStringLiteral("yes");
        QVERIFY(!requests::decodeLoginMount(args).ok());
        args.remove(QStringLiteral("readOnly"));
        QVERIFY(!requests::decodeLoginMount(args).ok());
    }

    void whichFailuresWaitForTheNetwork()
    {
        for (const char *m : {"mount error(113): Could not connect to server", "mount error(112): Host is down",
                              "mount error(101): Network is unreachable", "mount error: could not resolve address for nas.local: Unknown error",
                              "mount.nfs: Connection timed out", "mount.nfs: No route to host", "mount.nfs: Failed to resolve server nas.local: Name or service not known",
                              "mount.nfs: Connection refused"}) {
            QVERIFY2(login::isUnreachable(QString::fromLatin1(m)), m);
        }
        for (const char *m : {"mount error(13): Permission denied", "mount error(2): No such file or directory",
                              "mount.nfs: access denied by server while mounting nas:/x", "mount error(95): Operation not supported", ""}) {
            QVERIFY2(!login::isUnreachable(QString::fromLatin1(m)), m);
        }
    }

    void theRecord()
    {
        QCOMPARE(login::parseRecord("/run/media/anna/A\n/home/anna/B C\n\nrelative\n/run/media/anna/A\n"),
                 QStringList({QStringLiteral("/run/media/anna/A"), QStringLiteral("/home/anna/B C")}));
        QCOMPARE(login::parseRecord(login::serializeRecord({QStringLiteral("/a"), QStringLiteral("/b")})), QStringList({QStringLiteral("/a"), QStringLiteral("/b")}));
    }

    // The service, with a fake mount command: the password file, the folder, the record.
    void serviceMountsAndForgets()
    {
        QTemporaryDir tmp;
        service::Paths paths;
        paths.fstabDir = tmp.path() + QStringLiteral("/etc");
        paths.configDir = tmp.path() + QStringLiteral("/etc/anchorage");
        paths.mountRoot = tmp.path() + QStringLiteral("/root");
        paths.mountInfo = tmp.path() + QStringLiteral("/mountinfo");
        paths.procRoot = tmp.path() + QStringLiteral("/proc");
        paths.runDir = tmp.path() + QStringLiteral("/run-anchorage");
        paths.mediaBases = media;
        QVERIFY(QDir().mkpath(paths.mountRoot + QStringLiteral("/home/anna")) && QDir().mkpath(paths.procRoot));
        const QByteArray base = "1 0 8:1 / / rw - btrfs /dev/nvme0n1p2 rw\n";
        write(paths.mountInfo, base);

        QList<QStringList> calls;
        QByteArray credentialsSeen;
        QString credentialsMode;
        service::CommandResult next{0, QString()};
        bool busy = false;
        const service::Runner fake = [&](const QString &program, const QStringList &args) {
            calls.append(QStringList{program} + args);
            if (program.endsWith(QLatin1String("/mount")) && next.exitCode == 0) {
                const QString opts = args.value(3);
                const qsizetype at = opts.indexOf(QLatin1String("credentials="));
                if (at >= 0) {
                    QFile f(opts.mid(at + 12).section(QLatin1Char(','), 0, 0));
                    struct stat st {
                    };
                    credentialsMode = ::stat(QFile::encodeName(f.fileName()).constData(), &st) == 0 ? QString::number(st.st_mode & 07777, 8) : QString();
                    if (f.open(QIODevice::ReadOnly)) {
                        credentialsSeen = f.readAll();
                    }
                }
                QFile info(paths.mountInfo);
                if (info.open(QIODevice::Append)) {
                    info.write(QStringLiteral("9 1 0:60 / %1 rw - %2 %3 rw\n").arg(QString(args.last()).replace(QLatin1Char(' '), QLatin1String("\\040")), args.at(1), args.at(4)).toUtf8());
                }
            }
            if (program.endsWith(QLatin1String("/umount"))) {
                if (busy && args.first() != QLatin1String("-l")) {
                    return service::CommandResult{32, QStringLiteral("target is busy")};
                }
                QFile info(paths.mountInfo);
                if (!info.open(QIODevice::ReadOnly)) {
                    return service::CommandResult{1, QStringLiteral("no mountinfo")};
                }
                const QByteArray target = QByteArray(" ") + QString(args.last()).replace(QLatin1Char(' '), QLatin1String("\\040")).toUtf8() + QByteArray(" ");
                QByteArray kept;
                for (const QByteArray &line : info.readAll().split('\n')) {
                    if (!line.isEmpty() && !line.contains(target)) {
                        kept += line + '\n';
                    }
                }
                info.close();
                write(paths.mountInfo, kept);
            }
            return next;
        };

        // SMB with a login: the password reaches mount.cifs in a root-only file, gone after.
        auto o = service::mountLogin(paths, netmount, smb(), fake);
        QVERIFY2(o.ok(), qPrintable(o.errors.join(QLatin1Char(' '))));
        const QStringList mountCall = calls.last();
        QCOMPARE(mountCall.mid(0, 3), QStringList({QStringLiteral("/usr/bin/mount"), QStringLiteral("-t"), QStringLiteral("cifs")}));
        QCOMPARE(mountCall.mid(5), QStringList({QStringLiteral("//nas.local/Media"), QStringLiteral("/run/media/anna/Media")}));
        QVERIFY(mountCall.at(4).startsWith(QLatin1String("nosuid,nodev,rw,uid=")));
        QVERIFY(mountCall.at(4).contains(QLatin1String(",credentials=") + paths.runDir + QLatin1String("/cred-")));
        QVERIFY(!mountCall.join(QLatin1Char(' ')).contains(QLatin1String("s3cret"))); // never on the command line
        QCOMPARE(credentialsSeen, QByteArray("username=anna\npassword=s3cret, pass=word\n"));
        QCOMPARE(credentialsMode, QStringLiteral("600"));
        const QStringList left = QDir(paths.runDir).entryList({QStringLiteral("cred-*")}, QDir::Files);
        QVERIFY2(left.isEmpty(), qPrintable(left.join(QLatin1Char(' '))));
        struct stat runDir {
        };
        QVERIFY(::stat(QFile::encodeName(paths.runDir).constData(), &runDir) == 0);
        QCOMPARE(runDir.st_mode & 07777, 0700u);
        QVERIFY(QFileInfo(paths.mountRoot + QStringLiteral("/run/media/anna/Media")).isDir());
        QCOMPARE(service::loginRecord(paths, netmount.uid), QStringList{QStringLiteral("/run/media/anna/Media")});

        // Not on top of itself.
        QVERIFY(!service::mountLogin(paths, netmount, smb(), fake).ok());

        // A failed mount leaves no folder and no record line.
        next = {32, QStringLiteral("mount error(13): Permission denied")};
        Request other = smb(QStringLiteral("/run/media/anna/Other"));
        o = service::mountLogin(paths, netmount, other, fake);
        QVERIFY(!o.ok());
        QCOMPARE(o.errors.join(QString()), QStringLiteral("mount error(13): Permission denied"));
        QVERIFY(!QFileInfo::exists(paths.mountRoot + QStringLiteral("/run/media/anna/Other")));
        QCOMPARE(service::loginRecord(paths, netmount.uid).size(), 1);
        QVERIFY(QDir(paths.runDir).entryList({QStringLiteral("cred-*")}, QDir::Files).isEmpty());
        next = {0, QString()};

        // A folder in the home: must exist, be empty and be the person's.
        Request home = nfs(false);
        home.folder = QStringLiteral("/home/anna/NAS");
        QVERIFY(!service::mountLogin(paths, netmount, home, fake).ok()); // doesn't exist
        QVERIFY(QDir().mkpath(paths.mountRoot + home.folder));
        write(paths.mountRoot + home.folder + QStringLiteral("/file"), "x");
        o = service::mountLogin(paths, netmount, home, fake);
        QVERIFY(!o.ok() && o.errors.join(QString()).contains(QLatin1String("isn't empty")));
        QVERIFY(QFile::remove(paths.mountRoot + home.folder + QStringLiteral("/file")));
        Caller notOwner = netmount;
        notOwner.uid += 1;
        o = service::mountLogin(paths, notOwner, home, fake);
        QVERIFY(!o.ok() && o.errors.join(QString()).contains(QLatin1String("isn't yours")));
        QVERIFY(QFile::link(paths.mountRoot + home.folder, paths.mountRoot + QStringLiteral("/home/anna/Link")));
        Request viaLink = home;
        viaLink.folder = QStringLiteral("/home/anna/Link");
        QVERIFY(!service::mountLogin(paths, netmount, viaLink, fake).ok()); // never through a link
        o = service::mountLogin(paths, netmount, home, fake);
        QVERIFY2(o.ok(), qPrintable(o.errors.join(QLatin1Char(' '))));
        QCOMPARE(calls.last().mid(1), QStringList({QStringLiteral("-t"), QStringLiteral("nfs"), QStringLiteral("-o"), QStringLiteral("nosuid,nodev,rw,hard"),
                                                   QStringLiteral("nas.local:/export/photos"), QStringLiteral("/home/anna/NAS")}));
        QCOMPARE(service::loginRecord(paths, netmount.uid).size(), 2);

        // Unmounting: only folders in the person's own record.
        Caller someoneElse = netmount;
        someoneElse.uid += 7;
        QVERIFY(!service::unmountLogin(paths, someoneElse, QStringLiteral("/run/media/anna/Media"), fake).ok());
        QVERIFY(!service::unmountLogin(paths, netmount, QStringLiteral("/"), fake).ok());
        o = service::unmountLogin(paths, netmount, QStringLiteral("/run/media/anna/Media"), fake);
        QVERIFY2(o.ok(), qPrintable(o.errors.join(QLatin1Char(' '))));
        QCOMPARE(calls.last(), QStringList({QStringLiteral("/usr/bin/umount"), QStringLiteral("/run/media/anna/Media")}));
        QVERIFY(!QFileInfo::exists(paths.mountRoot + QStringLiteral("/run/media/anna/Media"))); // its folder is tidied away
        QCOMPARE(service::loginRecord(paths, netmount.uid), QStringList{QStringLiteral("/home/anna/NAS")});

        // Logout: everything in the record, lazily if a program still holds it; then forgotten.
        QVERIFY(service::mountLogin(paths, netmount, smb(), fake).ok());
        busy = true;
        const QStringList log = service::logoutCleanup(paths, netmount.uid, fake);
        QCOMPARE(log.size(), 2);
        QVERIFY(log.join(QLatin1Char('\n')).contains(QLatin1String("in use, detached")));
        QCOMPARE(calls.last(), QStringList({QStringLiteral("/usr/bin/umount"), QStringLiteral("-l"), QStringLiteral("/run/media/anna/Media")}));
        QVERIFY(service::loginRecord(paths, netmount.uid).isEmpty());
        QVERIFY(!QFileInfo::exists(paths.runDir + QStringLiteral("/login/%1").arg(netmount.uid)));
        QVERIFY(QFileInfo::exists(paths.mountRoot + QStringLiteral("/home/anna/NAS"))); // the person's own folder stays
        QVERIFY(service::logoutCleanup(paths, netmount.uid, fake).isEmpty()); // nothing left to do
    }
};

QTEST_GUILESS_MAIN(LoginMountTest)
#include "loginmounttest.moc"
