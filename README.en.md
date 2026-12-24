**语言 / Language**　[简体中文](README.md) | [English](README.en.md)

![Cooper Chen V1.0, the driving screen in a simulated MINI dashboard](docs/assets/visuals/00-cover.png)

# Cooper Chen

A native instrument panel for the factory EntryNav2 head unit in a MINI F56. The RHMI PluginApp draws five gauges and uses two factory lists for service records and fault codes. It subscribes to CDS events and sends read-only diagnostic requests over MOST.

`V1.1` · `F56 Cooper S / B48 / 7DCT` · `HU_ENTRYNAV2 / 1280×480 / ARMv7` · `PolyForm-Noncommercial-1.0.0`

[Compatibility](#compatibility) · [Seven screens](#screens) · [Repository layout](#repository-layout) · [Offline cross-compilation](#offline-cross-compilation) · [Deployment](#deployment) · [AI instructions](docs/INSTALL.en.md#ai)

**V1.1 improves startup protection for short moves and allows a retry on a later cold boot.** [Upgrade advice and options for V1.0 owners](docs/INSTALL.en.md#startup-guard)

## Credits

| Upstream | Commit | What Cooper Chen uses |
| --- | --- | --- |
| [cerary/MINI-EntryNav2-JCW-Gauge](https://github.com/cerary/MINI-EntryNav2-JCW-Gauge) | `48ebaee` | Gauge framework, native rendering and build tools |
| [cerary/MINI-EntryNav2-MINIStats](https://github.com/cerary/MINI-EntryNav2-MINIStats) | `4c7ea00` | MOST transport, DTC parsing, native lists and Chinese fault descriptions |
| [MGD4096/Gauge-App-for-NBTEvo-and-EntryNav2](https://github.com/MGD4096/Gauge-App-for-NBTEvo-and-EntryNav2) | — | The RHMI PluginApp framework behind Gauge |

Thanks to cerary (TAO) and MGD4096. I replaced the performance timer with a driving dynamics screen and left out the MINIStats code-clearing function. Diagnostic requests are read-only.

## Compatibility

**Check the head unit in your diagnostic report first.** MINI lists two different EVO units on [page 1 of SIM 65 10 15](https://static.nhtsa.gov/odi/tsbs/2021/MC-10204665-9999.pdf#page=1).

| Head unit | Cooper Chen V1.1 |
| --- | --- |
| ENTRY NAV EVO (HU-B2, EntryNav2 / EntryEVO) | Target platform. The reference car is one F56 Cooper S with a B48, seven-speed DCT, 1280×480 display and ARMv7 Linux. |
| EntryNav2 in other BMWs and MINIs | Unverified. Check display resolution, firmware and runtime libraries. Gear encoding, diagnostic data and tank capacity may differ. |
| NBT EVO (HU-H2) | Its native HMI requires a QNX build. The Linux binaries and installer here are incompatible. |

The [upstream Gauge App](https://github.com/MGD4096/Gauge-App-for-NBTEvo-and-EntryNav2#build) has separate build instructions for the two platforms. Cooper Chen [targets ARM Linux hard-float](build.sh). The [head-unit script](deploy/hu.sh) also expects `armv7l`, systemd, `HmiMain3D` and a specific plugin directory. An ID5/ID6 interface, a round display or a working SSH connection alone cannot establish compatibility.

Note the software version under My MINI or Settings. Check for `HU_ENTRYNAV2` in the ECU tree and confirm the display resolution separately. Stick to the offline preview for an unidentified unit, another resolution, NBT, first-generation EntryNav or an Android head unit.

## Screens

Open **MINI Connected → Cooper Chen**. Screen 01 opens first. Press **OPTION** to see the list, turn and press the controller to select a page, then press **BACK** to return to 01.

The large views on 01–05 come from the V1.0 renderer with simulated inputs. The bottom-right insets are photos from the car. Screens 06–07 reproduce the native lists with sample data. The in-car labels and annotations are in Chinese. The English explanations below follow the same screens.

### 01 Driving

![Speed, engine load, rev band, D4 and boost. The photo shows the car idling in Park.](docs/assets/visuals/01-drive.png)

- Boost in bar is the difference between absolute charge pressure (DME `0x4205`) and ambient pressure (DME `0x4201`), in kPa, divided by 100. KOMBI uses the same `0x4205` identifier for something entirely different on screen 04. Always pair a DID with its ECU.
- Engine load comes from OBD PID `0x04`. CDS supplies coolant, oil, cabin and evaporator temperatures.
- At roughly 200 ms between updates, a needle would move in visible steps. The segmented rev band runs white to 2,000 rpm, yellow to 6,500 rpm and red above that.
- The simulated view shows D4. In the photo the car is stationary, idling in green P. See [how gear selection works](#gear-selection).

### 02 Warm-up and lubrication

![Warm-up estimate, oil and coolant temperature, raw oil level and engine run time](docs/assets/visuals/02-warmup.png)

- The estimate uses the rate of oil temperature rise over the last one to five minutes. At 90 °C the centre switches to oil pressure (DME `0x586F`) and rpm. The threshold controls the display.
- OIL LEVEL reads DME `0x442C` in millimetres. This is the Raw Value Oil Level reading in BimmerTools. The factory gauge can stay full for a long time after an oil change. To track smaller changes, compare readings on the same level spot under similar conditions and at similar oil temperatures.
- VOLTAGE comes from PID `0x42`. RUN TIME (PID `0x1F`) counts minutes since this engine start. Screen 06 uses cumulative engine hours.

### 03 Driving dynamics

![Brake estimate, steering angle, peak acceleration in four directions and accelerator position](docs/assets/visuals/03-motion.png)

- Steering, throttle and acceleration use `driving.steeringWheel`, `driving.acceleratorPedal` and `driving.acceleration`. If the head unit reports 65535, changes in road speed provide a fallback for longitudinal acceleration.
- BRAKE % estimates braking intensity from the coarse `driving.brakeContact` signal and, once moving, longitudinal deceleration. It cannot measure pedal travel or hydraulic pressure.
- Each MAX value records its own peak. The four peaks can occur at different times.

### 04 Fuel and trip

![Trip average, fuel level, 16 consumption bars and trip counters](docs/assets/visuals/04-trip.png)

- TRIP AVG uses `averageConsumption2` from CDS `driving.averageConsumption` with `unit == 1` (L/100 km).
- KOMBI `0x4205` supplies 16 samples, roughly one per minute on the reference car. The renderer reverses the newest-first reply so the latest bar sits on the right.
- Fuel level uses `sensors.fuel.tanklevel` on a 44 L scale, 2 L per segment.
- TRIP integrates speed. FUEL USED accumulates changes in the `engine.consumption` counter with a calibration factor. For nonzero distance, `FUEL USED ÷ TRIP × 100` can differ from TRIP AVG because the counters may start at different times.
- Both the average and bars use green up to 8, blue above 8 through 10, and champagne above 10 L/100 km.

### 05 Fuel trims and catalyst temperature

![Bank 1 short- and long-term trim, catalyst temperature, mass airflow and lambda](docs/assets/visuals/05-fuel-trim.png)

- Bank 1 STFT and LTFT use PIDs `0x06` and `0x07`. Catalyst temperature uses `0x3C`, mass airflow `0x10` and measured λ DME `0x5889`.
- Before requesting trims and λ, the worker checks PID `0x03`. The first fuel system must report `0x02` (closed loop). Dashes during an open-loop cold start are normal.
- Catalyst temperature alone cannot tell you whether a particulate filter is clogged.

### 06 Service records

![Local oil-change log with distance, engine hours and average speed](docs/assets/visuals/06-service.png)

- I log engine hours alongside distance. Covering 5,000 km at an average of 20 km/h takes 250 hours. At 50 km/h it takes 100.
- DME `0x48C8` returns a four-byte big-endian count. Divide by 36,000 for hours.
- After an oil change, check the date, odometer and engine hours in Park. Confirming saves a local baseline for distance, hours and average speed since service. The factory CBS record stays untouched.
- Leave the baseline empty if you lack the original engine hours. The page shows 待恢复 (baseline pending). A complete [historical record](docs/INSTALL.en.md#service) requires DME `0x583D` in six-minute increments.

### 07 Fault codes

![Native fault list grouped by ECU with current and stored counts](docs/assets/visuals/07-diagnostics.png)

- DME, EGS, DSC, BDC, KOMBI and HU each have current and historical counts. Select an entry for the code, status and Chinese description from MINIStats.
- The worker checks for a response with UDS `22 F1 86`, then requests codes with `19 02 AF`. It never clears codes.
- A dash means no valid result. Only a numeric zero means none reported.
- Pause 诊断采集 (diagnostic polling) before connecting another diagnostic tool.

## Gear selection

On the reference 7DCT, CDS `driving.gear` reports 4 plus the gear number. D1 is 5. D5, S5 and M5 all return 9. Changing mode without shifting may produce no new CDS event.

The worker combines EGS `0xDA2E` and `0x40C1` in [`gear_code`](worker/main.c). During a D3 → D4 shift, CDS can report fourth while the slower EGS reply still says third. [`Shift::show`](src/road.hpp) suppresses the stale value for up to two seconds. The filter releases earlier if EGS catches up or another gear appears. D, S and M use yellow, orange and blue respectively.

## Architecture

```text
CDS ── events ──▶ Plugin inside HmiMain3D ── PNG ──▶ RHMI
                         ▲
                         │ Unix socket
                         │
                   cooper-worker ── MOST ──▶ DME / EGS / DSC / BDC / KOMBI / HU
```

- The renderer cannot block the factory HMI waiting for diagnostic replies. A separate worker handles the [allowlist](worker/stats_proto.c) of OBD `01` PIDs, UDS `22` DIDs and `19 02 AF`.
- Five screens share a 1280×480 RGBA canvas and a 512 KiB PNG buffer. If the quantised values have not changed, the plugin skips drawing, encoding and sending the image.
- Fields that depend on the worker may be blank while polling is paused.

| Component | Source |
| --- | --- |
| CDS parsing | [src/cds_values.hpp](src/cds_values.hpp) |
| Request filtering and decoding | [worker/stats_proto.c](worker/stats_proto.c) |
| Worker loop and gear selection | [worker/main.c](worker/main.c) |
| Display snapshot | [src/render.cpp](src/render.cpp) |
| Five instrument screens | [src/jcw_draw.cpp](src/jcw_draw.cpp) |
| Service calculations | [src/service_ui.inc](src/service_ui.inc) |

## Repository layout

```text
.
├── src/          RHMI client, CDS subscriptions, gauges and service log
├── worker/       MOST diagnostics, request allowlist and socket protocol
├── plugin/       CooperChen.manifest for the factory HMI
├── res/          Menu icon and font licence
├── toolchain/    Glyphs, UI resources, ARM linking and package checks
├── tools/        Runtime export, deployment, service import and optional recording
├── deploy/       Head-unit checks, installation scripts and systemd unit
├── tests/        Gear, rendering and deployment tests
├── docs/         Installation guide, photos and screen diagrams
├── verify.sh     Local preview
└── build.sh      Offline cross-build
```

## Offline cross-compilation

**For a preview, stop after the first block.** Follow the [Mac setup](docs/INSTALL.en.md#setup) and run from the repository root. The scripts use macOS font paths and the deployment simulation uses macOS `stat`.

```sh
bash verify.sh             # Simulated screens in out/screens/
python3 tools/runtime.py   # List 12 required libraries without connecting
```

For an installation, [read the libraries from your own head unit](docs/INSTALL.en.md#runtime). With approval run `python3 tools/runtime.py --from-ssh my-mini` on the Mac, replacing `my-mini` with your verified SSH alias. Once `private/runtime.tar` exists, disconnect ENET. Run one command at a time and stop on failure.

```sh
bash build.sh
python3 -B tests/helpers.py
python3 -B tests/deploy.py private
(cd out && shasum -a 256 -c Cooper-Chen-F56-V1.1.tar.sha256)
```

Zig 0.15.2 targets `arm-linux-gnueabihf.2.15` for `libCooperChen.so`, `cooper-worker` and the optional `cc7-receiver`. The build checks symbols and resources. Keep `out/Cooper-Chen-F56-V1.1.tar` and its `.sha256` file for removal or recovery. The source distribution excludes factory libraries, generated system glyphs and installable packages.

## Deployment

**First installation only.** Existing Gauge, MINIStats or Cooper Chen installations and leftover data need a separate migration plan. Incompatible libraries or low storage can leave the HMI blank or restarting. Park in P, maintain stable power, check your backups and ensure you can recover independently of the HMI. Use an authorised SSH method appropriate to your unit and firmware.

Use the same verified alias as for the library export. Run each command separately, stopping on any error. Without `--host` the tool checks only the local package.

| Stage | Command on the Mac | Evidence |
| --- | --- | --- |
| [Preflight](docs/INSTALL.en.md#preflight) | `python3 tools/deploy.py preflight --host my-mini` | `PASS preflight`. Temporary staging only |
| [Install](docs/INSTALL.en.md#install) | `python3 tools/deploy.py install --host my-mini` | `PASS install` and a read-only root. No automatic reboot |
| Reboot | Owner reboots the unit normally once | New boot ID, plugin stable for at least 120 seconds |
| [Verify](docs/INSTALL.en.md#verify) | `python3 tools/deploy.py verify --host my-mini` | `PASS verify`, then check all seven pages, controller, Back and audio while parked |

Polling starts paused. After verification, open 故障检查 (fault codes) and enable 诊断采集 (diagnostic polling) to check oil pressure, boost and fault data. The service baseline starts empty.

[Instructions for an AI assistant](docs/INSTALL.en.md#ai) · [Import an oil-change record](docs/INSTALL.en.md#service) · [Recovery and removal](docs/INSTALL.en.md#recovery)

## Verification status

| Component | Evidence |
| --- | --- |
| V1.1 startup guard | One parked F56 confirmed the early health marker, 120-second reset and menu operation. Repeated short starts and recovery after lockout were simulated only. |
| V1.1 release source | The in-car candidate still displayed V1.0. The relabelled build passed offline checks with 32 matching images. It has not been installed separately. |
| General installation and removal scripts | Offline simulation only |
| Other cars and transmissions | Untested |

## Licence

[PolyForm Noncommercial 1.0.0](LICENSE), following the upstream projects. Noncommercial use only. No paid flashing, paid installation or commercial bundles. Include [NOTICE](NOTICE) and the licence text when redistributing. Independent project, unaffiliated with BMW or MINI.
