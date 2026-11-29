#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Mount at login end to end (SPEC §11a), run by tests/vm/login.sh.

Samba and NFS servers inside the VM (from shares_scenarios), the test users from
e2e_scenarios (alice standard, nora netmount, dana driveadmins, sam sudo), real polkit on
tty3 and the installed helper. Covers: no password prompt for the allowed groups, the
folder and option rules, the password file never left behind or logged, the login program
(anchorage-login) mounting from a person's list and waiting for a server it can't reach,
and root unmounting everything when the person's last session ends (anchorage-logout).
"""
import re
import time

from e2e_scenarios import PASSWORDS, Console, check, create_users, put_file, ssh, summary
from shares_scenarios import SMB_PASSWORD, SMB_USER, setup_servers


def mount_of(folder):
    """FSTYPE OPTIONS of what is mounted at `folder`, or ''."""
    return ssh(f"findmnt -n -o FSTYPE,OPTIONS --mountpoint '{folder}' || true").stdout.strip()


def uid(user):
    return ssh(f"id -u {user}").stdout.strip()


def record(user):
    return ssh(f"sudo cat /run/anchorage/login/{uid(user)} 2>/dev/null || true").stdout


def main():
    print("Creating test users and the Samba/NFS servers in the VM...")
    create_users()
    setup_servers()
    smb_env = {"ANCHORAGE_E2E_PASSWORD": SMB_PASSWORD}
    serial = Console()

    # 1. nora (netmount): her own SMB share, no password prompt at all.
    serial.login("nora")
    res, prompts = serial.run(f"mount-login smb 127.0.0.1 anchorage /run/media/nora/Media {SMB_USER}", env=smb_env)
    m = mount_of("/run/media/nora/Media")
    check("nora mounts her SMB share at login without any password prompt",
          res.startswith("RESULT ok") and prompts == [] and m.startswith("cifs"), f"{res} {prompts} {m}")
    check("it is nosuid,nodev and hers (uid, private folder)",
          "nosuid" in m and "nodev" in m and f"uid={uid('nora')}" in m
          and ssh("sudo stat -c %U:%a /run/media/nora/Media").stdout.strip() == "nora:700", m)
    check("nora can write to it; alice can't even look in",
          ssh("sudo -u nora touch /run/media/nora/Media/from-nora && echo ok").stdout.strip() == "ok"
          and ssh("sudo -u alice ls /run/media/nora/Media >/dev/null 2>&1 && echo yes || echo no").stdout.strip() == "no")
    check("the password file is gone, and the password is in no log",
          ssh("sudo ls /run/anchorage | grep -c '^cred-' || true").stdout.strip() == "0"
          and ssh(f"sudo journalctl -b --no-pager | grep -cF -- '{SMB_PASSWORD}' || true").stdout.strip() == "0")
    rec_mode = ssh(f"sudo stat -c %U:%a /run/anchorage/login/{uid('nora')}").stdout.strip()
    check("root keeps a root-only record of it", "/run/media/nora/Media" in record("nora") and rec_mode == "root:600", rec_mode)

    # 2. A read-only NFS share in a folder of her own: soft (10C).
    ssh("sudo -u nora mkdir -p /home/nora/NAS")
    res, prompts = serial.run("mount-login nfs 127.0.0.1 /srv/anchorage-nfs /home/nora/NAS --ro --vers=4.2")
    m = mount_of("/home/nora/NAS")
    check("nora mounts an NFS share read-only in her home folder; it is soft",
          res.startswith("RESULT ok") and prompts == [] and m.startswith("nfs4") and re.search(r"\bro\b", m) and "soft" in m, f"{res} {m}")

    # 3. The rules: nobody else's folders, no system folders, nothing already mounted.
    ssh("sudo mkdir -p /home/dana/x && sudo chown dana: /home/dana/x")
    for folder, why in (("/etc/anchorage-x", "a system folder"), ("/run/media/dana/Media", "dana's place"),
                        ("/home/dana/x", "dana's home"), ("/run/media/nora/Media", "a folder already mounted")):
        res, prompts = serial.run(f"mount-login smb 127.0.0.1 anchorage {folder} {SMB_USER}", env=smb_env)
        check(f"nora can't mount at {why}", res.startswith("RESULT error") and prompts == [], res)
    res, _ = serial.run("unmount-login /")
    check("nora can't unmount what isn't one of her login mounts", res.startswith("RESULT error") and mount_of("/") != "", res)
    res, _ = serial.run("unmount-login /home/nora/NAS")
    check("nora unmounts her NFS share; her own folder stays",
          res.startswith("RESULT ok") and not mount_of("/home/nora/NAS")
          and ssh("sudo test -d /home/nora/NAS && echo yes").stdout.strip() == "yes", res)
    serial.logout()

    # 4. alice (standard): even with an administrator's password, the helper says no.
    serial.login("alice")
    res, prompts = serial.run(f"mount-login smb 127.0.0.1 anchorage /run/media/alice/Media {SMB_USER}", identity="sam",
                              password=PASSWORDS["sam"], env=smb_env)
    check("alice can't mount at login, even with an administrator's password",
          res.startswith("RESULT error") and "netmount" in res and not mount_of("/run/media/alice/Media"), f"{res} {prompts}")
    serial.logout()

    # 5. sam (administrator: sudo or wheel) needs no password either.
    serial.login("sam")
    res, prompts = serial.run(f"mount-login smb 127.0.0.1 anchorage /run/media/sam/Media {SMB_USER}", env=smb_env)
    check("an administrator mounts at login without a prompt too", res.startswith("RESULT ok") and prompts == [], f"{res} {prompts}")
    res, prompts = serial.run("unmount-login /run/media/sam/Media")
    check("and unmounts it; its folder is tidied away",
          res.startswith("RESULT ok") and not mount_of("/run/media/sam/Media")
          and ssh("test -e /run/media/sam/Media && echo yes || echo no").stdout.strip() == "no", res)
    serial.logout()

    # 6. The login program, from nora's own list: one share it can mount, one whose server
    #    doesn't exist (it waits for the network instead of complaining).
    check("nora's first logout already unmounted her SMB share (root, from her record)",
          not mount_of("/run/media/nora/Media") and record("nora") == "")
    serial.login("nora")
    ssh("sudo -u nora mkdir -p /home/nora/.config")
    put_file("nora", ".config/anchoragerc",
             "[Login Mounts][a]\nProtocol=nfs\nServer=127.0.0.1\nShare=/srv/anchorage-nfs\nFolder=/run/media/nora/photos\nReadOnly=false\n\n"
             "[Login Mounts][b]\nProtocol=nfs\nServer=no-such-server.invalid\nShare=/x\nFolder=/run/media/nora/away\n")
    put_file("nora", "agent.sh",
             "clear\nA=/usr/libexec/anchorage-login\n"
             "QT_QPA_PLATFORM=offscreen QT_FORCE_STDERR_LOGGING=1 timeout 30 \"$A\" > ~/agent.log 2>&1; echo __AGENT__ $?\n")
    serial.type("clear\n")
    time.sleep(1)
    serial.clear_counts()
    serial.type("bash agent.sh\n")
    serial.expect([r"__AGENT__ \d+"], 60)
    log = ssh("sudo cat /home/nora/agent.log").stdout
    m = mount_of("/run/media/nora/photos")
    check("the login program mounts the shares in nora's list", m.startswith("nfs") and "mounted" in log and "photos" in log, f"{m}\n{log[-600:]}")
    check("and keeps waiting for a server it can't reach, without a notification",
          "can't be reached yet" in log and "away" not in ssh("findmnt -rn -o TARGET").stdout, log[-600:])

    # 7. Logging out of her last session: root unmounts everything in her record.
    nora_uid = uid("nora")
    serial.logout()
    gone = False
    for _ in range(40):  # systemd waits a few seconds (UserStopDelaySec) before stopping user@
        time.sleep(1)
        if not mount_of("/run/media/nora/photos"):
            gone = True
            break
    journal = ssh(f"sudo journalctl -b --no-pager | grep 'anchorage-logout: uid {nora_uid}' || true").stdout
    check("when nora's last session ends, her login mounts are unmounted by root",
          gone and "/run/media/nora/photos: unmounted" in journal, journal[-600:])
    check("and her record is forgotten", ssh(f"sudo test -e /run/anchorage/login/{nora_uid} && echo yes || echo no").stdout.strip() == "no")

    return summary()


if __name__ == "__main__":
    raise SystemExit(main())
