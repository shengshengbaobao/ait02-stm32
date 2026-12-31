# AIT02 操作手册（小白版）

> 用 **MobaXterm Personal** 连接和操作 **AIT02**：一块 USB 双串口 + 双路继电器的 TTL 全自动刷机适配器。
>
> 读完你会：接好线 → 连上设备 → 用几条命令控制目标板的**电源**、**复位**，并通过 **TTL 串口**和目标板对话。

---

## 0. 五分钟快速上手（先看这个）

只要记住 **4 件事**，AIT02 就会用了：

1. **一条 USB 线 → 两个串口**：一个叫「控制台」（发命令用），一个叫「TTL 透传口」（和目标板聊天用）。
2. **两路继电器**：**1 号 = 目标板电源**，**2 号 = 目标板复位键**。`set 1 on` 上电，`pulse 2 300` 按一下复位。
3. **一条命令一行**：在控制台里输入命令，按回车，设备回一行结果（`OK` / `STATE 0x01` / `ERR ...`）。
4. **两种连接方式**：
   - AIT02 插在**自己的 Windows 电脑**上 → 用 MobaXterm 的 **Serial（串口）** 会话；
   - AIT02 插在**Linux 主机 / 树莓派 / 服务器**上 → 用 MobaXterm 的 **SSH** 会话登录主机，再操作 `/dev/ttyACM0`。

> 💡 **提示**：第一次用，先只插 USB 线、**不接目标板和继电器负载**，跟着第 4、5 章把命令敲通，再去接线（第 2 章）。

> 🚨 **危险**：**12V 绝对不能接到板子的 5V、3.3V 或任何信号脚上**。继电器模块的 `DC+` 只能接板子的 `5V`。接线前先断开所有电源。

---

## 1. 认识 AIT02

### 1.1 它是什么

AIT02 是一块 **STM32F103 蓝板**（C6T6 / C8T6 都可以，固件只有约 24 KB，两种 Flash 都放得下），插上电脑后是一个「复合 USB 设备」，帮你做三件事：

- 用**继电器 1** 给目标板**上电 / 断电**；
- 用**继电器 2** 代替手指**按目标板的 RESET 键**；
- 用 **TTL 串口（USART1）** 给目标板发命令、收日志。

这样 AI 或脚本就能自己完成「上电 → 复位 → 发命令 → 读回显 → 断电」的全自动刷机流程。

![AIT02 板卡照片（元件面朝上、Type-C 朝上）](img/board.jpg)

