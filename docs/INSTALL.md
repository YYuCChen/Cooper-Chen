# 把 Cooper Chen 装到自己的车上

[首页](../README.md) · [车内图册](SCREENS.md) · [给 AI 的说明](#ai)

这份指南适用于 **MINI F56 Cooper S、HU_ENTRYNAV2 / EntryEvo、1280 × 480、ARMv7 Linux** 的首次安装。挡位逻辑以七速双离合为参照。只想先看效果，完成第一步的离线预览即可。

插件随原车 HMI 加载。库不匹配或资源不足可能引起黑屏或循环重启。全程驻车、P 挡、稳定供电，准备好本车备份和独立恢复途径。无法独立恢复、型号不明或诊断通道正在使用时，请停在离线步骤。

<a id="ai"></a>

## 可以直接发给 AI

> 帮我从这个目录准备 Cooper Chen。先读 README.md 和 docs/INSTALL.md，检查本机依赖、主机型号、软件版本、分辨率和恢复条件，运行离线预览。列出已确认和缺失的项目。请勿索取密码、私钥、VIN 或完整诊断报告。没有我明确同意，别连接车机。获准后使用我本地已核验的 SSH 别名，从我的主机读取所需库并本机构建。先做 preflight，把备份、预计改动、恢复方法和检查结果告诉我。写入、重启、导入保养记录或卸载前都要单独确认。遇到不匹配就停，别绕过校验。

## 1　确认型号，先离线看效果

从车机「我的 MINI」或「设置」中找软件更新、版本信息等页面，记下显示的软件版本。菜单随固件而异。媒体版本、地图版本和主机型号是不同字段。

再用已有的车辆诊断报告或只读识别工具查看控制单元树。确认主机条目是 **HU_ENTRYNAV2**，记录主机软件标识、集成等级和屏幕规格。不要只凭圆形边框、车型年份或 ID5 风格判断。NBT、NBT Evo、其他分辨率及改装安卓主机未在这个包内验证。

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

上例假设已安装 Homebrew LLVM 22。其他安装方式可直接设置 `READELF`、`LLVM_IFS` 和 `ZIG` 为对应程序的绝对路径。打开 `out/screens/` 检查五屏的模拟图片，确认文字和数字没有裁切。全程不用连车。

## 2　用自己车上的库构建

把下面的 `my-mini` 换成本地 SSH 配置中已核验的别名。只运行 `python3 tools/runtime.py` 会离线显示 12 个必需文件。带上别名才会连接车机，读取固定清单到电脑的 `private/runtime.tar`。已有同名文件时会停止。

```sh
python3 tools/runtime.py --from-ssh my-mini
bash build.sh
python3 -B tests/helpers.py
python3 -B tests/deploy.py private
python3 tools/deploy.py preflight --host my-mini
```

构建会检查 ARM 架构、动态链接符号和资源。模拟测试只在 Mac 临时目录中工作，预期拒绝用例会打印 STOP，最后一行应为 PASS。preflight 在车机临时目录暂存并校验本次构建，检查运行库、分区、空间、进程和安装冲突，无持久安装操作。任何命令失败都请先停下核对。

**保留本次完整的** `out/Cooper-Chen-F56-V1.0.tar` **及同名 .sha256 文件**，恢复时要用同一份包。安装前核对车机身份、软件与读取库时一致，确认资源余量、已备份插件目录、服务配置和已有数据，且清楚如何在 HMI 无法启动时独立恢复。已装 Gauge、MINIStats、Cooper Chen 或存在同名目录时，先单独评估迁移，切勿覆盖或盲删。

<a id="service"></a>

### 保养基准，默认不填

**没有上次换油时的发动机工时，就跳过这一步。** 开启诊断后仍可看总里程和总工时。保养页显示「待恢复」时，保养后统计和重置暂不可用。安装日期不会被记成换油日期。

**手头有完整记录**，在电脑上运行 `python3 tools/seed.py`，填入保养日期、当时总里程和当时的发动机累计分钟数。仅接受 2026 年起的实际保养记录，工时须来自 DME `0x583D`（每格 6 分钟）。先确认这个计数与本车 `0x48C8` 的累计口径相容。切勿用本次启动时长或估算均速反推。

生成的 `private/service.seed` 只保存在本地。首次装车时，在下一步 install 命令末尾加 `--seed` 即可随包导入。后续换油直接在保养页核对并重置，使用当时的 `0x48C8` 工时，不再需要电脑。

<details>
<summary>已经装好，想在下次换油时补第一笔</summary>

保留原安装包和摘要，按上面的要求生成记录。先离线运行 `python3 tools/deploy.py init-service` 检查记录与包。驻车、供电和恢复条件同安装，暂停诊断与按需记录。下面每个动作都用 `python3 tools/deploy.py 动作 --host my-mini` 单独执行，通过后再继续。

1. 执行 `verify`，再执行 `park` 暂时移走插件入口，核实根分区只读后正常重启。
2. 执行 `unpark` 恢复入口。保持插件未加载，执行 `init-service`。工具会先检查原包、进程和映射，只允许首次导入，已有主记录、备份或初始记录均保留。
3. 确认只读后再次正常重启，稳定至少 120 秒再执行 `verify`。打开诊断，在保养页核对日期和累计值。遇到不一致就停止，不要删除主备文件强行导入。

</details>

## 3　安装，重启后验收

只在确认前两步通过后执行。所有写操作都需要在终端输入与动作对应的确认短语。脚本不自动重启。未给 `--host` 时只核对本地包。

```sh
python3 tools/deploy.py install --host my-mini
```

脚本再次预检，创建应用数据目录，默认暂停诊断，安装插件、后台、按需采集器和服务，恢复只读挂载并检查文件。看到 PASS 后核实根分区只读，再按本车正常流程重启一次。确认启动已切换、主界面稳定至少 120 秒后执行：

```sh
python3 tools/deploy.py verify --host my-mini
```

验收包括已安装文件摘要、服务进程、套接字、插件加载映射和启动保护。另核对本次启动日志确有新的初始化及稳定记录。进入「MINI 互联应用 → Cooper Chen」，驻车检查各页、旋钮返回和原车音频。需要补充诊断数据时，在「故障检查」中打开「诊断采集」。诊断开关与按需记录是两件事，正常使用无需启动采集器。

## 卸载和中断处理

仅在驻车、备份、稳定供电、能独立恢复且仍保留原安装包的条件下进行。暂停诊断，结束按需记录，确认启动保护已解除。使用相同的 `python3 tools/deploy.py 动作 --host my-mini`，按顺序逐项执行。

| 时机 | 动作 | 预期结果 |
| --- | --- | --- |
| 正常运行时 | `verify`，然后 `park` | 核对安装，暂存加载入口，保留运行中的库 |
| 正常重启一次后 | `unpark`，然后 `ready` | 确认映射已卸载，再还原入口供文件校验 |
| 仍未加载时 | `remove`，然后 `empty` | 移除匹配的程序与服务，保留个人数据 |

每一步成功后再继续。若安装中断，不要反复重试。核实挂载、程序映射、残留文件和本次包一致后，才可评估 `recover-parts` 清理已识别的安装残片。它不会删除个人数据目录，后续首次安装检查可能因此停止。遇到未知文件、启动保护触发、只读恢复失败或黑屏时，停止自动化，使用事先准备的独立恢复途径。

**隐私**　只在本地保存运行库、保养记录、编译产物和采集数据。不要把 `private/`、`work/`、`out/`、`src/cc_atlas.inc`、SSH 配置或原车日志提交到仓库，也不要把整个工作目录交给云端 AI。
