// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QStringList>

class MainWindow;
class QCommandLineParser;

// The command line that Dolphin's "Anchorage" menu and the Disks & Devices action use
// (SPEC §12). The same arguments come from a second launch while Anchorage is open
// (KDBusService), so they are applied to the window that is already there.
namespace launch
{
void addOptions(QCommandLineParser &parser);
// Opens what the options ask for in `window`. Arguments are only pre-filled into dialogs;
// they are checked like anything typed.
void apply(const QCommandLineParser &parser, MainWindow &window);
// For a second launch: `arguments` as KDBusService passes them (argv[0] first).
void apply(const QStringList &arguments, MainWindow &window);
} // namespace launch
