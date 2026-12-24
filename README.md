**语言 / Language**　[简体中文](README.md) | [English](README.en.md)

![Cooper Chen V1.0](docs/assets/visuals/00-cover.png)

# Cooper Chen

MINI F56 原厂 EntryNav2 车机上的仪表插件。五屏自绘仪表，外加保养、故障两张原生列表，以 RHMI PluginApp 的形式跑在原厂 HMI 里。数据来自 CDS 订阅和经 MOST 发出的只读诊断请求。

`V1.1` · `F56 Cooper S / B48 / 7DCT` · `HU_ENTRYNAV2 / 1280×480 / ARMv7` · `PolyForm-Noncommercial-1.0.0`

[适用范围](#适用范围) · [七屏图解](#页面) · [仓库目录](#仓库目录) · [离线交叉编译](#离线交叉编译) · [车机部署](#车机部署) · [交给 AI](docs/INSTALL.md#ai)

**V1.1 改进了短时挪车时的启动保护，触发后可在后续冷启动自动重试。** [升级建议与 V1.0 不升级的处理办法](docs/INSTALL.md#startup-guard)

## 上游

| 项目 | 提交 | 用到的部分 |
| --- | --- | --- |
| [cerary/MINI-EntryNav2-JCW-Gauge](https://github.com/cerary/MINI-EntryNav2-JCW-Gauge) | `48ebaee` | 仪表框架、原生绘制、构建工具 |
| [cerary/MINI-EntryNav2-MINIStats](https://github.com/cerary/MINI-EntryNav2-MINIStats) | `4c7ea00` | MOST 传输、DTC 解析、原生列表、中文故障码字典 |
| [MGD4096/Gauge-App-for-NBTEvo-and-EntryNav2](https://github.com/MGD4096/Gauge-App-for-NBTEvo-and-EntryNav2) | — | RHMI PluginApp 框架（Gauge 的上游） |

感谢 cerary（TAO）和 MGD4096。Gauge 的性能计时没有保留，位置让给了操控页；MINIStats 的清码功能没有带过来，诊断全程只读。

## 适用范围

**先看诊断报告里的主机型号。** MINI 的 [SIM 65 10 15，第 1 页](https://static.nhtsa.gov/odi/tsbs/2021/MC-10204665-9999.pdf#page=1) 把名字里都带 EVO 的两款主机分开列了。

| 主机 | Cooper Chen V1.1 |
| --- | --- |
| ENTRY NAV EVO（HU-B2，EntryNav2 / EntryEVO） | 目标平台。实车基准为一台 F56 Cooper S，B48、7DCT、1280×480、ARMv7 Linux。 |
| 其他 BMW / MINI 的 EntryNav2 | 待适配。先核对分辨率、固件和运行库，再确认本车的挡位编码、诊断数据及油箱容量。 |
| NBT EVO（HU-H2） | 原生 HMI 走 QNX 工具链。当前 Linux 构建和部署脚本不能直接用。 |

上游 [Gauge App 的构建说明](https://github.com/MGD4096/Gauge-App-for-NBTEvo-and-EntryNav2#build) 分别列了两个平台。本项目的 [构建目标](build.sh) 是 ARM Linux hard-float，[车端脚本](deploy/hu.sh) 还要求 `armv7l`、systemd、`HmiMain3D` 和对应的插件目录。仅凭 ID5 / ID6 的界面、圆屏或 SSH 能登录，无法判断能否安装。

在「我的 MINI」或「设置」里记录软件版本，再查控制单元树中的 `HU_ENTRYNAV2` 和屏幕规格。主机不明、其他分辨率、NBT、初代 EntryNav 或安卓主机，请停在离线预览。

## 页面

入口：**MINI 互联应用 → Cooper Chen**，默认进 01。首页按 **OPTION** 调出页面列表，旋钮选择；副页按 **BACK** 回首页。01–05 由插件绘制成位图送显，06–07 使用原车列表控件，旋钮和返回逻辑与原车一致。

01–05 的大图是 V1.0 绘制器的离线输出，右下角小图为实拍。06–07 按实车布局重绘，读数均为示例。

### 01 日常驾驶

![01 日常驾驶，主图模拟 D4 行驶，右下角实拍 P 挡怠速](docs/assets/visuals/01-drive.png)

- 增压表压 = (DME `0x4205` 增压绝压 − DME `0x4201` 环境压力) / 100，单位 bar。KOMBI 上也有一个 `0x4205`，内容完全不同（见 04），查 DID 时要连同控制单元一起记。
- 负荷取 OBD PID `0x04`；水温、油温、车内、蒸发箱温度来自 CDS。
- 前台 200 ms 一轮，指针在这个刷新率下会一顿一顿地走，所以转速做成分段色带。
- 挡位由 CDS 和 EGS 两路合并，见[挡位](#挡位)。

### 02 热车与润滑

![02 热车与润滑](docs/assets/visuals/02-warmup.png)

- 油温低于 90 °C 时，中央显示热车进度和预计剩余时间，按最近 1–5 分钟的油温斜率估算。到 90 °C 后，中央换成油压（DME `0x586F`）和转速。90 °C 只是界面切换点。
- OIL LEVEL 读 DME `0x442C`，即 BimmerTools 里的 Raw Value Oil Level，单位 mm。原厂电子油尺只给格数，换油后很长一段时间都是满格，这个值能看出变化。比较读数需要同一车位、相近油温和工况，坡度的影响远大于一两毫米。
- VOLTAGE 取 OBD PID `0x42`。RUN TIME 取 PID `0x1F`，是本次启动后的运行分钟数，与 06 的累计工时无关。

### 03 操控与车身动态

![03 操控与车身动态](docs/assets/visuals/03-motion.png)

- 转向角 `driving.steeringWheel`，油门 `driving.acceleratorPedal`，G 值 `driving.acceleration`。车机给出无效值（65535）时，纵向 G 改由车速差分推算。
- BRAKE % 不是踏板行程，也不是管路压力。`driving.brakeContact` 粒度很粗，轻踩就从 0 跳到十几；车辆行驶后再叠加纵向减速度，只适合看制动强弱。
- 四个 MAX 各自记录峰值，不一定出现在同一时刻。

### 04 油耗与行程

![04 油耗与行程](docs/assets/visuals/04-trip.png)

- TRIP AVG 取 CDS `driving.averageConsumption` 的第二组 `averageConsumption2`，并校验 `unit == 1`（L/100 km）。
- 16 根柱来自 KOMBI `0x4205`，实车约一分钟更新一格。回包里最新一格在最前，绘制时反序，最新的放在最右。
- 油量取 CDS `sensors.fuel` 的 `tanklevel`，按 44 L 满量程绘制，每格 2 L。
- 底栏 TRIP 由车速积分，FUEL USED 由 `engine.consumption` 计数器增量乘标定系数得到。两者按插件自己的行程周期累计，起点可能与旅行电脑不同。TRIP 大于 0 时，按 `FUEL USED ÷ TRIP × 100` 算出的百公里油耗不一定等于左侧均耗。
- 均耗面板和柱图共用一套阈值：≤ 8 绿，大于 8 且不超过 10 蓝，> 10 香槟色（L/100 km）。

### 05 燃油修正与三元温度

![05 燃油修正与三元温度](docs/assets/visuals/05-fuel-trim.png)

- Bank 1 STFT / LTFT 取 PID `0x06` / `0x07`，三元温度取 PID `0x3C`，进气流量取 PID `0x10`，实际 λ 取 DME `0x5889`。
- 读 STFT、LTFT 和 λ 之前，先查 PID `0x03` 燃油系统状态，第一路返回 `0x02`（闭环）才继续读，否则显示横线。冷启动开环阶段出现横线属正常现象。
- 三元温度不能反映颗粒捕集器的堵塞程度。

### 06 保养管理

![06 保养管理](docs/assets/visuals/06-service.png)

- 我按发动机工时记录换油周期，不只看里程。同样跑 5,000 km，均速 20 km/h 对应 250 h，均速 50 km/h 只有 100 h。
- 工时读 DME `0x48C8`，4 字节大端，除以 36,000 得到小时数。
- 换油后在 P 挡核对日期、总里程、总工时，确认后写入插件本地账本。之后按当前读数与基准的差值计算保养后里程、工时和均速。不写原厂 CBS。
- 首次安装时，没有换油当时的工时就留空，保养后统计显示「待恢复」，不会把安装日当成换油日。有完整记录的可以用 `tools/seed.py` [导入基准](docs/INSTALL.md#service)，工时须来自 DME `0x583D`（每格 6 分钟）。

### 07 故障检查

![07 故障检查](docs/assets/visuals/07-diagnostics.png)

- 读取 DME、EGS、DSC、BDC、KOMBI、HU 六个模块，按当前 / 历史分列。详情页显示故障码、状态和中文释义，释义来自 MINIStats 的字典。
- 先用 UDS `22 F1 86` 读取当前诊断会话，判断模块是否响应，再用 `19 02 AF` 读取故障码，不清码。
- 横线表示没有拿到有效结果，不等于 0 个故障。
- 连接其他诊断设备前，先在本页暂停「诊断采集」。

## 挡位

CDS `driving.gear` 的编码是 4 + 挡位，实车上 5 = D1。在这台 7DCT 上，D5、S5、M5 读出来都是 9，无法区分模式；实际挡位不变而在 D / S / M 之间切换时，`driving.gear` 可能不会推送新值。

因此首页另读 EGS `0xDA2E` 和 `0x40C1`，两项组合判断模式和挡位（[`gear_code`](worker/main.c)）。两路的时序不同：CDS 换挡即时，EGS 回包有延迟，例如 D3 → D4 后 EGS 可能仍报 3 挡。前端对这类滞后的 EGS 值最多屏蔽 2 s，EGS 跟上或出现第三个挡位时提前解除（[`Shift::show`](src/road.hpp)）。D / S / M 分别使用黄、橙、蓝底色。

## 运行结构

```
CDS ── 订阅 ──▶ 插件前端（HmiMain3D 进程内）── PNG ──▶ RHMI
                        ▲
                        │ 本地套接字
                        │
                 cooper-worker ── MOST ──▶ DME / EGS / DSC / BDC / KOMBI / HU
```

- 插件运行在 HmiMain3D 进程内，绘制不能等诊断回包。主动诊断交给独立进程 `cooper-worker`，请求限定在[白名单](worker/stats_proto.c)内：OBD `01` 的若干 PID、UDS `22` 的若干 DID，以及 `19 02 AF`。
- 五屏共用一块 1280×480 RGBA 画布和一个 512 KiB PNG 缓冲。每轮先比较量化后的数据，没有变化就跳过重绘、PNG 编码和送图。
- 「诊断采集」关闭时，依赖 worker 的字段可能留空。

| 模块 | 文件 |
| --- | --- |
| CDS 字段解析 | [src/cds_values.hpp](src/cds_values.hpp) |
| 诊断请求白名单与解码 | [worker/stats_proto.c](worker/stats_proto.c) |
| worker 主循环、挡位合并 | [worker/main.c](worker/main.c) |
| 仪表快照 | [src/render.cpp](src/render.cpp) |
| 五屏绘制 | [src/jcw_draw.cpp](src/jcw_draw.cpp) |
| 保养计算 | [src/service_ui.inc](src/service_ui.inc) |

## 仓库目录

```text
.
├── src/          RHMI 前端、CDS 订阅、仪表绘制、保养账本
├── worker/       MOST 诊断进程、请求白名单与本地通信协议
├── plugin/       CooperChen.manifest，原厂 HMI 加载入口
├── res/          菜单图标与字体许可
├── toolchain/    字形、界面资源、ARM 链接与打包校验
├── tools/        读取运行库、部署、保养导入与按需采集
├── deploy/       车端检查与安装脚本、systemd 服务
├── tests/        挡位、绘图与安装流程测试
├── docs/         安装指南、实拍与分屏图解
├── verify.sh     本机预览
└── build.sh      离线交叉编译
```

## 离线交叉编译

**只想看画面，做到第一步就够了。** 在 Mac 上按[环境准备](docs/INSTALL.md#setup)装好依赖，进入仓库根目录。当前脚本直接读 macOS 字体目录，模拟部署也用到了 macOS 的 `stat`。

```sh
bash verify.sh             # 模拟画面在 out/screens/
python3 tools/runtime.py   # 列出所需的 12 个库，不连车
```

**准备装车**时才需要从目标主机读取运行库。按[取库步骤](docs/INSTALL.md#runtime)核对主机和 SSH 别名。获准后在 Mac 执行 `python3 tools/runtime.py --from-ssh my-mini`，其中 `my-mini` 是已核验的本机 SSH 别名。拿到 `private/runtime.tar` 就可以断开 ENET。以下命令按行执行，任何一步失败都先停下。

```sh
bash build.sh
python3 -B tests/helpers.py
python3 -B tests/deploy.py private
(cd out && shasum -a 256 -c Cooper-Chen-F56-V1.1.tar.sha256)
```

Zig 0.15.2 按 `arm-linux-gnueabihf.2.15` 交叉编译前端 `libCooperChen.so`、后台 `cooper-worker` 和按需采集器 `cc7-receiver`。脚本检查动态符号和资源，生成 `out/Cooper-Chen-F56-V1.1.tar`。把它和同名 `.sha256` 一起留好，卸载时也要用。GitHub 源码包不含原车库、系统字形表或可安装的 tar。

## 车机部署

**仅适用于首次安装。** 已装 Gauge、MINIStats、Cooper Chen 或留有旧数据时，先评估迁移。插件随原厂 HMI 加载，库不匹配或空间不足可能导致黑屏或循环重启。驻车挂 P 挡、保持供电，先做好备份，确认 HMI 无法启动时仍可恢复。SSH 请按自己的主机和固件选择有权使用的方案。

使用取库时核验的同一个 SSH 别名。逐行执行，失败即停。省略 `--host` 只检查本地包。

| 阶段 | 在 Mac 上执行 | 通过条件 |
| --- | --- | --- |
| [预检](docs/INSTALL.md#preflight) | `python3 tools/deploy.py preflight --host my-mini` | `PASS preflight`。只在临时目录校验，未安装 |
| [写入](docs/INSTALL.md#install) | `python3 tools/deploy.py install --host my-mini` | `PASS install`，根分区恢复只读。脚本不重启 |
| 重启 | 由车主正常重启车机一次 | 启动标识已变，插件连续稳定至少 120 秒 |
| [验收](docs/INSTALL.md#verify) | `python3 tools/deploy.py verify --host my-mini` | `PASS verify`，驻车检查七页、旋钮、返回与原车音频 |

首次安装默认暂停诊断。验收后在「故障检查」打开「诊断采集」，再看油压、增压和故障列表。保养基准默认留空。

[给 AI 的分步指令](docs/INSTALL.md#ai) · [导入保养记录](docs/INSTALL.md#service) · [中断与卸载](docs/INSTALL.md#recovery)

## 验证状态

| 对象 | 状态 |
| --- | --- |
| V1.1 启动保护 | 一台 F56 驻车验证了短时健康标志、120 秒清零和页面操作。连续短启动及拦截后重试仅做模拟测试 |
| V1.1 发布源码 | 装车候选仍显示 V1.0。更新版本标识后重新编译并离线验证，32 张模拟图一致，发布构建未另行装车 |
| 通用安装 / 卸载脚本 | 仅离线模拟 |
| 其他车型及非 7DCT 变速箱 | 未测试 |

## 许可

沿用上游的 [PolyForm Noncommercial 1.0.0](LICENSE)，仅限非商业使用，禁止收费刷机、收费代装和商业打包。再分发请保留 [NOTICE](NOTICE) 和许可原文。个人项目，与 BMW、MINI 无官方关联。
