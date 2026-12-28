# AIT02 · AI 专用 TTL 全自动刷机适配器（STM32F103）

<p align="center">
  <img src="assets/board-stm32f103.jpg" alt="AIT02 硬件：STM32F103C6T6 蓝板" width="520">
</p>

**AIT02** 是一块基于 **STM32F103C6T6 蓝板** 的 USB 适配器：一条 USB 线同时提供
**命令控制台** 和 **原始 TTL 透传口** 两个虚拟串口，外加两路继电器分别控制
**目标板电源** 与 **复位按键**。AI / 脚本可以通过串口全自动完成目标板的上下电、
硬复位、UART 刷机与日志抓取，不需要人手动按电源键或 RESET 键。

固件基于 [anatol/usb-relay](https://github.com/anatol/usb-relay) 改造：由原来的单 CDC
继电器控制台扩展为 **双 CDC（控制台 + TTL 桥）+ 双路继电器**，并修复了 STM32F1
FSDEV IN 端点发包即触发主机复位的问题（见下文「调试记录」）。

---

## 硬件与接线

### 引脚定义

| 功能 | STM32 引脚 | 排针位置（元件面朝上、Type-C 朝上） | 说明 |
| --- | --- | --- | --- |
| 继电器 1 · 目标板电源 | **PB12** | 左侧排针第 1 脚 `B12` | 高电平吸合 |
| 继电器 2 · 目标板复位 | **PB13** | 左侧排针第 2 脚 `B13` | 高电平吸合 |
| TTL 发送 TX | **PA9** | 左侧排针第 6 脚 `A9` | → 目标板 RX |
| TTL 接收 RX | **PA10** | 左侧排针第 7 脚 `A10` | ← 目标板 TX |
| 共地 | `G` / `G` | 左排靠下 / 右排顶部 | 与目标板、继电器模块共地 |
| 5V 供电 | `5V` | 左排倒数第 3 脚 | 给 5V 继电器模块供电 |

> 左侧排针从上到下：`B12 B13 B14 B15 A8 A9 A10 A11 A12 A15 B3 B4 B5 B6 B7 B8 B9 5V G 3.3`

- **继电器模块**：5V 光耦隔离继电器模块，**高电平触发**（跳线帽 S1 / S2 短接 `High–Com`）。
  固件 `firmware/boards/ports/port_stm32f1.c` 中 `relay_active_high` 全部为 `true`，
  上电默认输出低电平（继电器释放）。
- **固件仍保留完整的 8 路继电器定义**：`IN1..IN8 = PB12, PB13, PB14, PB15, PB8, PB9, PB10, PB11`；
  AIT02 只把前两路接到电源与复位，其余引脚悬空即可。
- **TTL 电平为 3.3V**。目标板若是 5V TTL，请确认其 RX 可接受 3.3V 高电平（多数可以），
  必要时加电平转换。
- 上游 README 里 STM32F1 写的 "active-low outputs" 是过时描述，**以本仓库代码为准（高电平有效）**。

### 典型用法

| 继电器 | 触点接法 | 作用 |
| --- | --- | --- |
| K1（PB12） | 常开触点串在目标板电源（DC 12V / 5V）回路 | `set 1 on/off` 给目标板上电/断电 |
| K2（PB13） | 常开触点并在目标板 RESET 按键两端 | `pulse 2 300` 按住复位 300ms 再松开 |

---

## USB 与串口

| 项目 | 说明 |
| --- | --- |
| VID:PID | `CAFE:4010` |
| 设备形态 | 复合设备（IAD），两个 CDC-ACM 串口 |
| 串口 1（接口 0/1） | **命令控制台**，枚举为第一个 COM（本机为 `COM9`），上电打印 `HELLO ... board=STM32F1 id=...` |
| 串口 2（接口 2/3） | **原始 TTL 透传口**，枚举为第二个 COM（本机为 `COM10`）：写入即从 PA9 发出，PA10 收到的数据原样从这里出来 |
| USB 端点 | 0x81/0x02/0x82（控制台），0x83/0x04/0x84（TTL），中断端点 8B，批量端点 64B |
| TTL 参数 | 默认 115200 8N1，可用 `ttl baud <rate>` 修改 |
| Windows | 系统自带 `usbser.sys`，插上即出现两个 "USB 串行设备" |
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
| `pulse <n> [ms]` | 翻转当前状态，`ms` 后恢复（默认 300） |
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

---

## 预编译固件（v0.2.0）

已按下方「编译」步骤以 `MinSizeRel` 构建，并完成双串口 / TTL 环回 / 继电器自测（含 IN 端点复位修复）：

| 文件 | 大小 | 用途 |
| --- | --- | --- |
| `firmware/prebuilt/usb-relay-stm32f1-v0.2.0.bin` | 24,272 B | OpenOCD / DFU / 通用烧录 |
| `firmware/prebuilt/usb-relay-stm32f1-v0.2.0.hex` | 68,342 B | ST-Link / J-Link / 串口 ISP |
| `firmware/prebuilt/usb-relay-stm32f1-v0.2.0.elf` | 333,068 B | OpenOCD `program`（带符号） |

SHA-256 见 `firmware/prebuilt/SHA256SUMS.txt`；GitHub Release `v0.2.0` 附件同步提供。

## 编译

依赖：`arm-none-eabi-gcc`（实测 14.2.1）、CMake ≥ 3.20、Ninja、bash + curl + tar。

```bash
# 1) 下载 TinyUSB 0.18.0、ST 的 cmsis_device_f1 / stm32f1xx_hal_driver，并打补丁
bash scripts/fetch-tinyusb.sh

# 2) 配置 + 编译（MinSizeRel 很关键：体积约 24KB，能放进 C6T6 的 32KB Flash）
cmake -S firmware -B build -G Ninja \
  -DBOARD_FAMILY=STM32F1 -DRTOS=noos -DCMAKE_BUILD_TYPE=MinSizeRel \
  -DCMAKE_TOOLCHAIN_FILE=$PWD/tinyusb/examples/build_system/cmake/toolchain/arm_gcc.cmake
cmake --build build

# 产物：build/usb-relay.bin / .elf / .hex
```

> 说明：TinyUSB 自带的 stm32f103_bluepill 链接脚本按 STM32F103C8 的 64KB Flash / 20KB RAM
> 配置，烧录到 C6T6（32KB / 10KB）前请确认 `arm-none-eabi-size build/usb-relay.elf`
> 的 text+data ≤ 32768、data+bss ≤ 10240。当前固件约 24.1KB / 8.8KB。
> `third_party/CMSIS_5` 是 ARM CMSIS Core 头文件（Apache-2.0），随仓库提供以免下载大包。

### 烧录

```bash
# ST-Link（CMake 自带 target）
cmake --build build --target usb-relay-stlink

# 或者 CMSIS-DAP / DAPLink + OpenOCD
openocd -f interface/cmsis-dap.cfg -c "transport select swd; adapter speed 1000" \
        -f target/stm32f1x.cfg -c "program build/usb-relay.elf verify reset exit"
```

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
修复后 COM9 打开即收到完整 HELLO，反复开关与写命令均不再复位。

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
patches/             TinyUSB 补丁（FSDEV COUNT 修复）
scripts/             依赖下载脚本
third_party/CMSIS_5  CMSIS Core 头文件（Apache-2.0）
tools/               selftest.py 串口自测脚本
udev/                Linux 访问规则
assets/              硬件照片
```

## 致谢

- 上游固件：[anatol/usb-relay](https://github.com/anatol/usb-relay)（继电器命令协议与主体架构）
- USB 协议栈：[TinyUSB](https://github.com/hathach/tinyusb) 0.18.0（MIT）
- ARM CMSIS_5 Core 头文件（Apache-2.0）
