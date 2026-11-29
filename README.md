# Anchorage

**A KDE Plasma 6 app for drives, network shares and `/etc/fstab`, without hand-editing config files.**

Anchorage shows every drive, partition and network share on the computer in a Dolphin-style
window, and lets you decide where and when each one is mounted, and who may use it. You make
these choices in plain language ("mount it the first time the folder is opened", "any user may
mount it", "only the owner can open the files"). Anchorage writes the matching `/etc/fstab`
line, checks it, backs up the old file and test-mounts the result. Every option is explained:
the catalogue covers about 390 mount options for 21 file systems, including SMB and NFS.

> **Status: beta (0.9.0~beta2).** The core works and is tested heavily, including against
> real drives and real file servers, on Kubuntu 26.04 and Fedora 45/44 (SELinux on). Packages
> are on the [release page](#installing-the-beta-kubuntu-2604-fedora-45-and-44). Server
> discovery, "mount on login" and desktop integration are still to come (see
> [Roadmap](#roadmap)). Try it in a virtual machine, not on a computer you depend on.

![Anchorage's main window: drives and network shares as tiles, with details of the selected drive](docs/screenshots/main.png)

<table>
<tr>
<td><img src="docs/screenshots/editor-basic.png" alt="Entry editor, Basic tab: drive, mount point, file system, and other places it is shown at"></td>
<td><img src="docs/screenshots/editor-access.png" alt="Entry editor, Access tab: when it mounts, who can mount it, and boot safety, in plain language"></td>
</tr>
<tr>
<td align="center">Choose the drive, where it goes and what file system it has…</td>
<td align="center">…then when it mounts and who may use it, in plain words.</td>
</tr>
<tr>
<td><img src="docs/screenshots/connect.png" alt="Connect to Server: the SMB shares and NFS exports of a NAS"></td>
<td><img src="docs/screenshots/backups.png" alt="Backups page: the current /etc/fstab and a backup side by side"></td>
</tr>
<tr>
<td align="center">List a server's SMB shares and NFS exports.</td>
<td align="center">Compare and restore backups of <code>/etc/fstab</code>.</td>
</tr>
</table>

## What works today

**Seeing what is there**
- Drives, partitions, `/etc/fstab` entries and current mounts in one view (Places | tiles |
  details, like Dolphin), filtered by All / Drives / Network / System, with search.
- System entries (`/`, `/home`, `/boot`, swap…) are hidden from standard users. For
  driveadmins and administrators they are locked until "Allow Editing System Entries" is on.

**Editing `/etc/fstab`**
- Entry editor with three tabs and a live preview of the fstab lines:
  - **Basic**: pick a detected drive, choose how it is identified (UUID, label, partition UUID,
    path), the file system, and the mount point. Mount points come from a list that starts with
    where the drive is mounted right now, then `/mnt/<label>`, `/media/<label>` and your
    personal folder; there is also a Browse button.
  - **Access**: when it mounts (at start-up / when asked / when its folder is opened), who may
    mount it, who owns the files and with which permissions (FAT, exFAT, NTFS, SMB), and boot
    safety (`nofail`, `_netdev`). Each choice shows the options it writes.
  - **Advanced**: every option for the file system, with description, default and valid
    values; risky ones are flagged.
- **Also show it at…**: the same drive (or a folder on it) at more places, as bind entries.
  They wait for the drive and are never mounted without it, so programs never see an empty
  folder in its place.
- Changes are collected until you click **Apply** (with Discard and a line-by-line Preview).
  The original layout, comments and alignment of `/etc/fstab` are kept byte for byte.
- Before saving: Anchorage checks your rights, asks you to type the path for protected system
  locations, and runs `findmnt --verify`. After saving: each new or changed entry is
  test-mounted, with **Undo** if that fails.

**Mounting**
- Mount and Unmount for fstab entries. Entries marked "any user" are mounted as you, with no
  password, like in a terminal.
- **Mount At…**: mount a drive at a chosen folder without changing fstab (driveadmins and
  administrators).
- When a drive is in use, Anchorage names the programs using it and offers Try Again.
- Mounts that are opened on first access go through systemd, so it keeps watching the folder.

**Network shares**
- **Connect to Server…**: type a server's name or address (`nas.local`, `smb://nas`,
  `//nas/share`, `nas:/export`) to list its SMB shares (with a login when needed) and NFS
  exports, including which NFS versions it offers.
- Add a share to fstab through the editor, or mount it at a folder with **Mount At…**. For
  NFS, pick a version or leave it on Automatic; Anchorage warns if the server doesn't offer
  the chosen one.
- **Saved logins**: SMB passwords go into a root-only file
  (`/etc/anchorage/credentials/<you>-<server>-<user>`), never into `/etc/fstab`, which every
  user can read. Standard users can only use their own saved logins.
- Passwords already typed into `/etc/fstab` are flagged for driveadmins and administrators,
  with **Move to a Safe File**; once moved, they are removed from every backup too.
- Missing `cifs-utils` or NFS tools: **Install** through PackageKit, or copy the right
  command for apt, dnf, zypper or pacman.
- Mount errors are explained in plain language (NFS version not offered, access refused,
  wrong SMB login).

**Mount at login** (members of `netmount` or `driveadmins`, and administrators)
- **Mount at Login…** in Connect to Server (and in Dolphin's Anchorage menu on `smb://` and
  `nfs://` folders) mounts a share *for you* every time you log in: in
  `/run/media/<you>/<share>` (Dolphin lists it with your drives) or in an empty folder of
  yours inside your home folder. Read-only and the SMB/NFS version can be chosen.
- No password prompt at login. The share's password is kept in your wallet (KWallet), never
  in a file; only you can open the mounted folder.
- If the server can't be reached yet (Wi-Fi still connecting, laptop away from home),
  Anchorage waits and tries again when the network changes. A locked wallet or a refused
  password gives a notification with a **Mount…** button.
- Your login mounts are unmounted when you log out of your last session.
- Removable drives get **Mount at Login** too: it switches Plasma's own setting for that
  drive (System Settings › Disks & Cameras › Device Auto-Mount).

**In Dolphin and the Disks & Devices popup**
- Right-click an `smb://` or `nfs://` folder → **Anchorage → Add to fstab…** or **Mount At…**:
  Connect to Server opens with that share (or just that folder of it) chosen; you type the
  password and click. Dolphin's Network view finds servers for you: right-click one →
  **Anchorage → Connect to Server…**.
- Right-click any local folder → **Anchorage → Show in Anchorage** shows the drive or share it
  is on (or opens its settings, on the folder where it is mounted).
- **Set up in Anchorage…** in the Disks & Devices popup opens a drive's settings.
- Only one Anchorage window: these open in the window you already have.
- With many right-click add-ons installed, Dolphin groups them, so the submenu is at
  **Actions → Anchorage**.

**Backups and settings**
- A backup is made before every change (the newest 10 are kept; adjustable from 1 to 100).
- The Backups page compares the current file with any backup **side by side**: red for lines a
  restore would remove, green for lines it would bring back, yellow for changed lines with the
  differing characters underlined. Restoring is itself backed up, so it can be undone.
- System-wide settings (backups to keep, driver suggested for NTFS drives, new versions) for
  driveadmins and administrators.

**New versions**
- Anchorage can check GitHub once a day and show **New version available** in the status bar;
  click it to open the release page. It only tells you: it never downloads or installs anything.
- It's off until a driveadmin or administrator answers the question at the first start (or
  chooses in Settings: Off, Stable releases, or Beta and stable releases). The answer applies to
  everyone on the computer.
- The check asks GitHub's public releases list and sends nothing about you or your computer
  beyond what any web request does (your IP address reaches GitHub).

## How it keeps the system safe

- **The app never runs as root.** It refuses to start as root. Changes go through a small
  privileged helper (KAuth + polkit), which asks for a password.
- **The helper trusts nothing from the app.** It decides for itself who you are and checks
  every request again: who may change system entries, where mount points may go (protected
  locations such as `/etc`, `/usr` or `/boot` are refused or need typed confirmation),
  which folders may be shown elsewhere, and that the file didn't change since you opened it.
- **It only ever writes fixed files**: `/etc/fstab`, its backups, `/etc/anchorage/config` and
  saved logins in `/etc/anchorage/credentials/` (root only).
  Writes are atomic, folders are created without following symbolic links, and no shell
  is ever used.
- Permission tiers (see [`docs/SPEC.md`](docs/SPEC.md) §4):

  | Who | Can |
  |---|---|
  | Everyone | See drives and shares; mount "any user" entries |
  | Standard users with an administrator's password | Change non-system entries in the usual places (`/mnt`, `/media`, `/srv`, home folders) |
  | `driveadmins` group (own password) | Everything, including system entries, other locations, Mount At… and settings |
  | `sudo` group (administrators) | Everything, including protected locations after typing the path |

  Membership of `driveadmins` is effectively root access: anyone who can edit fstab freely
  can take over the computer. Only add people you would trust with `sudo`.

## Roadmap

Done for the beta: everything under [What works today](#what-works-today), and packages for
Kubuntu 26.04 and Fedora 45/44. Next, roughly in this order:

1. Per-drive "allow users to mount without a password" (then also in Dolphin's Anchorage
   menu).
2. **Finding servers** inside Anchorage too (mDNS, WS-Discovery); for now, Dolphin's Network
   view does that.
3. Mounting new "Also show it at…" places right after Apply.
4. Later: sharing folders over SMB and NFS, and mounting removable drives as the user
   through UDisks.

The full design, including every agreed decision, is in [`docs/SPEC.md`](docs/SPEC.md).

## Installing the beta (Kubuntu 26.04, Fedora 45 and 44)

> **This is a beta.** Anchorage changes system files such as `/etc/fstab`, and a mistake there
> can stop a computer from starting. Try it in a virtual machine or on a computer you don't
> depend on, never on production systems. It warns you about this at every start (you can
> turn that off for each version).

Download the package for your system, and its `.sha256` file, from the
[GitHub release](https://github.com/oarko/Anchorage/releases/tag/v0.9.0-beta2) and install it
with your package manager, which also installs the KDE libraries it needs:

```sh
# optional: check the download (it prints "OK")
sha256sum -c anchorage_0.9.0-beta2_amd64.deb.sha256
sha256sum -c anchorage-0.9.0-beta2-1.fc45.x86_64.rpm.sha256

sudo apt install ./anchorage_0.9.0-beta2_amd64.deb      # Kubuntu / Ubuntu 26.04
sudo dnf install ./anchorage-0.9.0-beta2-1.fc45.x86_64.rpm   # Fedora 45 (fc44: Fedora 44)
```

Then open **Anchorage** from the application menu. As an administrator (a member of `sudo`, or
`wheel` on Fedora) you can do everything with your own password. The package creates two empty groups for everyone
else:

```sh
sudo usermod -aG netmount alice      # may add network shares and save logins for them
sudo usermod -aG driveadmins alice   # may change everything (effectively root: be careful)
```

They need to log out and in again first. On Fedora, SELinux stays on: Anchorage is tested
with it enforcing.

Found a problem? See [Reporting a problem](#testing-the-beta).

**Uninstalling** (`sudo apt remove anchorage`) never changes `/etc/fstab`: drives, binds and
shares that Anchorage added keep working without it. The beta asks whether to delete
`/etc/anchorage` too (saved logins, backups, settings); it suggests keeping it when shares
still use a saved login there, because they stop mounting without it. A release keeps the
folder on remove, and `purge` deletes only the saved logins that nothing uses any more.
On Fedora (`sudo dnf remove anchorage`), the package can't ask, so it always keeps
`/etc/anchorage` and says how to delete it.

## Building (Kubuntu 26.04)

```sh
sudo apt install build-essential cmake ninja-build extra-cmake-modules qt6-base-dev qt6-tools-dev \
  libkf6coreaddons-dev libkf6i18n-dev libkf6xmlgui-dev libkf6widgetsaddons-dev libkf6auth-dev \
  libkf6itemviews-dev libkf6colorscheme-dev libkf6solid-dev libkf6dbusaddons-dev libkf6wallet-dev libkf6notifications-dev pkg-config libsmbclient-dev
```

```sh
cmake --preset dev          # Debug build with AddressSanitizer + UndefinedBehaviorSanitizer
cmake --build --preset dev
ctest --preset dev
./build/dev/bin/anchorage
```

Use the `release` preset for a hardened, optimised build (`build/release`).

Run from the build folder, Anchorage can show everything but can't change anything: the
privileged helper and its polkit rules have to be installed for that
(`sudo cmake --install build/release`), or build the package. Please do either in a virtual
machine.

To build the `.deb` in a clean Ubuntu 26.04 container (needs only Docker) and check it with
lintian: `packaging/build-deb.sh` (output in `build/deb`). The Fedora `.rpm`s, in clean
Fedora 45 and 44 containers and checked with rpmlint: `packaging/build-rpm.sh` (`build/rpm`). The version comes from
`debian/changelog` and must match `CMakeLists.txt`; a `~beta` or `~rc` version is always a
beta build.

## Testing the beta

Thank you for trying it! Use a virtual machine or a spare computer: Anchorage edits
`/etc/fstab`, and a bad line there can stop a computer from starting.

**Good things to try**
- Add a spare USB stick or second drive at a folder of your choice, pick when it mounts
  (at start-up, when asked, or the first time its folder is opened) and who may mount it.
- **Connect to Server…** with your NAS or another computer's shared folders (SMB or NFS),
  save the login and add the share. Then restart and check it came back.
- Show a drive (or one folder on it) at a second place with **Also show it at…**.
- **Mount at Login…** a share of yours (you need to be in `netmount`, see below), then log out
  and in again: it should be there, without a password prompt, and gone after you log out.
  Try it on a laptop away from home too, and with a wrong password.
- In Dolphin, right-click a share (Network view or `smb://…`) and a local folder, and try the
  **Anchorage** submenu; and **Set up in Anchorage…** in the Disks & Devices popup.
- Change something, look at the Backups page, and restore an older version.
- Log in as an ordinary user and see what they can and can't do.

**What to expect**
- A beta warning at every start (you can turn it off for each version).
- If you're a driveadmin or administrator, a question at the first start: should Anchorage
  check GitHub for new versions? "Check for New Versions" means you hear about the next beta
  in the status bar.
- A password prompt from your desktop when you save or mount. That is the root helper
  asking polkit; the app itself never runs as root.
- Nothing is written until you click **Apply**. Before writing, Anchorage checks the new file;
  afterwards it test-mounts every new or changed entry and offers **Undo** if that fails.
- A backup of `/etc/fstab` before every change, in `/etc/anchorage/backups/`.
- A saved login belongs to one server *name*: a password saved for `192.168.1.20` isn't used
  for `nas.local`, even if they are the same computer. If an entry says its login isn't saved
  yet, edit it and type the password.
- Not there yet: finding servers inside Anchorage (use Dolphin's Network view and its
  Anchorage menu); see [Roadmap](#roadmap).

**If something goes wrong**
- Use **Undo** after a failed test mount, or restore a backup from the Backups page.
- If the computer stops at an emergency prompt while starting, log in there and put the
  newest backup back (it is the file as it was before the last change), then reboot:

  ```sh
  mount -o remount,rw /
  ls -t /etc/anchorage/backups/ | head -1        # e.g. fstab-2026-11-28T13-25-41Z
  cp /etc/anchorage/backups/<that file> /etc/fstab
  ```
- Uninstalling never changes `/etc/fstab` (see [Installing the beta](#installing-the-beta-kubuntu-2604-fedora-45-and-44)).

**Reporting a problem:** what you did, what you expected, and what happened, plus the logs:
start Anchorage from a terminal (`anchorage`) for the app's lines, and run
`journalctl -b | grep anchorage` for the helper's. Passwords are never logged, but check
the logs for server or user names you'd rather not share. Open an issue at
<https://github.com/oarko/Anchorage/issues>.

## For developers: the test suite

Nothing in the test suite touches the real `/etc/fstab` or the mounts of the computer it
runs on.

- `ctest --preset dev`: the fstab reader/writer (comments and layout kept byte for byte),
  permission rules, option catalogue, mount rules, and the real main window built from
  fixtures.
- Fuzzing (libFuzzer) for the fstab parser, the permission rules and the option parser.
- Throwaway containers that run as root: `tests/docker/run-root-tests.sh`, and
  `tests/docker/run-mount-tests.sh`, which really mounts every Access choice and every option
  on 14 file systems (about 1,460 mounts).
- Test VMs (Kubuntu 26.04, and Fedora with SELinux enforcing) with real password prompts:
  permissions, the editor and a reboot, SMB and NFS servers, real drives, and installing,
  upgrading and removing the packages (`tests/vm/`).
- The screenshots above come from generic test data (`tests/data/readme/`):
  `ANCHORAGE_README_SHOTS=docs/screenshots ./build/dev/bin/guitest readmeScreenshots`.

These tests corrected the option catalogue for kernel 7.0 and `mount.cifs`, and found
surprises that Anchorage now handles: `mount` reporting success for a missing `nofail`
drive, ntfs3 leaving an NTFS drive's top folder open to every user, and bind mounts showing
an empty folder when their drive is gone. [`CLAUDE.md`](CLAUDE.md) explains how each test works.

## License

GPL-3.0-or-later. See [`LICENSE`](LICENSE).
