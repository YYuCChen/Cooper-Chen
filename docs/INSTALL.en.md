**语言 / Language**　[简体中文](INSTALL.md) | [English](INSTALL.en.md)

# Installing Cooper Chen on your MINI

[Home](../README.en.md) · [Screen guide](../README.en.md#screens) · [Instructions for an AI assistant](#ai)

This guide covers a first installation on a MINI F56 Cooper S with **HU_ENTRYNAV2 / EntryEVO, 1280×480, ARMv7 Linux**. Gear logic is calibrated for the seven-speed DCT. For a preview, stop after step 1.

The plugin loads inside the factory HMI. Incompatible libraries or insufficient resources can cause a blank screen or restart loop. Park in P and maintain stable power. Have backups and a recovery method that works even if the HMI fails. Stop at the offline preview if you cannot recover independently, the unit is unidentified or another tool is using diagnostics.

<a id="startup-guard"></a>

## V1.1 startup protection and options for V1.0 owners

On one F56 the menu entry disappeared while the installed files were intact and the worker was running. Three launches lacked the 120-second stability record. The guard blocked the fourth. Short moves in a repair shop could explain this pattern, but the logs cannot identify the cause of each interruption.

**What changed?** Starting about 10 seconds after initialisation, a render tick with valid RPM and gear data marks the session healthy. The next distinct system boot then starts with a fresh count. Interface restarts within the same boot still count. After three unconfirmed launches the guard skips the next attempt for the rest of that boot. A new boot ID permits one retry. Full verification still requires 120 stable seconds.

**Limits.** Early power loss, late data or stalled rendering can prevent the early check. Cycling the ignition or waking the display may leave the boot ID unchanged. A full system crash after the early check may go uncounted. Manual disablement, damaged records and storage faults need separate investigation.

### Already running V1.0?

- **Frequent short moves or a previous lockout** make V1.1 worth considering. Confirm the old version works and its guard has cleared. Keep the exact package and checksum, back up the app and personal data, and have an installer familiar with recovery assess the migration. Avoid first-install steps on an existing installation. Never overwrite a loaded library.
- **Staying on V1.0** is reasonable if it works well. Around a series of short moves, allow at least 120 uninterrupted seconds after the plugin loads during normal use. The gauge page can stay closed. Look for a new `stable for 120 s: crash guard reset` after initialisation.
- **Entry already missing?** Preserve the package and data. Ask the installer to check `/var/local/data/CooperChen/gauge-app.log` for `app turned off` and inspect `app-guard` and any manual disable marker. Waiting cannot clear an active V1.0 lockout. Only after ruling out a real crash and confirming backups and independent recovery, the installer can rename the guard file for safekeeping while parked with stable power, reboot normally once and verify the entry and 120-second reset. Keep the directory and manual disable markers intact. Stop and investigate a blank screen, restart loop or recurring lockout.

<a id="ai"></a>

## Instructions for an AI assistant

Copy the following three paragraphs. Run the commands on the computer from the repository root.

> Help me prepare Cooper Chen V1.1 for my own MINI. Read README.en.md, docs/INSTALL.en.md, tools/deploy.py and deploy/hu.sh first. First installation only. Report the source revision, local changes, missing tools and fonts, then run the offline preview. If the model, firmware, resolution, backups, recovery method or previous installation status is unknown, list the gaps and stop.
>
> Proceed in stages. Preview offline → obtain approval to read the libraries → build and simulate offline → obtain approval for online preflight → confirm installation → wait for the owner to reboot → reconnect and verify. For each stage report the stage, target alias, exit code, redacted evidence or first error, and whether the next action writes to the unit. Do not chain stages. Use only my verified local SSH alias. Ask separately before connecting, writing, importing records, rebooting, removing software or attempting recovery. I will type any confirmation myself.
>
> Keep identifiers, libraries, logs, service records and backups local. Never request a VIN, keys, passwords or a complete diagnostic report. Stop on a nonzero exit, a changed target, lost connection, unexpected file, mount problem or crash guard activation. Record the last known state. Do not retry automatically, enable SSH, bypass checks, clear guard files, overwrite loaded libraries, restart the HMI or start recording.

### Keep a local record

- **Target** — Record the ECU name, software version, integration level, display resolution and verified SSH alias. Share only the outcome of the [compatibility check](../README.en.md#compatibility). Check HU-B2 versus HU-H2.
- **Recovery** — Confirm P, stable power and an independent route to recovery. Stop other diagnostic tasks and recording. Before writing, back up and verify the plugin directory, service configuration and existing data. Note which paths were absent. The deployment tool does not make these backups.
- **Session** — Record the source revision, package SHA-256 and the outcome of each step. Compare `/proc/sys/kernel/random/boot_id` locally before and after the reboot. Report only whether it changed. An SSH reconnection or startup animation alone proves little.

<a id="setup"></a>

## 1. Identify the unit and preview offline

Find the software information under My MINI or Settings. Menu names vary with firmware. Media and map versions do not identify the head unit. Check an existing diagnostic report or read-only ECU tree for **HU_ENTRYNAV2**. Confirm the resolution and software version. NBT Evo (HU-H2) uses a QNX HMI. NBT, NBT Evo, other resolutions and aftermarket Android head units are outside this procedure.

Choose an authorised SSH method for your own unit and firmware. Online steps assume existing root SSH over ENET with an independently verified host key. This project supplies no unlock procedure, keys or activation tools.

**Reference Mac** — Xcode Command Line Tools, Python 3.14, Pillow 13.0.0, Zig 0.15.2 and LLVM 22 with llvm-ifs and llvm-readelf. The renderer reads licensed local copies of Arial Bold, Arial Bold Italic, Impact and DIN Alternate Bold under `/System/Library/Fonts/Supplemental/`. Resolve missing fonts before continuing.

```sh
python3 -m venv .venv
source .venv/bin/activate
python3 -m pip install Pillow==13.0.0 ziglang==0.15.2
export ZIG="$(python3 -c 'import ziglang,pathlib;print(pathlib.Path(ziglang.__file__).parent/"zig")')"
export PATH="$(brew --prefix llvm@22)/bin:$PATH"
bash verify.sh
```

This example assumes Homebrew LLVM 22 is installed. Alternatively set `READELF`, `LLVM_IFS` and `ZIG` to absolute executable paths. Inspect the five pages in `out/screens/` for clipping. No car connection is needed. Dependency installation may require internet access.

<a id="runtime"></a>

## 2. Read the target libraries and build offline

Replace `my-mini` with your verified OpenSSH alias. Running `python3 tools/runtime.py` alone lists 12 required files offline. Only the command below connects to the car. It stops if `private/runtime.tar` already exists.

```sh
python3 tools/runtime.py --from-ssh my-mini
```

After `Saved private/runtime.tar locally`, you can disconnect ENET. The tool checks architecture, privileges, file names and ELF format. It cannot identify the vehicle model. After a firmware or hardware change, use a clean checkout and new libraries. Preserve the old package separately.

### On the Mac, run one command at a time

```sh
bash build.sh
python3 -B tests/helpers.py
python3 -B tests/deploy.py private
(cd out && shasum -a 256 -c Cooper-Chen-F56-V1.1.tar.sha256)
python3 tools/deploy.py preflight
```

The build checks ARM targets, symbols and resources. The simulation uses a temporary directory and a local Unix socket. Only the negative test cases in `tests/deploy.py` should print `STOP` and continue. Expect a zero exit code and a final `PASS install, verify, interrupted install, remove, low space, mappings and data retention`. The checksum check should say `OK`.

The last command validates the local package and prints `Offline only. preflight`. **No head-unit check has occurred.** All `tools/deploy.py` actions stay local when `--host` is omitted.

<a id="preflight"></a>

### Reconnect for online preflight

Reconfirm the alias, target and firmware used to obtain the libraries. With permission, run this step separately.

```sh
python3 tools/deploy.py preflight --host my-mini
```

The tool stages this archive in `/tmp` and checks package and runtime hashes, the read-only root, space and inodes, HMI processes, loaded libraries and installation conflicts. It does not install or trial-run the plugin. Require **exit code 0 and `PASS preflight`**. The owner must independently check Park, power, backups and vehicle-specific calibration.

Keep the exact `out/Cooper-Chen-F56-V1.1.tar` and matching `.sha256` file. Recovery depends on the original package. If Gauge, MINIStats, Cooper Chen or prior data are present, stop for a separate migration assessment. Avoid overwriting or deleting old paths.

<details>
<summary>Paths to check before writing</summary>

Check the following paths against [hu.sh](../deploy/hu.sh). If a first-install target already exists, preserve it and investigate. Keep file lists, hashes, permissions and ownership local. Verify the backups are readable.

```text
/opt/hmi/data/ro/Plugins/CooperChen/
/etc/systemd/system/cooper-chen.service
/etc/systemd/system/multi-user.target.wants/cooper-chen.service
/usr/local/bin/cooper-worker
/usr/local/bin/cc7-receiver
/var/local/data/CooperChen/
```

</details>

<a id="service"></a>

### Optional service baseline

**Skip this if engine hours at the last oil change are unknown.** With polling on, total mileage and engine hours remain available. 待恢复 means the baseline is pending. Since-service statistics and reset remain unavailable. The installation date is never assumed to be the oil-change date.

With a complete historical record, run `python3 tools/seed.py` locally. The Chinese prompts ask for the actual service date (`YYYY-MM-DD`), odometer in km and cumulative engine **minutes** at that time, in that order. Use a date from 2026 onwards through today and DME `0x583D` in six-minute increments. Check consistency with `0x48C8` on this vehicle. Do not infer a value from trip time or average speed.

Keep `private/service.seed` local. With explicit approval, append `--seed` to the first installation command. Subsequent oil changes use the service page and the current `0x48C8` reading.

<details>
<summary>Adding the first record after installation</summary>

Retain the original package and checksum. Generate the record, then run `python3 tools/deploy.py init-service` offline to check it. Apply the same parking, power, backup and recovery conditions. Pause polling and stop recording. Run each action separately as `python3 tools/deploy.py ACTION --host my-mini` and confirm success before continuing.

1. Run `verify` and then `park` to move the loading manifest aside. Confirm the root is read-only and reboot normally.
2. Run `unpark` to restore the manifest. While the plugin remains unloaded, run `init-service`. It checks the package, processes and mappings. Existing primary, backup and seed records are protected.
3. Confirm the root is read-only, reboot normally again, wait at least 120 seconds after initialisation and run `verify`. Enable polling and compare the service date and totals. Stop on any mismatch. Keep both records intact.

</details>

<a id="install"></a>

## 3. Confirm the installation

Proceed only after all previous checks pass. Write actions prompt in Chinese for action-specific confirmation. The owner should read the target and enter the requested phrase personally. The tool never reboots the unit.

```sh
python3 tools/deploy.py install --host my-mini
```

The installer repeats preflight, creates the data directory with polling paused, installs the plugin, worker, optional recorder and service, restores read-only mounting and checks files. After `PASS install` check `/proc/mounts` for `ext4` with `ro` on `/`. Record the boot identifier locally. If the connection drops during a write, see [recovery](#recovery).

<details>
<summary>Before rebooting · Check the root mount and save the boot ID</summary>

The owner can run these optional read-only checks in the same Mac terminal with approval. Run the first block **after a successful install, before rebooting**. It checks for a read-only root and keeps the boot identifier in the shell without displaying it.

```sh
cc_boot_before=$(ssh -T -o StrictHostKeyChecking=yes -o ClearAllForwardings=yes my-mini 'grep -Eq "^[^ ]+ / ext4 ro(,| )" /proc/mounts && cat /proc/sys/kernel/random/boot_id') &&
  test -n "$cc_boot_before" && echo "ROOT RO"
```

</details>

<a id="verify"></a>

## 4. Verify the new boot

Once installation is complete, the root is read-only and the original boot ID is recorded, the owner reboots the head unit normally **once**.

<details>
<summary>After rebooting · Check for a new boot in the same Mac terminal</summary>

**After rebooting**, confirm the target and obtain permission to reconnect before running the second block. `BOOT CHANGED` means only that the identifier changed. You still need the new log entries and `verify`. If a check fails or the original shell is lost, stop and review the local record.

```sh
cc_boot_after=$(ssh -T -o StrictHostKeyChecking=yes -o ClearAllForwardings=yes my-mini 'grep -Eq "^[^ ]+ / ext4 ro(,| )" /proc/mounts && cat /proc/sys/kernel/random/boot_id') &&
  test -n "$cc_boot_after" && test -n "$cc_boot_before" &&
  test "$cc_boot_after" != "$cc_boot_before" && echo "BOOT CHANGED"
```

</details>

1. Reconnect using the same verified alias. Confirm the same head unit and a different `boot_id`. If unchanged, stop to investigate. Avoid repeated restarts.
2. Allow at least 120 seconds of stable HMI operation after plugin initialisation. In `/var/local/data/CooperChen/gauge-app.log`, look for a **new** `onInit: base onInit` followed by `stable for 120 s: crash guard reset`. Earlier log entries or system uptime alone are insufficient.
3. Confirm the root is still read-only and run the check.

```sh
python3 tools/deploy.py verify --host my-mini
```

Expect `PASS verify`. Checks include installed hashes, service processes, the socket, loaded plugin and crash guard. While parked, open MINI Connected → Cooper Chen. Check all seven pages, the controller, Back and factory audio. For diagnostic data open 故障检查 (fault codes) and enable 诊断采集 (polling). Normal use does not require the optional recorder.

<a id="recovery"></a>

## Stop conditions

| Signal | Response |
| --- | --- |
| `digest` or `Local archive changed` | Identify the affected package, staged file or library. Check the target, firmware and original hashes. Never rewrite a checksum to pass a test. |
| `unexpected`, `mapping busy` or `plugin mapping still resident` | Leave files in place. Check old plugins, data directories and loaded libraries. Stop the first-install flow. |
| `space or inodes`, `root not ro` or `remount ro` | Stop writing. Check the relevant partition, available inodes and mount state. Avoid automatic cleanup and forced remounts. |
| `short uptime` or `120s stability evidence missing` | Check the boot change and stability evidence after the latest initialisation. Verify again only once stable. |
| Interrupted installation, crash guard, blank display or restart loop | Preserve the original package and last confirmed stage. Keep `app-guard`, `app.disable` and personal data intact. Use independent recovery if necessary. |

### Removal and interrupted installations

Park in P, maintain power, verify backups and recovery, and retain the original package. Pause polling, stop recording and confirm the crash guard has cleared normally. Use `python3 tools/deploy.py ACTION --host my-mini` for each step. Confirm each result before proceeding.

| When | Actions | Expected result |
| --- | --- | --- |
| Running normally | `verify` then `park` | Check the installation and move the entry aside while preserving the loaded library |
| After one normal reboot | `unpark` then `ready` | Confirm the library is unloaded and restore the entry for file checks |
| While still unloaded | `remove` then `empty` | Remove matching programs and services, retaining personal data |

A successful `empty` does not make the unit a clean first-install target. After an interrupted install, check mounts, process mappings and the remaining files against this exact package before considering `recover-parts`. It removes only recognised remnants and preserves personal data. Stop automation if files are unknown, the guard trips, read-only mounting fails or the screen goes blank.

**Privacy** — Keep runtime libraries, service records, build outputs and captures local. Never commit `private/`, `work/`, `out/`, `src/cc_atlas.inc`, SSH configuration or original vehicle logs. Do not upload your working directory to a cloud assistant.
