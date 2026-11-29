// SPDX-License-Identifier: GPL-3.0-or-later
#include "automount.h"

#include <KConfigGroup>
#include <KSharedConfig>

namespace anchorage::automount
{

namespace
{
KSharedConfigPtr config()
{
    return KSharedConfig::openConfig(QStringLiteral("kded_device_automounterrc"), KConfig::NoGlobals);
}
} // namespace

QString udiFor(const QString &devicePath)
{
    return QStringLiteral("/org/freedesktop/UDisks2/block_devices/") + devicePath.section(QLatin1Char('/'), -1);
}

bool atLogin(const QString &udi)
{
    config()->reparseConfiguration(); // the settings page may have changed it
    return config()->group(QStringLiteral("Devices")).group(udi).readEntry("ForceLoginAutomount", false);
}

void setAtLogin(const QString &udi, bool on, const QString &name)
{
    KConfigGroup g = config()->group(QStringLiteral("Devices")).group(udi);
    g.writeEntry("ForceLoginAutomount", on);
    if (!name.isEmpty()) {
        g.writeEntry("LastNameSeen", name);
    }
    g.sync();
}

bool enabled()
{
    config()->reparseConfiguration();
    return config()->group(QStringLiteral("General")).readEntry("AutomountEnabled", true);
}

} // namespace anchorage::automount
