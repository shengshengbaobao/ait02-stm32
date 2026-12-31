# AIT02 · AI 专用 TTL 全自动刷机适配器（STM32F103）

![firmware](https://img.shields.io/badge/firmware-v0.2.0-2563EB?style=flat-square)
![MCU](https://img.shields.io/badge/MCU-STM32F103C6T6%20%2F%20C8T6-0F172A?style=flat-square)
![USB](https://img.shields.io/badge/USB-CAFE%3A4010%20%C2%B7%20%E5%8F%8C%20CDC-334155?style=flat-square)
![TTL](https://img.shields.io/badge/TTL-3.3V%20%C2%B7%20115200%208N1-059669?style=flat-square)
![size](https://img.shields.io/badge/prebuilt-24%2C272%20B-D97706?style=flat-square)

**AIT02** 是一块基于 **STM32F103 蓝板** 的 USB 适配器：一条 USB 线同时提供
**命令控制台** 和 **原始 TTL 透传口** 两个虚拟串口，外加两路继电器分别控制
**目标板电源** 与 **复位按键**。AI / 脚本可以通过串口全自动完成目标板的上下电、
硬复位、UART 刷机与日志抓取，不需要人手动按电源键或 RESET 键。

固件基于 [anatol/usb-relay](https://github.com/anatol/usb-relay) 改造：由原来的单 CDC
继电器控制台扩展为 **双 CDC（控制台 + TTL 桥）+ 双路继电器**，并修复了 STM32F1
FSDEV IN 端点发包即触发主机复位的问题（见 [调试记录](#调试记录in-端点一挂数据主机就复位)）。

> 📖 **第一次用？先看 [《AIT02 操作手册（小白版）》](https://shengshengbaobao.github.io/ait02-stm32/)** —— 零基础从接线、装 MobaXterm、打开串口到逐条命令与故障排查。
> 网页版即 [`docs/index.html`](docs/index.html)，Markdown 源文件在 [`docs/manual.md`](docs/manual.md)。

---

## 接线图（刷入固件后）

<p align="center">
  <img src="assets/wiring-stm32f103.png" alt="AIT02 接线图：STM32F103 + 5V 光耦继电器模块 + 目标板 TTL" width="100%">
</p>

> 矢量源文件：[`assets/wiring-stm32f103.svg`](assets/wiring-stm32f103.svg)。图中把两个 `G` 画在板子左右两侧只是为走线清晰，**实物上所有 `G` / `GND` 引脚内部相通、任选一个即可**（见下方引脚表）。

### 引脚定义

| 功能 | STM32 引脚 | 排针位置（元件面朝上、Type-C 朝上） | 接到 |
| --- | --- | --- | --- |
| 继电器 1 · 目标板电源 | **PB12** | 左侧排针第 1 脚 `B12` | 继电器模块 `IN1` |
| 继电器 2 · 目标板复位 | **PB13** | 左侧排针第 2 脚 `B13` | 继电器模块 `IN2` |
| 继电器模块供电 | `5V` | 左排倒数第 3 脚 | 继电器模块 `DC+` |
| TTL 发送 TX | **PA9** | 左侧排针第 6 脚 `A9` | 目标板 `RX`（3.3V 电平） |
| TTL 接收 RX | **PA10** | 左侧排针第 7 脚 `A10` | 目标板 `TX`（内部上拉） |
| 共地 | `G` / `GND` | 左排倒数第 2 脚、右排顶部两个 `G`、SWD 排针 `GND` | 继电器模块 `DC-`、目标板 `GND` |
| SWD 烧录口（仅刷机用） | `GND / SWCLK / SWDIO / 3V3` | 板端 4 针排针 | debugprobe / ST-Link，刷完可留空 |

> 左侧排针（Type-C 朝上，从上到下共 20 脚）：`B12 B13 B14 B15 A8 A9 A10 A11 A12 A15 B3 B4 B5 B6 B7 B8 B9 5V G 3.3`
> 右排顶部：`G G 3.3 R`——`G` 是地，`3.3` 是 3.3V 输出，`R` 是复位，**不要把 `R` 或 `3.3` 当地线用**。

- **继电器模块**：2 路 5V 光耦隔离继电器模块，**高电平触发**（跳线帽短接 `High–Com`）。
  固件 `firmware/boards/ports/port_stm32f1.c` 中 `relay_active_high` 全部为 `true`，
  上电默认输出低电平（继电器释放）。
- **固件仍保留完整的 8 路继电器定义**：`IN1..IN8 = PB12, PB13, PB14, PB15, PB8, PB9, PB10, PB11`；
  AIT02 只把前两路接到电源与复位，其余引脚悬空即可。
- **TTL 电平为 3.3V**。目标板若是 5V TTL，请确认其 RX 可接受 3.3V 高电平（多数可以），
  必要时加电平转换。**只接 TX / RX / GND 三根线，目标板的 VCC / 3.3V 不要接**，避免两边电源互灌。
- 上游 README 里 STM32F1 写的 "active-low outputs" 是过时描述，**以本仓库代码为准（高电平有效）**。

### 典型用法

| 继电器 | 触点接法 | 作用 |
| --- | --- | --- |
| K1（PB12 → IN1） | 常开触点 `COM1`–`NO1` 串在目标板电源（DC 12V / 5V）回路 | `set 1 on/off` 给目标板上电/断电 |
| K2（PB13 → IN2） | 常开触点 `COM2`–`NO2` 并联在目标板 RESET 按键两端 | `pulse 2 300` 按住复位 300ms 再松开 |

### 接线要点（照做即可）

1. **供电**：继电器模块 `DC+` 取 STM32 左排 `5V`（即 USB 5V）；`DC-` 接 STM32 的 `G`。若板子以后改由外部 12V→5V 降压供电，**不要再把外部 5V 并到 `DC+`**（与 USB 5V 不能并联）。
2. **共地**：三处必须连通——STM32 的 `G`、继电器模块 `DC-`、目标板 TTL 的 `GND`。TTL 没共地是“收不到任何字节”的最常见原因。
3. **TTL 交叉**：`PA9 → 目标板 RX`，`PA10 ← 目标板 TX`；接反不烧，但 `rxbytes` 恒为 0，对调试一下即可。
4. **示例（烽火 HG6145D2 光猫 TTL 焊盘，1→5 脚）**：`1=3.3V` 不接、`2=TX → PA10`、`3=RX → PA9`、`4=GND`、`5=NC`。

### 接完后的检查顺序

| 步骤 | 命令 / 操作 | 期望 |
| --- | --- | --- |
| 1 | 插 USB，设备管理器出现两个“USB 串行设备” | `VID_CAFE&PID_4010`，`MI_00`=控制台、`MI_02`=TTL |
| 2 | 控制台发 `state` | `STATE 0x00` |
| 3 | `set 1 on` → `state` → `set 1 off` → `state` | `OK` / `STATE 0x01` / `OK` / `STATE 0x00`，模块 K1 有“咔哒”声 |
| 4 | `set 2 on` / `set 2 off` | `STATE 0x02` / `STATE 0x00`，K2 有“咔哒”声 |
| 5 | `ttl status` | `baud=115200 tx=PA9 rx=PA10` |
| 6 | 打开 TTL 串口（115200 8N1），给目标板上电或复位 | 收到启动日志；或 `ttl dump 512` 从 4KB 环里读取 |

---

## 快速开始

```text
① 烧录 firmware/prebuilt/usb-relay-stm32f1-v0.2.0.elf（或 .hex / .bin）到蓝板
② 按上方接线图接好继电器模块与目标板 TTL
③ 插 USB → 控制台串口发 state / set 1 on / ttl status
④ 跑 python tools/selftest.py --console COM9 --ttl COM10 做完整自测
```

---

## USB 与串口

| 项目 | 说明 |
| --- | --- |
| VID:PID | `CAFE:4010` |
| 设备形态 | 复合设备（IAD），两个 CDC-ACM 串口 |
| 串口 1（接口 0/1，`MI_00`） | **命令控制台**，枚举为第一个 COM（本机为 `COM9`），上电打印 `HELLO Anatol Pomozov USB Relay version=0.2.0 board=STM32F1 id=...` |
| 串口 2（接口 2/3，`MI_02`） | **原始 TTL 透传口**，枚举为第二个 COM（本机为 `COM10`）：写入即从 PA9 发出，PA10 收到的数据原样从这里出来 |
| 端口对照 | Windows 下两个口都显示为“USB 串行设备”，看设备实例 ID 的 `MI_00`（控制台）/ `MI_02`（TTL），或用 PowerShell 读取 `DEVPKEY_Device_BusReportedDeviceDesc` |
| USB 端点 | 0x81/0x02/0x82（控制台），0x83/0x04/0x84（TTL），中断端点 8B，批量端点 64B |
| TTL 参数 | 默认 115200 8N1，可用 `ttl baud <rate>` 修改 |
| Windows | 系统自带 `usbser.sys`，插上即出现两个串口，无需装驱动 |
| Linux | 安装 `udev/99-usb-relay.rules` 后普通用户可读写 |

USB 虚拟串口的波特率设置不影响固件；TTL 侧速率由 `ttl baud` 决定。

---

## 命令速查（控制台串口）

行协议：一行一条命令（`\r` 或 `\n` 结尾），返回一行或多行文本。

| 命令 | 说明 |
| --- | --- |
| `help` | 列出支持的命令 |
| `state` | 返回 `STATE 0xNN`，bit0 = 继电器 1，bit1 = 继电器 2 … |
| `set <n> <on\|off>` | 设置第 n 路继电器；`set 1 on` 给目标板上电，`set 1 off` 断电 |
| `toggle <n>` | 翻转一路 |
| `pulse <n> [ms]` | 翻转当前状态，`ms` 后恢复（默认 1000） |
| `pulse-on <n> [ms]` / `pulse-off <n> [ms]` | 强制吸合 / 强制释放，`ms` 后恢复原状态 |
| `setmask <mask>` | 一次设置多路，如 `setmask 0x03` |
| `all off` | 全部释放 |
| `id` / `version` / `uptime` | 芯片 UID、固件版本、运行毫秒数 |
| `ttl` / `ttl status` | `TTL baud=.. tx=PA9 rx=PA10 rxbytes=.. txbytes=.. dropped=.. pending=..` |
| `ttl baud [rate]` | 查询或设置 TTL 侧波特率 |
| `ttl send <text>` | 从 PA9 发出 `<text>`，**自动附加 `\r\n`**（返回 `OK sent=<含CRLF的字节数>`） |
| `ttl dump [max]` | 把 PA10 捕获环（4KB）里未读的数据打到控制台，`max` 默认 4096 |
| `ttl clear` | 清空捕获环与计数 |
| `reboot-dfu` | 跳到 STM32 系统存储器 DFU（0x1FFFF000），配合 `dfu-util` 刷机 |

### AI 自动刷机流程示例

```text
set 1 on                 # 目标板上电
pulse 2 300              # 点一下 RESET（按住 300ms）
ttl send uboot           # 向目标板 UART 发命令（自动带 CRLF）
ttl dump 4096            # 读回目标板输出 / 日志
ttl send reset
set 1 off                # 断电
```

### TTL 环回自测

用一根杜邦线把板子左侧排针的 **A9 与 A10** 短接，然后：

```text
ttl status               → TTL baud=115200 tx=PA9 rx=PA10 rxbytes=0 txbytes=0 ...
ttl send hello           → OK sent=7
ttl status               → rxbytes=7 txbytes=7 dropped=0 pending=7
ttl dump 64              → TTL-DUMP-BEGIN / hello / TTL-DUMP-END bytes=7 pending=0
```

测完请拔掉短接线，否则接目标板时 TX 会与自己的 RX 冲突。

> **长日志提示**：板载捕获环只有 4KB，连续输出超过 4KB 时会顶掉最旧的数据（`ttl status` 的 `dropped` 递增）。
> 想抓完整启动日志，请**保持 TTL 串口（`MI_02`）以 115200 打开**，数据会实时透传出来；`ttl dump` 只适合看最近约 4KB 的片段。

---

## 预编译固件（v0.2.0）

已按下方「编译」步骤以 `MinSizeRel` 构建，并完成双串口 / TTL 环回 / 继电器 / 光猫实测：

| 文件 | 大小 | 用途 |
| --- | --- | --- |
| `firmware/prebuilt/usb-relay-stm32f1-v0.2.0.bin` | 24,272 B | OpenOCD / DFU / 通用烧录（0x08000000） |
| `firmware/prebuilt/usb-relay-stm32f1-v0.2.0.hex` | 68,342 B | ST-Link / J-Link / 串口 ISP |
| `firmware/prebuilt/usb-relay-stm32f1-v0.2.0.elf` | 333,068 B | OpenOCD `program`（带符号） |

SHA-256 见 `firmware/prebuilt/SHA256SUMS.txt`；GitHub Release `v0.2.0` 附件同步提供。

---

## 编译

依赖：`arm-none-eabi-gcc`（实测 14.2.1）、CMake ≥ 3.20、Ninja、bash + curl + tar。

```bash
# 1) 下载 TinyUSB 0.18.0、ST 的 cmsis_device_f1 / stm32f1xx_hal_driver，并打补丁
bash scripts/fetch-tinyusb.sh

# 2) 配置 + 编译（MinSizeRel 很关键：体积约 24KB）
cmake -S firmware -B build -G Ninja \
  -DBOARD_FAMILY=STM32F1 -DRTOS=noos -DCMAKE_BUILD_TYPE=MinSizeRel \
  -DCMAKE_TOOLCHAIN_FILE=$PWD/tinyusb/examples/build_system/cmake/toolchain/arm_gcc.cmake
cmake --build build

# 产物：build/usb-relay.bin / .elf / .hex
```

> 说明：TinyUSB 自带的 stm32f103_bluepill 链接脚本为 64KB Flash / 20KB RAM；本仓库实测板为
> **STM32F103C8T6**（OpenOCD 报告 128 KiB Flash），预编译固件 text+data 约 24.1KB、data+bss 约 8.8KB，
> **C6T6（32KB / 10KB）同样放得下**，已按 64KB/20KB 链接但远未用满。
> `third_party/CMSIS_5` 是 ARM CMSIS Core 头文件（Apache-2.0），随仓库提供以免下载大包。

### 烧录

```bash
# ST-Link（CMake 自带 target）
cmake --build build --target usb-relay-stlink

# 或者 CMSIS-DAP / DAPLink + OpenOCD（实测：RP2040-Zero 刷 debugprobe v2.3.1 作 CMSIS-DAP）
openocd -f interface/cmsis-dap.cfg -c "transport select swd; adapter speed 1000" \
        -f target/stm32f1x.cfg -c "program firmware/prebuilt/usb-relay-stm32f1-v0.2.0.elf verify reset exit"
```

SWD 接线：蓝板 4 针排针 `GND / SWCLK / SWDIO / 3V3` 对应探针的 `GND / SWCLK / SWDIO`（`3V3` 可不接），`BOOT0=0`、`BOOT1=0`。

DFU：在控制台执行 `reboot-dfu` 后设备进入 STM32 ROM DFU（`0483:df11`），
`dfu-util -a 0 -s 0x08000000:leave -D build/usb-relay.bin`。

烧录后插 USB 即枚举出两个串口，无需驱动。

---

## 自测脚本

```bash
python tools/selftest.py --console COM9 --ttl COM10            # 控制台 + TTL 桥
python tools/selftest.py --console COM9 --ttl COM10 --loopback # 先短接 A9–A10，再验证环回
```

脚本会检查 HELLO、help、继电器 set/toggle/pulse/setmask/all 与 `STATE` 一致性、
TTL 计数、`ttl send` 的 CRLF 长度、`ttl dump/clear`，带 `--loopback` 时额外断言环回数据。

---

## 实测记录

**2026-12-29 · STM32F103C8T6（USB-C 蓝板）+ 2 路 5V 光耦继电器模块（High–Com）+ 烽火 HG6145D2 光猫**

- 继电器：`set 1 on/off`、`set 2 on/off` 回读 `STATE 0x01 / 0x02 / 0x00` 与命令一致；`pulse 1 1500`、`pulse 2 1500` 均按时自动释放。
- 时序组合：`all off` 等 5 秒 → `set 1 on` + `set 2 on`（`STATE 0x03`）→ TTL 串口连续监听 18 秒，抓到光猫**完整启动日志 41,500 字节**（920 行，可打印率 99.8%）。
- 日志节选：`BTRM V3.0` → `DDR3` / `Dram Timing 11-11-11` → `CFE version 1.0.38-163.243 for BCM96878` → `Linux version 4.1.52` → `bcm963xx-pcie` / `Wifi Forwarding Driver is initialized!`
- 顺带读出的光猫硬件：Broadcom **BCM68782_A1**，ARM Cortex-A7 双核 @1.2 GHz，**512 MB DDR3**，**256 MB SLC NAND**（Spansion S34ML02G1，nvram 1M + rootfsA 79M + rootfsB 79M + data 96M）。
- 4KB 捕获环在 41KB 连续流下 `dropped=37401`，实时串口数据完整——长日志请走 TTL 串口而非 `ttl dump`。

---

## 调试记录：IN 端点一挂数据主机就复位

**现象**：固件烧录后枚举正常、EP0 控制传输正常、两个串口都能打开，但控制台只要
一有数据要经 IN 端点（0x82 / 0x84）发出，主机侧就会在几十毫秒后复位 USB 端口并
循环重枚举，应用层表现为 `WriteFile`/`SetCommState` 立即失败（Win32 995 / 31）。

**定位**：SWD 转储 PMA 与 BTABLE 发现，IN 端点的 COUNT_TX 半字里低位是正确长度
（如 64），但高 6 位残留了非零随机值（如 `0xCC40`）。TinyUSB 0.18 的
`btable_set_count()` 用「读-改-写」只更新低 10 位，以为高位是保留位；而 STM32F1
FSDEV 的 SIE 按整个半字解释发送长度，于是实际发出了超长包，主机判定 babble 并复位。
EP0 的 TX 表项上电时恰好为 0，所以枚举与描述符读取全程正常，极具迷惑性。

**修复**：`patches/tinyusb-0.18.0-fsdev-btable-count.patch` 把该函数改为整字写入
`(uint16_t)(byte_count & 0x3FFu)`（`scripts/fetch-tinyusb.sh` 会自动打上）。
修复后控制台打开即收到完整 HELLO，反复开关与写命令均不再复位。

另一个一并修掉的问题：TTL 的 bulk OUT 端点原为 `0x03`，与中断端点 `0x83` 同号冲突
（STM32F103 同号 IN/OUT 必须同类型），已改为 `0x04`（`0x83` 通知 + `0x04` OUT + `0x84` IN）。

---

## 目录结构

```text
firmware/            固件源码（STM32F1 端口 + USB 描述符 + TTL 桥）
  src/main.c         初始化与主循环（tud_task / console / relay / ttl）
  src/relay.c        8 路继电器状态机 + pulse 调度
  src/command.c      控制台命令解析
  src/ttl.c          TTL 桥：USART1 + 4KB 捕获环 + 透传
  src/usb_descriptors.c  双 CDC 描述符（VID:CAFE PID:4010）
  boards/ports/port_stm32f1.c  引脚、极性、UID、DFU 地址
  prebuilt/          v0.2.0 预编译固件（bin / hex / elf + SHA256SUMS）
patches/             TinyUSB 补丁（FSDEV COUNT 修复）
scripts/             依赖下载脚本
third_party/CMSIS_5  CMSIS Core 头文件（Apache-2.0）
tools/               selftest.py 串口自测脚本
udev/                Linux 访问规则
docs/                操作手册（manual.md 源文件 / index.html 网页版 / img 配图）
assets/              硬件照片 + 接线图（wiring-stm32f103.svg / .png）
```

## 致谢

- 上游固件：[anatol/usb-relay](https://github.com/anatol/usb-relay)（继电器命令协议与主体架构）
- USB 协议栈：[TinyUSB](https://github.com/hathach/tinyusb) 0.18.0（MIT）
- ARM CMSIS_5 Core 头文件（Apache-2.0）

## 许可证

本仓库中 AIT02 新增的固件代码、补丁、脚本与文档以 [MIT License](LICENSE) 发布。
第三方组件保留各自许可：TinyUSB（MIT）、ARM CMSIS_5 Core（Apache-2.0）；继电器固件基线取自 [anatol/usb-relay](https://github.com/anatol/usb-relay)（原作者未声明许可证，此处按其公开源码使用并注明出处）。