> 📦 **资料与固件**：源码、接线图、预编译固件都在 GitHub 仓库 [shengshengbaobao/ait02-stm32](https://github.com/shengshengbaobao/ait02-stm32)，
> 免编译刷机用的固件在 [Releases v0.2.0](https://github.com/shengshengbaobao/ait02-stm32/releases/tag/v0.2.0)（也存放在仓库的 `firmware/prebuilt/` 目录里）。

### 1.2 两个串口（最重要）

| 串口 | USB 接口名 | Windows 里 | Linux 里 | 用来干什么 |
| --- | --- | --- | --- | --- |
| **控制台** | Relay Console | 第一个 COM 口（本机是 `COM9`） | 通常是 `/dev/ttyACM0` | 敲 `set`、`pulse`、`ttl` 等命令 |
| **TTL 透传口** | TTL UART0 Bridge | 第二个 COM 口（本机是 `COM10`） | 通常是 `/dev/ttyACM1` | 原样收发：写进去什么，PA9 就发什么；PA10 收到什么，这里就出来什么 |

> ⚠️ **注意**：每台电脑分到的 COM 号不一样（可能是 COM3、COM7、COM12……），**不要死记 COM9**。插上后在「设备管理器」里看实际编号，或者用第 5 章的 `version` 命令确认哪个是控制台。
>
> 🔍 **分不清哪个是控制台？** 在设备管理器里右键那个串口 → **属性 → 详细信息**，把「属性」下拉框选成 **设备实例路径**（或「总线报告的设备描述」）：实例路径里带 **`MI_00`** 的是**控制台**，带 **`MI_02`** 的是 **TTL 透传口**。

### 1.3 两路继电器和引脚

| 继电器 | 板子引脚 | 丝印 | 作用 | 典型命令 |
| --- | --- | --- | --- | --- |
| 1 号（K1） | **PB12** | 左排第 1 脚 `B12` | 目标板电源 | `set 1 on` / `set 1 off` |
| 2 号（K2） | **PB13** | 左排第 2 脚 `B13` | 目标板复位键 | `pulse 2 300` |

TTL 串口引脚：

| 功能 | 板子引脚 | 丝印 | 接到目标板 |
| --- | --- | --- | --- |
| TTL 发送 TX | **PA9** | 左排第 6 脚 `A9` | 目标板的 **RX** |
| TTL 接收 RX | **PA10** | 左排第 7 脚 `A10` | 目标板的 **TX** |

板子**左侧排针**从上到下（元件面朝上、Type-C 朝上）：

```text
B12  B13  B14  B15  A8  A9  A10  A11  A12  A15  B3  B4  B5  B6  B7  B8  B9  5V  G  3.3
 ↑1   ↑2                 ↑6  ↑7
电源 复位               TX  RX
```

- 固件里一共保留了 8 路继电器（PB12、PB13、PB14、PB15、PB8、PB9、PB10、PB11），**AIT02 只把前两路接到电源和复位**，其余 3~8 号悬空不用。
- 继电器是 **高电平吸合**（`on` = 引脚输出约 3.3V），所以继电器模块的跳线帽要插在 **High–Com**。
- TTL 电平是 **3.3V**，默认波特率 **115200、8N1**。

---

## 2. 硬件接线（照着插就行）

![AIT02 接线图：STM32F103 + 5V 光耦继电器模块 + 目标板 TTL](img/wiring-stm32f103.png)

> 接线图把两个 `G` 画在板子左右两侧只是为了走线清楚；**实物上所有 `G` / `GND` 引脚内部相通，任选一个即可**。

> 🚨 **危险**：接线前先把 USB、12V 电源全部断开。接完检查一遍再上电。

### 2.1 继电器模块（控制侧，弱电）

用 5V 光耦隔离继电器模块（常见是两路 SRD-05VDC-SL-C）：

| 继电器模块 | 接到 AIT02 |
| --- | --- |
| `DC+` | 左排 `5V` |
| `DC-` | 左排 `G`（地） |
| `IN1`（第 1 路） | 左排 `B12`（PB12） |
| `IN2`（第 2 路） | 左排 `B13`（PB13） |
| 跳线帽 S1、S2 | 都插到 **High–Com**（高电平触发） |

> ⚠️ **注意**：`DC+` 只能接 **5V**。继电器线圈是 5V 的，接 12V 会立刻烧坏模块。

### 2.2 继电器模块（负载侧，接目标板）

**1 号继电器 K1 —— 控制目标板供电（以 12V 供电的设备为例）：**

| 导线 | 从 | 到 |
| --- | --- | --- |
| 红 | 12V 电源 `+` | 继电器 `COM1` |
| 红 | 继电器 `NO1` | 目标板电源输入 `+` |
| 黑 | 目标板电源输入 `−` | 12V 电源 `−`（**不经过继电器**） |

`NC1` 空着不接。

**2 号继电器 K2 —— 代替复位按键：**

| 导线 | 从 | 到 |
| --- | --- | --- |
| 绿 | 目标板 RESET 按键的一只脚 | 继电器 `COM2` |
| 绿 | 目标板 RESET 按键的另一只脚 | 继电器 `NO2` |

`NC2` 空着不接。

> 🚨 **危险**：12V 电源的负极**不要**和 AIT02 的 `G` 连在一起——光耦两侧要保持隔离。目标板供电电压、电流不要超过继电器触点额定值（一般 30VDC / 10A，建议留一半余量）；电机、电磁阀等感性负载要加续流二极管。

### 2.3 TTL 串口（和目标板通信）

| AIT02 | 目标板 |
| --- | --- |
| `A9`（PA9，TX） | **RX** |
| `A10`（PA10，RX） | **TX** |
| `G`（地） | **GND** |

> ⚠️ **注意**：
> - TX 和 RX 要**交叉接**（发的接收的），两边都要**共地**，否则收不到数据。
> - AIT02 的 TTL 是 **3.3V 电平**。目标板如果是 5V TTL，先确认它的 RX 能接受 3.3V 高电平（多数芯片可以），不确定就加电平转换。
> - 如果目标板只有一个 3 针调试口（G / TX / RX），直接对应接 `G`、`A9`、`A10` 即可。

### 2.4 接完检查清单

- [ ] 继电器模块 `DC+` → `5V`、`DC-` → `G`、`IN1` → `B12`、`IN2` → `B13`
- [ ] 模块跳线帽在 **High–Com**
- [ ] 12V 只进了继电器 `COM1 / NO1`，没有碰到板子任何引脚
- [ ] 12V 负极没有和板子 `G` 相连
- [ ] TTL：`A9` → 目标板 RX，`A10` → 目标板 TX，`G` → 目标板 GND
- [ ] 杜邦线没有插歪、没有碰到相邻引脚

---

## 3. 准备工作：安装 MobaXterm Personal

1. 打开官网下载页：<https://mobaxterm.mobatek.net/download.html>
2. 找到 **Home Edition**（免费个人版），点 **Download now**。
3. 选 **Installer edition**（安装版）或 **Portable edition**（绿色免安装版，解压即用），下载后安装/解压。
4. 双击打开 MobaXterm，主界面左上角有一个 **Session** 按钮，左边栏是已保存的会话列表。

> 💡 **提示**：
> - MobaXterm 界面是英文的，本手册会写出按钮的英文原名，照着找就行。
> - 字体太小：菜单 **Settings → Configuration → Terminal**，把字号调大后点 OK。
> - 在终端里：**右键 = 粘贴**，选中文字 = 复制（默认如此）。

---

## 4. 连接 AIT02（按你的情况二选一）

### 情况 A：AIT02 直接插在这台 Windows 电脑上（Serial 串口方式）

**第 1 步：插上 USB 线**

用**能传数据**的 USB 线（不是纯充电线）把 AIT02 插到电脑。板子上的电源灯会亮。

**第 2 步：找到 COM 口号**

右键「开始」→ **设备管理器** → 展开 **端口 (COM 和 LPT)**。会看到两个新串口，名字类似：

```text
USB 串行设备 (COM9)        ← 控制台（也可能是 "Relay Console (COM9)"）
USB 串行设备 (COM10)       ← TTL 透传口（也可能是 "TTL UART0 Bridge (COM10)"）
```

记下这两个 COM 号。**编号小的通常是控制台**，但最终以第 5 章敲 `version` 能返回结果的那个为准。

> 💡 **提示**：如果设备管理器里没有「端口」分类，或者出现带黄色感叹号的「未知设备」，先拔掉 USB 重插、换一个 USB 口；Windows 10/11 自带驱动，一般不需要手动装。也可以右键「未知设备」→ 卸载设备，再拔插一次。

**第 3 步：在 MobaXterm 里新建串口会话**

1. 点左上角 **Session** → 弹出 **Session settings** 窗口。
2. 在左边图标栏选 **Serial**。
3. 填写：
   - **Serial port**：选控制台那个 COM 口（例如 `COM9`）
   - **Speed (bps)**：`115200`
   - 其余保持默认（Data bits `8`、Stop bits `1`、Parity `None`、Flow control `None`，在 Advanced Serial settings 里可以看到）
4. 点 **OK**，会打开一个黑底终端窗口，标题类似 `Serial (COM9)`。

**第 4 步：验证**

在窗口里点一下，敲 `version`，按回车。看到类似下面这行就成功了：

```text
VERSION usb-relay 0.2.0
```

> 💡 **提示**：串口终端里**你敲的字默认不会显示在屏幕上**（AIT02 不回显），这是正常的，直接敲完按回车看返回就行。想让敲的字显示出来：在终端里**右键 → Change terminal settings…**，把 **Local echo** 改成 `Force on`。
>
> 如果敲 `version` 没反应，说明你打开的是 TTL 透传口：关掉这个窗口，重新 Session → Serial，换另一个 COM 口。

### 情况 B：AIT02 插在 Linux 主机上，用 SSH 远程操作

适用场景：AIT02 插在树莓派 / 软路由 / 一台 Linux 服务器上（离目标板很近），你在自己的 Windows 电脑上用 MobaXterm **SSH 登录**过去操作。

**前提**：Linux 主机已经开机联网；你知道它的 **IP 地址**、**用户名**、**密码**；SSH 端口默认 22。

**第 1 步：在 MobaXterm 里新建 SSH 会话**

1. 点左上角 **Session** → **Session settings** 窗口。
2. 左边选 **SSH**。
3. 填写：
   - **Remote host**：Linux 主机的 IP，例如 `192.168.1.50`
   - 勾选 **Specify username**，填用户名，例如 `pi` 或 `root`
   - **Port**：`22`
4. 点 **OK**。第一次连接会弹一个确认框（SSH 主机密钥），点 **Accept**。
5. 提示 `password:` 时输入密码再回车。**输密码时屏幕上什么都不显示，这是正常的**，照常输完回车即可。

登录后你会看到类似 `pi@raspberrypi:~ $` 的命令提示符，这里敲的是 Linux 命令。

**第 2 步：确认系统认到了 AIT02**

在 SSH 窗口里执行：

```bash
ls -l /dev/ttyACM*
```

正常会看到两个设备：

```text
crw-rw---- 1 root dialout 166, 0 Dec 30 22:00 /dev/ttyACM0
crw-rw---- 1 root dialout 166, 1 Dec 30 22:00 /dev/ttyACM1
```

也可以用更稳妥的固定名字（不受插拔顺序影响）：

```bash
ls -l /dev/serial/by-id/
```

里面会有两个带 `usb-relay` 和 `Anatol_Pomozov_USB_Relay` 的链接。**一般 `ttyACM0` 是控制台，`ttyACM1` 是 TTL 透传口**；拿不准就用后面的 `version` 命令试。

**第 3 步：解决权限问题（只做一次）**

如果后面打开串口提示 `Permission denied`，把当前用户加入 `dialout` 组：

```bash
sudo usermod -aG dialout $USER
```

执行后**断开 SSH 重新登录**才生效。或者临时用 `sudo` 运行下面的命令。也可以安装仓库里的 udev 规则（插上即可免 sudo 读写；在仓库根目录执行，主机上没有仓库就跳过这一步，只用上面的 `dialout` 组即可）：

```bash
sudo cp udev/99-usb-relay.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules
sudo udevadm trigger
```

装完把 AIT02 拔插一次。

**第 4 步：打开控制台串口**

Linux 下用 `picocom` 这个串口小工具（没有就先装：`sudo apt install picocom`）：

```bash
picocom -b 115200 /dev/ttyACM0
```

看到 `Terminal ready` 后，敲 `version` 回车，返回 `VERSION usb-relay 0.2.0` 就对了。

| 操作 | 怎么做 |
| --- | --- |
| 输入命令 | 直接敲，回车 |
| 删除打错的字 | 退格键 |
| 退出 picocom | 先按 `Ctrl+A`，松开，再按 `Ctrl+X` |
| 粘贴命令 | 在 MobaXterm 里右键，或 `Shift+Insert` |

> 💡 **提示**：
> - 如果敲 `version` 没反应，按 `Ctrl+A` 再 `Ctrl+X` 退出，换 `/dev/ttyACM1` 再试（`picocom -b 115200 /dev/ttyACM1`）。
> - 习惯用 `screen` 也行：`screen /dev/ttyACM0 115200`，退出是 `Ctrl+A` 再按 `K`（或 `\`）。
> - 控制台口和 TTL 透传口可以**同时打开**：在 MobaXterm 里右键 SSH 标签页 → **Duplicate tab**，一个窗口开 `ttyACM0`，另一个开 `ttyACM1`。

**第 5 步（可选）：用 MobaXterm 传文件**

SSH 登录后，MobaXterm 左侧会自动出现文件列表（SFTP），直接把 Windows 上的脚本/固件拖进去即可，或从 Linux 主机拖出来下载。

> ⚠️ **注意**：同一个串口**同一时刻只能被一个程序打开**。如果 picocom 没退出又开了第二个，会提示 `Resource temporarily unavailable` / `Device or resource busy`。先退出旧的（`Ctrl+A` 然后 `Ctrl+X`）。

---

## 5. 第一次对话：逐条照着敲

以下命令都在**控制台**窗口里敲（情况 A 的 Serial 窗口，或情况 B 的 `picocom ... ttyACM0` 窗口）。**一行一条，回车结束**。

### 5.1 先认识设备

| 你输入 | 设备返回（示例） | 说明 |
| --- | --- | --- |
| `help` | `OK help id version uptime state set toggle pulse pulse-on pulse-off setmask all ttl reboot-dfu` | 列出所有命令 |
| `version` | `VERSION usb-relay 0.2.0` | 固件版本（数字以实际为准） |
| `uptime` | `UPTIME 12345` | 开机多少毫秒 |
| `state` | `STATE 0x00` | 两路继电器状态：bit0=1 号，bit1=2 号 |
| `id` | `ID 045101780587252555FFC660` | 芯片唯一 ID（个别兼容芯片会全是 0，不影响使用） |

> 💡 **提示**：刚插上 USB 后第一次打开控制台，有时会先看到一行 `HELLO Anatol Pomozov USB Relay version=... board=STM32F1 id=...`，这是板子开机问候，看到就说明通了。没看到也没关系，敲 `version` 一样能验证。

### 5.2 玩一下继电器（先不接负载，听声音就行）

| 你输入 | 返回 | 说明 |
| --- | --- | --- |
| `set 1 on` | `OK` | 1 号吸合（目标板上电）。再敲 `state` 应返回 `STATE 0x01` |
| `set 1 off` | `OK` | 1 号释放（目标板断电）。`state` 回到 `STATE 0x00` |
| `set 2 on` | `OK` | 2 号吸合（一直按住复位键）。`state` 返回 `STATE 0x02` |
| `set 2 off` | `OK` | 2 号释放（松开复位键） |
| `pulse 2 300` | `OK` | **按一下复位键**：吸合 300 毫秒后自动松开。约 0.3 秒后 `state` 恢复原值 |
| `pulse 1 500` | `OK` | 1 号翻转 500 毫秒后恢复（比如原来 off：吸合 0.5 秒再释放） |
| `toggle 1` | `OK` | 翻转 1 号当前状态（开变关、关变开） |
| `setmask 0x03` | `OK` | 一次设置两路：`0x03` = 两路都 on，`0x00` = 都 off |
| `all off` | `OK` | 两路全部释放 |

> ⚠️ **注意**：
> - `pulse 2` 不给时间时默认是 **1000 毫秒**。想“点一下复位”建议写清楚 `pulse 2 300`。
> - **不要用 `toggle 2` 来按复位**——它会让复位键一直按住不放。按一下请用 `pulse 2 300`。
> - 继电器吸合时能听到轻微的“嗒”声，模块上对应的通道指示灯会亮。

### 5.3 试一下 TTL 串口

| 你输入 | 返回（示例） | 说明 |
| --- | --- | --- |
| `ttl status` | `TTL baud=115200 tx=PA9 rx=PA10 rxbytes=0 txbytes=0 dropped=0 pending=0` | 看当前波特率、引脚和收发计数 |
| `ttl baud` | `TTL baud=115200` | 只查波特率 |
| `ttl baud 9600` | `OK` | 改成 9600（目标板也得是 9600）；`ttl baud 115200` 改回来 |
| `ttl send hello` | `OK sent=7` | 从 PA9 发出 `hello` + 回车换行（5+2=7 字节，**自动带 CRLF**） |
| `ttl dump 64` | `TTL-DUMP-BEGIN` / 收到的内容 / 空行 / `TTL-DUMP-END bytes=7 pending=0` | 把 PA10 收到的内容打出来（最多 64 字节） |
| `ttl clear` | `OK` | 清空接收缓存和计数 |

> 💡 **提示**：刚上手时 `ttl send hello` 之后 `ttl dump 64` 里**什么都没有是正常的**——因为 PA10 还没收到任何东西。想立刻看到效果，请做第 6.3 节的「A9–A10 环回自测」，或者把 AIT02 接到目标板上。

### 5.4 敲错了会怎样

完全不用担心，敲错不会损坏设备：

| 你输入 | 返回 | 说明 |
| --- | --- | --- |
| `bogus` | `ERR unknown-command` | 没有这个命令（拼写错了？注意用英文半角） |
| `set 1` | `error: set command syntax is "set <relay> <on\|off>"` | 参数不齐，照着格式写 |
| `set 9 on` | `ERR invalid-relay` | 通道号不对，AIT02 用 1 和 2 |
| `ttl send` | `error: ttl send command syntax is "ttl send <text>"` | 后面要跟内容 |
| `ttl baud 123` | `ERR invalid-baud` | 波特率不支持 |

---

## 6. 典型任务

### 6.1 全自动刷机：手动走一遍

把 AIT02 和目标板按第 2 章接好后，在控制台里依次敲（`#` 后面是解释，不用敲）：

```text
set 1 on          # ① 给目标板上电
pulse 2 300       # ② 按一下复位（有的板子需要在启动瞬间敲中断键，看下一步）
ttl clear         # ③ 清空接收缓存，保证接下来读到的都是新日志
ttl send uboot    # ④ 给目标板发一行命令（自动带 CRLF）
ttl dump 4096     # ⑤ 把目标板吐出来的日志读回来
ttl send reset
set 1 off         # ⑥ 断电
```

> 💡 **提示**：`ttl send` 发的具体内容取决于目标板（比如 U-Boot / 光猫 / 路由器 / 单片机 bootloader 的提示符），上面只是示例。`ttl dump` 最多一次读 4096 字节（内部捕获缓存一共 4KB，满了会覆盖最旧的，`dropped` 会计数）。

### 6.2 用 Python 脚本自动化（AI 也能直接调用）

在 **Linux 主机**上（情况 B），Python 脚本最方便；Windows 上装了 Python 也一样能用（把串口名换成 `COM9`）。

安装 pyserial：

```bash
sudo apt install python3-serial     # 或者 pip install pyserial
```

保存为 `ait02_demo.py`：

```python
#!/usr/bin/env python3
"""AIT02 自动刷机最小示例：上电 -> 复位 -> 发命令 -> 读日志 -> 断电。"""
import time
import serial

# 控制台串口：Windows 写 "COM9"，Linux 写 "/dev/ttyACM0"
CON = serial.Serial("COM9", 115200, timeout=0.2)
time.sleep(0.2)
CON.reset_input_buffer()


def cmd(text, wait=0.2):
    """发一行命令，返回设备回显（字符串）。"""
    CON.reset_input_buffer()
    CON.write((text + "\r\n").encode())
    time.sleep(wait)
    data = b""
    while CON.in_waiting:
        data += CON.read(CON.in_waiting)
    return data.decode(errors="replace").strip()


print("版本:", cmd("version"))
print("上电:", cmd("set 1 on"))
time.sleep(1.5)                       # 等目标板启动
print("复位:", cmd("pulse 2 300"))
time.sleep(0.5)
print("清缓存:", cmd("ttl clear"))
print("发命令:", cmd("ttl send uboot"))
time.sleep(0.5)
print("日志:\n" + cmd("ttl dump 4096", wait=0.3))
print("断电:", cmd("set 1 off"))
CON.close()
```

运行：

```bash
python3 ait02_demo.py
```

看到类似下面的输出就说明脚本跑通了：

```text
版本: VERSION usb-relay 0.2.0
上电: OK
复位: OK
清缓存: OK
发命令: OK sent=7
日志:
TTL-DUMP-BEGIN
...
TTL-DUMP-END bytes=... pending=0
断电: OK
```

### 6.3 A9–A10 环回自测（没有目标板时验证 TTL 好不好）

1. **先拔掉 USB**，用一根杜邦线把板子左排的 **`A9` 和 `A10` 短接**（只短接这两个，别碰到别的脚）。
2. 插回 USB，打开控制台，依次执行：

```text
ttl clear
ttl send hello
ttl status
ttl dump 64
```

预期看到：

```text
OK
OK sent=7
TTL baud=115200 tx=PA9 rx=PA10 rxbytes=7 txbytes=7 dropped=0 pending=7
TTL-DUMP-BEGIN
hello

TTL-DUMP-END bytes=7 pending=0
```

说明 PA9 发出去的数据被 PA10 完整收回来了，TTL 收发都正常。

> ⚠️ **注意**：测完**务必拔掉这根短接线**，再重新插一次 USB。否则接目标板时，AIT02 的发送脚会一直和接收脚短在一起，收发会互相打架。

### 6.4 直接用 TTL 透传口收发（COM10 / ttyACM1）

TTL 透传口是「原样管道」：

- 你往它写什么字节，PA9 就发什么字节（**不会自动加回车换行**）；
- PA10 收到什么字节，它就原样吐出来；同时控制台的 4KB 捕获缓存也记了一份，可以用 `ttl dump` 看。

适合这些场景：

- 想用串口助手 / 另一个 `picocom` 窗口**实时盯着目标板日志**；
- 要发**二进制数据**（比如 XMODEM 传文件），`ttl send` 只适合发文本；
- 目标板要求**不要自动加 CRLF** 的场合。

用法（Linux 主机，另开一个 SSH 标签页）：

```bash
picocom -b 115200 /dev/ttyACM1
```

然后直接在窗口里敲字符就会从 PA9 发出去；目标板回的数据会实时显示在这里。

> ⚠️ **注意**：`ttl send` 和透传口都会从 PA9 发数据。**不要同时用两边发**，否则数据会混在一起。用 `ttl baud` 改的波特率对两边同时生效。

### 6.5 把 AIT02 交给 AI 助手

把下面这段直接发给 AI，它就知道怎么用 AIT02 了：

```text
我有一块 AIT02 USB 继电器+TTL 适配器，通过串口控制（115200 8N1，一行一条命令，回车结尾）：
- 控制台串口（Windows 如 COM9 / Linux 如 /dev/ttyACM0），TTL 透传口是另一个串口（COM10 / ttyACM1）。
- 继电器 1 = 目标板电源：set 1 on / set 1 off；继电器 2 = 复位键：pulse 2 300。
- 其它：state 返回 "STATE 0xNN"（bit0=电源，bit1=复位）；all off 全关；toggle 1 翻转。
- TTL（PA9 发 / PA10 收，3.3V，默认 115200）：
  ttl status 查状态；ttl baud <rate> 改波特率；ttl send <text> 发文本（自动加 CRLF）；
  ttl dump [max] 读取 PA10 收到的日志（TTL-DUMP-BEGIN ... TTL-DUMP-END）；ttl clear 清空。
- 每条命令返回 "OK" 或结果行；错误返回 "ERR ..." 或 "error: ..."。
典型刷机流程：set 1 on -> 等 1 秒 -> pulse 2 300 -> ttl clear -> ttl send <命令> -> ttl dump 4096 -> set 1 off。
```

---

## 7. 常见问题排查（小白急救表）

| 现象 | 可能原因 | 怎么办 |
| --- | --- | --- |
| 设备管理器里看不到两个 COM 口 | 用了纯充电线；USB 口接触不良；板子没跑固件 | 换一根数据线/换一个 USB 口；拔插后看「端口 (COM 和 LPT)」；仍然没有就检查板子是否刷过 AIT02 固件 |
| 设备管理器显示「未知设备」/ 黄色感叹号 | 驱动没匹配上或枚举异常 | 右键 → 卸载设备，拔掉重插；确认 VID:PID 是 `CAFE:4010` |
| MobaXterm 打开串口报错（Access denied / 无法打开） | 串口被别的程序占用了（另一个串口助手、上次没退出的窗口） | 关掉所有其他串口软件/窗口；拔插 USB 再试；同一个口只开一个程序 |
| 敲命令完全没反应 | 连错口了（连到了 TTL 透传口）；没按回车；窗口没焦点 | 先点一下终端窗口；按回车；换另一个 COM 口 / `ttyACM1` 再试 `version` |
| 看不到自己打的字 | 正常，AIT02 不回显输入 | 直接敲完按回车看返回；想显示就右键终端 → Change terminal settings… → Local echo 设为 Force on |
| `ERR unknown-command` | 拼写错；用了中文全角字符；大写？ | 全部用英文小写半角，照第 5 章的表敲 |
| `error: set command syntax is ...` | 参数个数/格式不对 | 照提示的格式：`set 1 on`、`pulse 2 300`、`ttl send hello` |
| `ERR invalid-relay` | 通道号写错 | AIT02 只接了 1、2 两路，用 `1` 或 `2` |
| 返回 `OK` 但继电器没反应 | 跳线帽不在 High–Com；模块 `DC+`/`DC-` 没接 5V/G；3.3V 高电平驱动能力不足；模块坏 | 检查跳线和供电；用万用表量 `B12` 对 `G`：`set 1 on` 时应约 3.3V，`set 1 off` 时 0V；听模块有没有“嗒”声、看通道灯亮不亮 |
| 继电器吸合了但目标板没电 | 负载回路没串进 `COM1`/`NO1`；误用了 `NC1`；12V 电源没开 | 对照 2.2 节重接：12V+ → COM1，NO1 → 设备+；`NC` 是常闭，空着 |
| `ttl send` 返回 `OK`，目标板没反应 | TX/RX 没交叉；没共地；波特率不对；目标板没上电/不在可交互状态 | 检查 `A9→目标板 RX`、`A10→目标板 TX`、`G→GND`；用 `ttl baud` 改成目标板的波特率；先 `set 1 on` |
| `ttl dump` 出来是乱码 | 波特率不匹配；电平不匹配；线太长/干扰 | `ttl baud 115200`（或目标板实际波特率）后 `ttl clear` 重试；确认是 3.3V TTL |
| `ttl dump` 什么都没有 / `pending=0` | PA10 没收到数据 | 看 `ttl status` 里 `rxbytes` 是否增加；检查目标板 TX 是否接到 `A10`、是否共地 |
| 发 `ttl send hello` 后 `ttl dump` 是空的 | 这是正常的，PA10 还没收到东西 | 做 6.3 节 A9–A10 环回自测，或接上目标板 |
| Linux 提示 `Permission denied` | 当前用户不在 `dialout` 组 / 没装 udev 规则 | `sudo usermod -aG dialout $USER` 后**重新 SSH 登录**；或临时 `sudo picocom ...`；或装 udev 规则 |
| Linux 提示 `Device or resource busy` | 串口被另一个 picocom / 脚本占着 | `Ctrl+A` 再 `Ctrl+X` 退出旧的；用 `pgrep -a picocom` 查有没有残留进程 |
| MobaXterm 的 SSH 连不上 | IP 写错；不在同一网络；SSH 没开；端口不对；密码错 | 先在 Windows 上 `ping 主机IP`；确认 Linux 上 `sudo systemctl status ssh`（或 sshd）在运行；Port 填 22；密码注意大小写 |
| SSH 登录后提示 `password:` 但打不了字 | 正常，密码输入不回显 | 直接输完按回车 |
| 串口号和昨天不一样了（COM9 变成 COM12） | 正常，Windows 按插入顺序分配 | 每次到设备管理器看一眼，或按设备名（Relay Console / TTL UART0 Bridge）选 |
| `id` 返回全 0 | 个别兼容芯片的 UID 读出来是 0 | 不影响任何功能，忽略即可 |
| 拔掉 USB 前要不要先断电？ | — | 建议先 `all off` 让继电器释放、目标板断电，再拔 USB；接线/改线前一定先拔 USB 和 12V |

---

## 8. 安全与使用须知

- **电压边界**：AIT02 板子本身是 3.3V 逻辑、USB 5V 供电；继电器模块线圈用 5V；**12V 只走继电器触点回路**，绝不能进板子。
- **光耦隔离**：继电器模块 `DC+`/`DC-` 一侧（弱电）和目标板 12V 一侧（强电/负载）分开走线，**12V 负极不要接板子 G**。
- **触点容量**：不要超过继电器标称（一般 30VDC / 10A），建议留一半余量；感性负载加续流二极管。
- **不要热插拔杜邦线**：改任何接线前先拔 USB、断 12V。
- **TTL 3.3V 电平**：目标板是 5V TTL 时确认其 RX 能接受 3.3V 高电平，必要时加电平转换。
- **USB 供电**：两路继电器同时吸合约 140mA，电脑 USB 口或普通 Hub 都能带；尽量用质量好的数据线。
- **防静电**：拿板子前先摸一下接地的金属物。
- **测完环回要拔短接线**：A9–A10 短接线只用于自测，平时不要留在板上。

---

## 9. 附录

### A. 命令速查表（完整）

| 命令 | 说明 | 示例返回 |
| --- | --- | --- |
| `help` | 列出所有命令 | `OK help id version ...` |
| `version` | 固件版本 | `VERSION usb-relay 0.2.0` |
| `id` | 芯片唯一 ID | `ID 0451...` |
| `uptime` | 运行时间（毫秒） | `UPTIME 12345` |
| `state` | 继电器状态位图 | `STATE 0x01` |
| `set <n> <on\|off>` | 设置第 n 路（1=电源，2=复位） | `OK` |
| `toggle <n>` | 翻转第 n 路 | `OK` |
| `pulse <n> [ms]` | 翻转当前状态，`ms` 后恢复（默认 1000） | `OK` |
| `pulse-on <n> [ms]` | 强制吸合，`ms` 后释放 | `OK` |
| `pulse-off <n> [ms]` | 强制释放，`ms` 后吸合 | `OK` |
| `setmask <mask>` | 一次设置所有路（十六进制/十进制） | `OK` |
| `all off` | 全部释放 | `OK` |
| `ttl` / `ttl status` | 查看 TTL 状态和计数 | `TTL baud=115200 tx=PA9 rx=PA10 ...` |
| `ttl baud` | 查询波特率 | `TTL baud=115200` |
| `ttl baud <rate>` | 设置波特率 | `OK` |
| `ttl send <text>` | 从 PA9 发文本，自动加 `\r\n` | `OK sent=7` |
| `ttl dump [max]` | 输出 PA10 收到的内容（默认 4096 字节） | `TTL-DUMP-BEGIN` … `TTL-DUMP-END bytes=.. pending=..` |
| `ttl clear` | 清空 TTL 接收缓存和计数 | `OK` |
| `reboot-dfu` | 让 STM32 进入 USB DFU 刷机模式（进阶） | `OK entering DFU bootloader` |

### B. 返回值格式速查

| 返回 | 含义 |
| --- | --- |
| `OK` | 命令执行成功 |
| `OK sent=7` | `ttl send` 成功，共发出 7 个字节（含 CRLF） |
| `STATE 0x01` | 继电器状态：bit0 = 1 号（电源），bit1 = 2 号（复位），其余位保留 |
| `TTL-DUMP-BEGIN` … `TTL-DUMP-END bytes=N pending=M` | 中间是 PA10 收到的原始内容；`bytes` = 本次输出字节数，`pending` = 缓存里还剩多少 |
| `ERR unknown-command` | 没有这个命令 |
| `ERR invalid-relay` | 继电器通道号不对 |
| `ERR invalid-arg` / `ERR invalid-baud` | 参数不合法 / 波特率不支持 |
| `ERR ttl-send-too-long` | `ttl send` 的内容太长（一行上限约 120 字节） |
| `ERR ttl-unavailable` | 这版硬件/固件没有 TTL 功能（AIT02 不会出现） |
| `error: <cmd> command syntax is "..."` | 命令格式写错了，按提示的格式改 |

### C. 进阶：固件升级（了解即可）

- **STM32 版 AIT02**：控制台执行 `reboot-dfu`，板子会重启进入 ST 芯片自带的 USB DFU 模式（设备变为 `0483:DF11`），之后用 `dfu-util` 或 STM32CubeProgrammer 刷写固件。刷完重新插 USB 即回到正常模式。本仓库的预编译固件在 `firmware/prebuilt/`（也在 [Releases v0.2.0](https://github.com/shengshengbaobao/ait02-stm32/releases/tag/v0.2.0)）：`.elf` 给 OpenOCD/SWD 探针，`.hex` 给 ST-Link，`.bin` 给 DFU 或通用烧录工具（写入地址 `0x08000000`）。
- **RP2040 版（另一块板）**：按住 **BOOT** 键再短按 **RESET**，出现 `RPI-RP2` U 盘，把 `.uf2` 固件拷进去即可，板子会自动重启。
- 日常使用不需要升级固件；升级有风险，不确定时先别动。

### D. 术语小词典

| 词 | 白话解释 |
| --- | --- |
| **USB 串口 / CDC** | 让 USB 线看起来像一根老式串口线，电脑上会多出一个 COM 口 |
| **COM 口** | Windows 给串口起的名字，形如 `COM9`；Linux 下叫 `/dev/ttyACM0` |
| **波特率** | 串口通信速度，两边必须一致，常用 115200（意思是每秒 115200 位） |
| **8N1** | 8 个数据位、无校验（None）、1 个停止位，最常见的串口格式 |
| **TTL** | 这里指 3.3V 电平的 UART 串口信号（TX 发、RX 收），不是指 TTL 逻辑门芯片 |
| **共地** | 两个设备把 GND 连在一起，信号才有共同的电压参考，否则收不到数据 |
| **继电器常开（NO）/ 常闭（NC）/ 公共端（COM）** | 继电器没吸合时 COM 与 NC 通、与 NO 断；吸合后 COM 与 NO 通。我们只用 COM + NO 做“开关” |
| **SSH** | 一种远程登录 Linux 主机的协议，MobaXterm 就是常用的 SSH 客户端 |
| **MobaXterm Personal** | 一款免费的个人版终端软件，既能 SSH 登录 Linux，也能直接连 Windows 的 COM 串口 |
| **picocom / screen** | Linux 命令行下的串口终端工具，用来打开 `/dev/ttyACM0` 收发数据 |
| **CRLF** | 回车 + 换行（`\r\n`），很多设备把“回车”当作一条命令的结束 |

---

*本手册对应 AIT02 STM32F103 固件（VID:PID = CAFE:4010，双 CDC + 双继电器）。更多接线图、源码与编译说明见仓库根目录 `README.md`。*
