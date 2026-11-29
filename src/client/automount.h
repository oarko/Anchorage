// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

// Plasma's own "mount on login" for drives (SPEC §11a, 1A): the per-drive switch of the
// Device Automounter (System Settings > Disks & Cameras > Device Auto-Mount), kept in the
// person's ~/.config/kded_device_automounterrc. Plasma mounts the drive through UDisks.
namespace anchorage::automount
{

// The Solid ID Plasma uses for a block device: /org/freedesktop/UDisks2/block_devices/sdb1.
QString udiFor(const QString &devicePath);

bool atLogin(const QString &udi);
// `name` is what the settings page shows for the drive.
void setAtLogin(const QString &udi, bool on, const QString &name);
// false if the person switched the automounter off altogether (then nothing is mounted).
bool enabled();

} // namespace anchorage::automount
