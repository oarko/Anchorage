// SPDX-License-Identifier: GPL-3.0-or-later
// Asks KDE's own code what Dolphin and the Disks & Devices popup would offer (SPEC §12):
//   desktop_probe menu <url>...   the "Anchorage" submenu items for a folder at each URL
//   desktop_probe solid <file>    which storage volumes the Solid action's predicate matches
#include <KFileItem>
#include <KFileItemActions>
#include <KFileItemListProperties>
#include <Solid/Device>
#include <Solid/Predicate>
#include <Solid/StorageAccess>
#include <Solid/Block>

#include <QAction>
#include <QApplication>
#include <QFile>
#include <QMenu>
#include <QTextStream>
#include <QUrl>

#include <cstdio>
#include <functional>

static void print(const QString &s)
{
    std::fputs(qPrintable(s + QLatin1Char('\n')), stdout);
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    const QStringList args = app.arguments().mid(1);
    if (args.value(0) == QLatin1String("menu")) {
        for (const QString &u : args.mid(1)) {
            const KFileItem item(QUrl(u), QStringLiteral("inode/directory"), S_IFDIR);
            KFileItemActions actions;
            actions.setItemListProperties(KFileItemListProperties(KFileItemList{item}));
            QMenu menu;
            actions.addActionsTo(&menu, KFileItemActions::MenuActionSource::Services);
            // With many service menus installed, KIO groups them under "Actions", so look in
            // submenus too and say where the Anchorage submenu was.
            QStringList found;
            QString where;
            const std::function<void(QMenu *, const QString &)> look = [&](QMenu *m, const QString &path) {
                for (QAction *a : m->actions()) {
                    const QString text = a->text().remove(QLatin1Char('&'));
                    if (!a->menu() || !found.isEmpty()) {
                        continue;
                    }
                    if (text == QLatin1String("Anchorage")) {
                        where = path + text;
                        for (QAction *s : a->menu()->actions()) {
                            found.append(s->text().remove(QLatin1Char('&')));
                        }
                    } else {
                        look(a->menu(), path + text + QStringLiteral(" > "));
                    }
                }
            };
            look(&menu, QString());
            print(QStringLiteral("MENU %1 => %2").arg(u, found.join(QLatin1String(" | "))));
            if (!where.isEmpty()) {
                print(QStringLiteral("  at: %1").arg(where));
            }
            if (found.isEmpty()) { // say what KIO offered instead, to help find out why
                QStringList all;
                for (QAction *a : menu.actions()) {
                    all.append(a->text().remove(QLatin1Char('&')) + (a->menu() ? QStringLiteral(" (submenu)") : QString()));
                }
                print(QStringLiteral("  instead: %1").arg(all.isEmpty() ? QStringLiteral("nothing") : all.join(QLatin1String(" | "))));
            }
        }
        return 0;
    }
    if (args.value(0) == QLatin1String("solid")) {
        QFile f(args.value(1));
        QString text;
        if (f.open(QIODevice::ReadOnly)) {
            for (const QByteArray &line : f.readAll().split('\n')) {
                if (line.startsWith("X-KDE-Solid-Predicate=")) {
                    text = QString::fromUtf8(line.mid(22));
                }
            }
        }
        const Solid::Predicate p = Solid::Predicate::fromString(text);
        print(QStringLiteral("PREDICATE valid=%1").arg(p.isValid() ? QStringLiteral("true") : QStringLiteral("false")));
        for (const Solid::Device &d : Solid::Device::listFromType(Solid::DeviceInterface::StorageVolume)) {
            const auto *b = d.as<Solid::Block>();
            print(QStringLiteral("SOLID %1 %2 => %3").arg(b ? b->device() : d.udi(), d.udi(), p.matches(d) ? QStringLiteral("yes") : QStringLiteral("no")));
        }
        return 0;
    }
    return 2;
}
