// SPDX-License-Identifier: GPL-3.0-or-later
// New versions on GitHub (SPEC §12b): channels, version order, GitHub's reply, and the
// setting in /etc/anchorage/config and the helper request.
#include "requests.h"
#include "settings.h"
#include "updates.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

using namespace anchorage;
using namespace anchorage::updates;

namespace
{
const QString repo = QStringLiteral("oarko/Anchorage");

// A GitHub release as the API returns it (built in code: moc misreads "//" in raw strings).
QJsonObject githubRelease(const QString &tag, bool prerelease, bool draft = false, const QString &page = QString())
{
    return {{QStringLiteral("tag_name"), tag},
            {QStringLiteral("prerelease"), prerelease},
            {QStringLiteral("draft"), draft},
            {QStringLiteral("html_url"), page.isEmpty() ? QStringLiteral("https://github.com/oarko/Anchorage/releases/tag/") + tag : page}};
}
QByteArray githubReleases(const QJsonArray &list)
{
    return QJsonDocument(list).toJson();
}

Release rel(const QString &tag, bool pre = false)
{
    Release r;
    r.tag = tag;
    r.version = tag.startsWith(QLatin1Char('v')) ? tag.mid(1) : tag;
    r.prerelease = pre;
    r.page = QStringLiteral("https://github.com/oarko/Anchorage/releases/tag/") + tag;
    return r;
}
} // namespace

class UpdatesTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void comparesVersions_data()
    {
        QTest::addColumn<QString>("a");
        QTest::addColumn<QString>("b");
        QTest::addColumn<int>("order");
        QTest::newRow("same, tilde and dash") << "0.9.0~beta2" << "v0.9.0-beta2" << 0;
        QTest::newRow("next beta") << "0.9.0~beta2" << "0.9.0-beta3" << -1;
        QTest::newRow("beta10 after beta9") << "0.9.0-beta10" << "0.9.0-beta9" << 1;
        QTest::newRow("rc after beta") << "0.9.0~rc1" << "0.9.0~beta5" << 1;
        QTest::newRow("release after its betas") << "v0.9.0" << "0.9.0~rc2" << 1;
        QTest::newRow("numbers, not text") << "0.10.0" << "0.9.0" << 1;
        QTest::newRow("longer is newer") << "1.0.1" << "1.0" << 1;
        QTest::newRow("1.0 equals 1.0.0? no: longer wins") << "1.0" << "1.0.0" << -1;
        QTest::newRow("leading zeros") << "1.02" << "1.2" << 0;
        QTest::newRow("major") << "2.0.0~beta1" << "1.9.9" << 1;
        QTest::newRow("capital V") << "V1.0" << "1.0" << 0;
    }
    void comparesVersions()
    {
        QFETCH(QString, a);
        QFETCH(QString, b);
        QFETCH(int, order);
        QCOMPARE(compareVersions(a, b), order);
        QCOMPARE(compareVersions(b, a), -order);
    }

    void oddVersionsDontHang()
    {
        for (const char *odd : {"", "v", "~", "-", "..", "1..2", "a.b.c", "1.0-", "1.0~~x", "١.٠"}) {
            (void)compareVersions(QString::fromUtf8(odd), QStringLiteral("0.9.0~beta2"));
            (void)compareVersions(QStringLiteral("0.9.0"), QString::fromUtf8(odd));
        }
    }

    void channels()
    {
        for (Channel c : {Channel::Off, Channel::Stable, Channel::Beta, Channel::Nightly}) {
            QCOMPARE(parseChannel(channelName(c)), c);
        }
        QVERIFY(channelName(Channel::Unanswered).isEmpty());
        QVERIFY(!parseChannel(u""));
        QVERIFY(!parseChannel(u"Beta")); // the file uses lower case
        QVERIFY(!parseChannel(u"always"));
        QCOMPARE(defaultChannel(true), Channel::Beta);
        QCOMPARE(defaultChannel(false), Channel::Stable);
        QCOMPARE(intervalHours(Channel::Stable), 24);
        QCOMPARE(intervalHours(Channel::Beta), 24);
        QCOMPARE(intervalHours(Channel::Nightly), 6);
    }

    void readsGitHubsReply()
    {
        QJsonArray list0 = {
            githubRelease(QStringLiteral("v0.9.0-beta3"), true),
            githubRelease(QStringLiteral("v0.9.1"), false, true), // a draft
            githubRelease(QStringLiteral("v9.9.9"), false, false, QStringLiteral("https://evil.example/oarko/Anchorage/releases/tag/v9.9.9")),
            githubRelease(QStringLiteral("v9.9.8"), false, false, QStringLiteral("https://github.com/someone-else/Anchorage/releases/tag/v9.9.8")),
            githubRelease(QStringLiteral("v1.0<b>"), false, false, QStringLiteral("https://github.com/oarko/Anchorage/releases/tag/v1.0")),
            githubRelease(QStringLiteral("nightly-2026-11-29"), true),
            QJsonObject{{QStringLiteral("prerelease"), false}, {QStringLiteral("html_url"), QStringLiteral("https://github.com/oarko/Anchorage/releases/tag/x")}},
            QStringLiteral("not an object"),
            githubRelease(QStringLiteral("v0.9.0-beta2"), true),
        };
        const QByteArray json = githubReleases(list0);
        const auto list = parseReleases(json, repo);
        QVERIFY(list.ok());
        QCOMPARE(list->size(), 3);
        QCOMPARE(list->at(0), rel(QStringLiteral("v0.9.0-beta3"), true));
        QVERIFY(list->at(1).nightly);
        QCOMPARE(list->at(2).version, QStringLiteral("0.9.0-beta2"));
        QVERIFY(!parseReleases("{\"message\": \"Not Found\"}", repo).ok()); // a private repository
        QVERIFY(!parseReleases("<html>", repo).ok());
        QVERIFY(parseReleases("[]", repo).ok());
    }

    void picksTheNewerRelease()
    {
        const QList<Release> list = {rel(QStringLiteral("v0.9.0-beta3"), true), rel(QStringLiteral("v0.9.0-beta2"), true),
                                     rel(QStringLiteral("v0.8.0"))};
        const QString installed = QStringLiteral("0.9.0~beta2");
        QCOMPARE(newerRelease(list, installed, Channel::Beta)->tag, QStringLiteral("v0.9.0-beta3"));
        QCOMPARE(newerRelease(list, installed, Channel::Nightly)->tag, QStringLiteral("v0.9.0-beta3"));
        QVERIFY(!newerRelease(list, installed, Channel::Stable)); // 0.8.0 is older
        QVERIFY(!newerRelease(list, installed, Channel::Off));
        QVERIFY(!newerRelease(list, installed, Channel::Unanswered));
        QVERIFY(!newerRelease(list, QStringLiteral("0.9.0~beta3"), Channel::Beta)); // the newest is installed

        // The final release: offered to beta testers too, and on Stable.
        const QList<Release> final = {rel(QStringLiteral("v0.9.0")), rel(QStringLiteral("v0.9.0-rc1"), true)};
        QCOMPARE(newerRelease(final, installed, Channel::Beta)->tag, QStringLiteral("v0.9.0"));
        QCOMPARE(newerRelease(final, installed, Channel::Stable)->tag, QStringLiteral("v0.9.0"));
        // A tag that looks like a pre-release counts as one even if not marked.
        QVERIFY(!newerRelease({rel(QStringLiteral("v1.0.0-beta1"))}, QStringLiteral("0.9.0"), Channel::Stable));
        // Nightly builds aren't offered yet (they have no version order of their own).
        Release n = rel(QStringLiteral("nightly-2026-11-29"), true);
        n.nightly = true;
        QVERIFY(!newerRelease({n}, installed, Channel::Nightly));
    }

    void settingInTheConfigFile()
    {
        QCOMPARE(settings::parse("").updateCheck, Channel::Unanswered);
        QCOMPARE(settings::parse("update-check = beta\n").updateCheck, Channel::Beta);
        QCOMPARE(settings::parse("update-check=nightly # developers\n").updateCheck, Channel::Nightly);
        QCOMPARE(settings::parse("update-check = sometimes\n").updateCheck, Channel::Unanswered);
        QCOMPARE(settings::parse("update-check = Off\n").updateCheck, Channel::Unanswered);
        for (Channel c : {Channel::Unanswered, Channel::Off, Channel::Stable, Channel::Beta, Channel::Nightly}) {
            settings::Settings s;
            s.updateCheck = c;
            QVERIFY(settings::validate(s).isEmpty());
            QCOMPARE(settings::parse(settings::serialize(s)), s);
        }
        settings::Settings unanswered;
        QVERIFY(!settings::serialize(unanswered).contains("\nupdate-check"));
    }

    void settingThroughTheHelper()
    {
        for (Channel c : {Channel::Unanswered, Channel::Off, Channel::Stable, Channel::Beta, Channel::Nightly}) {
            settings::Settings s;
            s.updateCheck = c;
            const auto back = requests::decodeSettings(requests::encodeSettings(s));
            QVERIFY2(back.ok(), qPrintable(back.error()));
            QCOMPARE(back->updateCheck, c);
        }
        QVariantMap args = requests::encodeSettings(settings::Settings{});
        args[QStringLiteral("updateCheck")] = QStringLiteral("beta\nkeep-backups = 1");
        QVERIFY(!requests::decodeSettings(args).ok());
        args[QStringLiteral("updateCheck")] = 3;
        QVERIFY(!requests::decodeSettings(args).ok());
        args.remove(QStringLiteral("updateCheck"));
        QVERIFY(!requests::decodeSettings(args).ok());
    }
};

QTEST_GUILESS_MAIN(UpdatesTest)
#include "updatestest.moc"
