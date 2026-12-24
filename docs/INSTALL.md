**语言 / Language**　[简体中文](INSTALL.md) | [English](INSTALL.en.md)

# 把 Cooper Chen 装到自己的车上

[首页](../README.md) · [车内图册](SCREENS.md) · [给 AI 的说明](#ai)

这份指南适用于 **MINI F56 Cooper S、HU_ENTRYNAV2 / EntryEvo、1280 × 480、ARMv7 Linux** 的首次安装。挡位逻辑以七速双离合为参照。只想先看效果，完成第一步的离线预览即可。

插件随原车 HMI 加载。库不匹配或资源不足可能引起黑屏或循环重启。全程驻车、P 挡、稳定供电，准备好本车备份和独立恢复途径。无法独立恢复、型号不明或诊断通道正在使用时，请停在离线步骤。

<a id="startup-guard"></a>

## V1.1 启动保护与 V1.0 车友建议

一台 F56 的 Cooper Chen 菜单入口消失了，安装文件完好，后台也在运行。日志显示，插件连续三次初始化后都没有留下稳定运行 120 秒的记录，第四次加载被保护机制拦下。维修期间频繁短距离挪车可能触发这种情况。现有日志无法确定每次中断的原因。

**V1.1 怎么判断？** 插件初始化约 10 秒后，如果界面仍在刷新，且已收到有效转速和挡位，下次车机冷启动就不再累计此前的未确认次数。同一次系统启动中，界面反复重启仍会计数。连续三次未确认后，下一次加载会跳过本轮，等车机系统启动标识改变再自动试一次。完整验收仍需连续稳定运行 120 秒。

**什么时候仍可能失效？** 短于 10 秒就断电、车辆数据迟到或界面停止刷新，都可能让短时判定落空。熄火再点火、熄屏再亮屏不一定会让车机冷启动。短时判定通过后才发生的整机重启也可能漏计。手动禁用、保护文件损坏或存储故障需要单独排查。

### 已装 V1.0，怎么选？

- **经常短途挪车，或曾丢过入口**，建议升级。先确认旧版正常、保护已清零，保存原安装包及摘要，备份应用和个人数据。由熟悉本车恢复流程的人核对版本并迁移。不要在已安装的车机上照抄首次安装流程，也不要覆盖运行中的库。
- **日常正常，暂不升级**，可以继续使用。连续挪车前后，尽量安排一次正常用车，让插件加载后连续运行至少 120 秒。无需一直打开仪表页。能查看日志时，以本次初始化后出现 `stable for 120 s: crash guard reset` 为准。
- **入口已经消失**，先保留原安装包和数据。请安装者检查 `/var/local/data/CooperChen/gauge-app.log` 是否出现 `app turned off`，并核对同目录的 `app-guard` 和手动禁用标记。V1.0 被拦截后无法靠等待清零。若确认只是误触发、没有真实崩溃迹象，且已有备份和独立恢复通道，可由安装者在驻车、供电稳定时将本次 `app-guard` 改名留存，正常重启一次，再验证入口和 120 秒清零记录。不要删除整个目录或移除手动禁用标记。黑屏、循环重启或再次触发时停止尝试，先查故障。

<a id="ai"></a>

## 可以直接发给 AI

复制下方整段。在电脑上操作，全程以仓库根目录为当前目录。先完成离线预览，连车和写入分开授权。

> 请帮我在自己的 MINI 上准备 Cooper Chen V1.1。先读 README.md、docs/INSTALL.md、tools/deploy.py 和 deploy/hu.sh。只做首次安装。先报告仓库版本、工作区改动、缺失的工具与字体，运行离线预览。型号、固件、分辨率、备份、独立恢复方式或旧插件状态不明时，列出缺项并停下。
>
> 依次进行「离线预览 → 授权取库 → 离线构建与模拟 → 授权预检 → 确认写入 → 车主重启 → 重连验收」。逐项报告阶段、目标别名、退出码、脱敏后的通过依据或首条错误、下一步是否写入。不要用一条命令串起各阶段。只用我本地已核验的 SSH 别名，连接、写入、保养导入、重启、卸载和恢复分别征得我的同意。确认短语由我自己输入。
>
> 只在本机保存主机标识、运行库、日志、保养数据和备份。不要索取 VIN、私钥、密码或完整诊断报告。退出码非零、目标变化、断连、未知文件、挂载异常或启动保护触发时，停下记录当前状态。不要自动重试、替我开 SSH、跳过校验、删除保护文件、覆盖旧库、重启 HMI 或开启采集。

### 动手前留一份本地记录

- **目标**　记录诊断报告里的主机型号、软件版本、集成等级、屏幕分辨率和本机核验过的 SSH 别名。只向助手报告核对结果。对照[适用范围](../README.md#适用范围)，尤其注意 HU-B2 与 HU-H2 的区别。
- **恢复**　确认驻车、P 挡、稳定供电，停止其他诊断任务和按需记录。检查独立恢复通道。写入前在本地保存并核对插件目录、服务配置与已有数据的备份，记录哪些目录原本不存在。部署工具不代做备份。
- **现场**　记下本次源码提交或版本、本地安装包 SHA-256、各阶段结果。重启前后在本机比对 `/proc/sys/kernel/random/boot_id`，对外只报告是否变化。重新连上 SSH 或看到开机动画都不足以证明启动已切换。

<a id="setup"></a>

## 1　确认型号，先离线看效果

从车机「我的 MINI」或「设置」中找软件更新、版本信息等页面，记下显示的软件版本。菜单随固件而异。媒体版本、地图版本和主机型号是不同字段。

再用已有的车辆诊断报告或只读识别工具查看控制单元树。确认主机条目是 **HU_ENTRYNAV2**，记录主机软件标识、集成等级和屏幕规格。不要只凭圆形边框、车型年份或 ID5 风格判断。NBT Evo（HU-H2）的 HMI 使用 QNX 构建。该机型、NBT、其他分辨率和改装安卓主机均不适用本流程。

每位 Bimmer 请按主机和固件选择自己有权使用的 SSH 方案。下文假设已通过 ENET 建立授权的 root SSH，已独立核验主机密钥。这里不提供开通工具、密钥或解锁步骤。

**电脑端参考环境**为 macOS、Xcode Command Line Tools、Python 3.14、Pillow 13.0.0、Zig 0.15.2、LLVM 22（含 llvm-ifs 和 llvm-readelf）。在仓库根目录执行。脚本从本机合法可用的 Arial Bold、Arial Bold Italic、Impact 和 DIN Alternate Bold 生成字形，缺字体时请先解决授权和可用性。

```sh
python3 -m venv .venv
source .venv/bin/activate
python3 -m pip install Pillow==13.0.0 ziglang==0.15.2
export ZIG="$(python3 -c 'import ziglang,pathlib;print(pathlib.Path(ziglang.__file__).parent/"zig")')"
export PATH="$(brew --prefix llvm@22)/bin:$PATH"
bash verify.sh
```

上例假设已安装 Homebrew LLVM 22。其他安装方式可直接设置 `READELF`、`LLVM_IFS` 和 `ZIG` 为对应程序的绝对路径。打开 `out/screens/` 检查五屏的模拟图片，确认文字和数字没有裁切。预览无需连车，首次下载依赖可能需要联网。

<a id="runtime"></a>

## 2　从本车取库，再离线构建

把下面的 `my-mini` 换成本地 SSH 配置中已核验的别名。只运行 `python3 tools/runtime.py` 会离线显示 12 个必需文件。带上别名才会连接车机，读取固定清单到电脑的 `private/runtime.tar`。已有同名文件时会停止。

```sh
python3 tools/runtime.py --from-ssh my-mini
```

看到 `Saved private/runtime.tar locally` 后可以断开 ENET。此命令检查架构、权限、文件清单与 ELF 格式，不能识别车型。固件变更或更换主机时在新的干净目录重新取库，保留原安装包，不要覆盖旧档。

### 在电脑上逐条执行

```sh
bash build.sh
python3 -B tests/helpers.py
python3 -B tests/deploy.py private
(cd out && shasum -a 256 -c Cooper-Chen-F56-V1.1.tar.sha256)
python3 tools/deploy.py preflight
```

构建检查 ARM 目标、动态符号和资源。`tests/deploy.py` 在 Mac 的临时目录模拟车机，需允许创建本地 Unix 套接字。只有这个测试中的预期拒绝用例会打印 `STOP` 后继续，最终应以 `PASS install, verify, interrupted install, remove, low space, mappings and data retention` 结束。摘要检查应显示 `OK`。

最后一条只核验本地包，输出 `Offline only. preflight`。**它没有访问车机。** 下文所有 `tools/deploy.py` 操作省略 `--host` 时都只做本地检查。

<a id="preflight"></a>

### 连回目标主机做预检

重新确认 SSH 别名、主机与固件和取库时一致。经同意后执行单独的在线预检。

```sh
python3 tools/deploy.py preflight --host my-mini
```

工具把本次 tar 暂存到车机 `/tmp`，核对包和运行库摘要、根分区只读状态、空间与 inode、HMI 进程、插件映射及安装冲突。预检不会持久安装，也不会试运行插件。**退出码为 0 且出现 `PASS preflight`** 才能继续。它不检查 P 挡、供电、备份或车型标定，这些由车主现场确认。

**保留本次完整的** `out/Cooper-Chen-F56-V1.1.tar` **及同名 .sha256 文件**，恢复时要用同一份包。安装前核对车机身份、软件与读取库时一致，确认资源余量、已备份插件目录、服务配置和已有数据，且清楚如何在 HMI 无法启动时独立恢复。已装 Gauge、MINIStats、Cooper Chen 或存在同名目录时，先单独评估迁移，切勿覆盖或盲删。

<details>
<summary>写入前核对这些位置</summary>

对照 [hu.sh](../deploy/hu.sh) 检查以下路径。首次安装时若已存在同名目标，保留原件并停下查明来源。只在本机记录文件清单、摘要、权限和属主，核实备份可读。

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

### 保养基准，默认不填

**没有上次换油时的发动机工时，就跳过这一步。** 开启诊断后仍可看总里程和总工时。保养页显示「待恢复」时，保养后统计和重置暂不可用。安装日期不会被记成换油日期。

**手头有完整记录**，在电脑上运行 `python3 tools/seed.py`，填入保养日期（`YYYY-MM-DD`）、当时总里程（km）和当时的发动机累计分钟数。仅接受 2026 年起的实际保养记录，工时须来自 DME `0x583D`（每格 6 分钟）。先确认这个计数与本车 `0x48C8` 的累计口径相容。切勿用本次启动时长或估算均速反推。

生成的 `private/service.seed` 只保存在本地。首次装车时，在下一步 install 命令末尾加 `--seed` 即可随包导入。后续换油直接在保养页核对并重置，使用当时的 `0x48C8` 工时，不再需要电脑。

<details>
<summary>已经装好，想在下次换油时补第一笔</summary>

保留原安装包和摘要，按上面的要求生成记录。先离线运行 `python3 tools/deploy.py init-service` 检查记录与包。驻车、供电和恢复条件同安装，暂停诊断与按需记录。下面每个动作都用 `python3 tools/deploy.py 动作 --host my-mini` 单独执行，通过后再继续。

1. 执行 `verify`，再执行 `park` 暂时移走插件入口，核实根分区只读后正常重启。
2. 执行 `unpark` 恢复入口。保持插件未加载，执行 `init-service`。工具会先检查原包、进程和映射，只允许首次导入，已有主记录、备份或初始记录均保留。
3. 确认只读后再次正常重启，稳定至少 120 秒再执行 `verify`。打开诊断，在保养页核对日期和累计值。遇到不一致就停止，不要删除主备文件强行导入。

</details>

<a id="install"></a>

## 3　确认写入

只在确认前两步通过后执行。核对终端显示的目标和动作，确认短语由车主本人输入。脚本不自动重启。未给 `--host` 时只核对本地包。

```sh
python3 tools/deploy.py install --host my-mini
```

脚本再次预检，创建应用数据目录，默认暂停诊断，安装插件、后台、按需采集器和服务，恢复只读挂载并检查文件。看到 `PASS install` 后核对 `/proc/mounts`，挂载点 `/` 的文件系统应为 `ext4`，选项中有 `ro`。记录当前启动标识。若写入中途断开，直接转到[中断处理](#recovery)。

<details>
<summary>重启前 · 只读核对根分区并记录启动标识</summary>

以下可选检查在授权后由车主在同一个 Mac 终端执行，`my-mini` 仍需换成本车别名。**安装成功后、重启之前**运行第一段。只读检查要求根分区为只读，并把本次启动标识留在当前终端，不打印原值。

```sh
cc_boot_before=$(ssh -T -o StrictHostKeyChecking=yes -o ClearAllForwardings=yes my-mini 'grep -Eq "^[^ ]+ / ext4 ro(,| )" /proc/mounts && cat /proc/sys/kernel/random/boot_id') &&
  test -n "$cc_boot_before" && echo "ROOT RO"
```

</details>

<a id="verify"></a>

## 4　重启与验收

确认写入完成、根分区只读且已记录启动标识后，由车主按本车正常流程重启**一次**。

<details>
<summary>重启后 · 在同一个 Mac 终端核对启动标识是否变化</summary>

**重启后**，重新核对目标。得到重连授权后再运行第二段。只有出现 `BOOT CHANGED` 才表示两次启动标识不同，仍需检查本次日志和 `verify`。任一步失败或原终端丢失时，停止并核实现场记录。

```sh
cc_boot_after=$(ssh -T -o StrictHostKeyChecking=yes -o ClearAllForwardings=yes my-mini 'grep -Eq "^[^ ]+ / ext4 ro(,| )" /proc/mounts && cat /proc/sys/kernel/random/boot_id') &&
  test -n "$cc_boot_after" && test -n "$cc_boot_before" &&
  test "$cc_boot_after" != "$cc_boot_before" && echo "BOOT CHANGED"
```

</details>

1. 使用同一个已核验的别名重新连接，确认主机身份不变、`boot_id` 已变。没有变化就停下检查，别连续重启。
2. 从插件初始化算起，等 HMI 连续稳定至少 120 秒。核对 `/var/local/data/CooperChen/gauge-app.log` 本次新增的 `onInit: base onInit`，其后应出现 `stable for 120 s: crash guard reset`。旧日志或单看系统运行时间都不够。
3. 确认根分区仍为只读，再执行验收。

```sh
python3 tools/deploy.py verify --host my-mini
```

看到 `PASS verify` 后再上屏检查。脚本验收包括已安装文件摘要、服务进程、套接字、插件加载映射和启动保护。进入「MINI 互联应用 → Cooper Chen」，驻车检查各页、旋钮返回和原车音频。需要补充诊断数据时，在「故障检查」中打开「诊断采集」。诊断开关与按需记录是两件事，正常使用无需启动采集器。

<a id="recovery"></a>

## 失败时先判断停在哪一步

| 现场信号 | 下一步 |
| --- | --- |
| `digest`、`Local archive changed` | 区分本地 tar、暂存包和运行库。核对目标主机、固件及原始摘要。不要改写摘要让校验通过。 |
| `unexpected`、`mapping busy`、`plugin mapping still resident` | 可能有旧插件、数据或仍在使用的库。保留文件，核对路径、进程和映射，停止首次安装。 |
| `space or inodes`、`root not ro`、`remount ro` | 停止写入，检查对应分区、可用 inode 和只读状态。不要让助手自行清理或强制挂载。 |
| `short uptime`、`120s stability evidence missing` | 核对本次启动标识及最新初始化后的稳定记录。只在确认正常且等待时间足够后重新验收。 |
| 安装中断、启动保护触发、黑屏或反复重启 | 保留原包和最后成功阶段。不要删除 `app-guard`、`app.disable` 或个人数据。必要时使用独立恢复通道。 |

### 正常卸载与中断处理

仅在驻车、备份、稳定供电、能独立恢复且仍保留原安装包的条件下进行。暂停诊断，结束按需记录，确认启动保护已解除。使用相同的 `python3 tools/deploy.py 动作 --host my-mini`，按顺序逐项执行。

| 时机 | 动作 | 预期结果 |
| --- | --- | --- |
| 正常运行时 | `verify`，然后 `park` | 核对安装，暂存加载入口，保留运行中的库 |
| 正常重启一次后 | `unpark`，然后 `ready` | 确认映射已卸载，再还原入口供文件校验 |
| 仍未加载时 | `remove`，然后 `empty` | 移除匹配的程序与服务，保留个人数据 |

正常卸载会留下数据目录，因此 `empty` 通过也不代表能重新走首次安装。每一步成功后再继续。若安装中断，不要反复重试。核实挂载、程序映射、残留文件和本次包一致后，才可评估 `recover-parts` 清理已识别的安装残片。它不会删除个人数据目录，后续首次安装检查可能因此停止。遇到未知文件、启动保护触发、只读恢复失败或黑屏时，停止自动化，使用事先准备的独立恢复途径。

**隐私**　只在本地保存运行库、保养记录、编译产物和采集数据。不要把 `private/`、`work/`、`out/`、`src/cc_atlas.inc`、SSH 配置或原车日志提交到仓库，也不要把整个工作目录交给云端 AI。
