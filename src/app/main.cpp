// SPDX-License-Identifier: GPL-3.0-or-later
#include "betawarning.h"
#include "config-anchorage.h"
#include "datasource.h"
#include "launch.h"
#include "mainwindow.h"
#include "logging.h"
#include "privilege.h"

#include <KAboutData>
#include <KDBusService>
#include <KLocalizedString>

#include <QApplication>
#include <QCommandLineParser>
#include <QTimer>

#include <algorithm>
#include <cstdio>

int main(int argc, char *argv[])
{
    // Refuse before any GUI object exists (CLAUDE.md: the GUI never runs as root).
    if (anchorage::privilege::runningAsRoot()) {
        // Nothing useful to do if stderr is unavailable; we exit either way.
        (void)std::fputs(anchorage::privilege::rootRefusalMessage().toLocal8Bit().constData(), stderr);
        return 1;
    }

    anchorage::logging::setMessagePattern();
    QApplication app(argc, argv);
    Q_INIT_RESOURCE(anchorage); // the UI description lives in the static anchorage_ui library
    KLocalizedString::setApplicationDomain(ANCHORAGE_APP_BINARY);

    KAboutData about(QStringLiteral(ANCHORAGE_APP_BINARY),
                     i18n("Anchorage"),
                     QStringLiteral(ANCHORAGE_VERSION),
                     i18n("Manage drives, network shares and /etc/fstab"),
                     KAboutLicense::GPL_V3,
                     i18n("© 2026 The Anchorage authors"));
    about.setDesktopFileName(QStringLiteral(ANCHORAGE_APP_ID));
    // KDBusService's name is the reversed organisation domain plus the binary name, so the
    // domain comes from the app ID: io.github.oarko.anchorage -> oarko.github.io.
    {
        QStringList parts = QStringLiteral(ANCHORAGE_APP_ID).split(QLatin1Char('.'));
        parts.removeLast();
        std::reverse(parts.begin(), parts.end());
        about.setOrganizationDomain(parts.join(QLatin1Char('.')).toUtf8());
    }
    KAboutData::setApplicationData(about);
    QApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral(ANCHORAGE_APP_ID)));

    QCommandLineParser parser;
    about.setupCommandLine(&parser);
    launch::addOptions(parser);
    parser.process(app);
    about.processCommandLine(&parser);

    // One window (SPEC §12): a second launch (e.g. from Dolphin's menu) hands its arguments
    // to the running Anchorage and exits here, before the beta warning.
    KDBusService service(KDBusService::Unique);
    // A request can arrive while the beta warning is still open, before the window exists:
    // keep it and apply it once the window is there (found by tests/vm/desktop.sh).
    MainWindow *window = nullptr;
    QList<QStringList> early;
    QObject::connect(&service, &KDBusService::activateRequested, &app, [&window, &early](const QStringList &arguments, const QString &) {
        if (!window) {
            early.append(arguments);
            return;
        }
        window->setWindowState((window->windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
        window->raise();
        window->activateWindow();
        launch::apply(arguments, *window);
    });

    if (anchorage::logging::betaBuild()) {
        qCInfo(anchorage::logging::helper).noquote() << "Starting Anchorage" << ANCHORAGE_VERSION << "(beta build)";
        if (!anchorage::beta::confirmLaunch(nullptr, QStringLiteral(ANCHORAGE_VERSION))) {
            return 0;
        }
    }

    window = new MainWindow(new SystemDataSource);
    window->show();
    // While nobody has chosen, driveadmins and administrators are asked (SPEC §12b).
    QTimer::singleShot(0, window, [window] { window->askAboutUpdates(); });
    launch::apply(parser, *window);
    for (const QStringList &arguments : std::as_const(early)) {
        launch::apply(arguments, *window);
    }
    early.clear();
    return app.exec();
}
