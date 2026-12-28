#!/usr/bin/env python3
"""AIT02 固件串口自测脚本（Windows，纯标准库 ctypes，无需 pyserial）。

用法：
    python tools/selftest.py --console COM9 --ttl COM10
    python tools/selftest.py --console COM9            # 只测控制台
    python tools/selftest.py --console COM9 --ttl COM10 --loopback   # 额外测 A9-A10 环回

--loopback 需要板上 PA9 与 PA10 已用杜邦线短接；未短接时 TTL 写入不会回到 PA10，
脚本会跳过环回断言（不会报错）。
"""

import argparse
import ctypes
import sys
import time
from ctypes import wintypes

k32 = ctypes.WinDLL("kernel32", use_last_error=True)
INVALID_HANDLE = wintypes.HANDLE(-1).value


class COMMTIMEOUTS(ctypes.Structure):
    _fields_ = [
        ("ReadIntervalTimeout", wintypes.DWORD),
        ("ReadTotalTimeoutMultiplier", wintypes.DWORD),
        ("ReadTotalTimeoutConstant", wintypes.DWORD),
        ("WriteTotalTimeoutMultiplier", wintypes.DWORD),
        ("WriteTotalTimeoutConstant", wintypes.DWORD),
    ]


def open_port(name, timeout_ms=400):
    h = k32.CreateFileW("\\\\.\\" + name, 0xC0000000, 0, None, 3, 0, None)
    if h == INVALID_HANDLE:
        raise OSError("打不开 %s: Win32 错误 %d" % (name, ctypes.get_last_error()))
    t = COMMTIMEOUTS(0, 0, timeout_ms, 0, timeout_ms)
    k32.SetCommTimeouts(wintypes.HANDLE(h), ctypes.byref(t))
    k32.PurgeComm(wintypes.HANDLE(h), 0xF)
    return h


def close_port(h):
    k32.CloseHandle(wintypes.HANDLE(h))


def read_all(h, wait=0.15):
    time.sleep(wait)
    out = b""
    while True:
        buf = ctypes.create_string_buffer(4096)
        n = wintypes.DWORD(0)
        if not k32.ReadFile(wintypes.HANDLE(h), buf, 4096, ctypes.byref(n), None):
            break
        if not n.value:
            break
        out += buf.raw[: n.value]
    return out


def write_all(h, data):
    if isinstance(data, str):
        data = data.encode()
    n = wintypes.DWORD(0)
    ok = k32.WriteFile(wintypes.HANDLE(h), data, len(data), ctypes.byref(n), None)
    if not ok:
        raise OSError("写失败: Win32 错误 %d" % ctypes.get_last_error())
    return n.value


class Checker:
    def __init__(self):
        self.ok = 0
        self.fail = 0

    def expect(self, cond, label, detail=""):
        if cond:
            self.ok += 1
            print("  PASS  " + label)
        else:
            self.fail += 1
            print("  FAIL  %s %s" % (label, detail))

    def skip(self, label, detail=""):
        print("  SKIP  %s %s" % (label, detail))


def cmd(console, text, wait=0.12):
    write_all(console, text + "\r\n")
    return read_all(console, wait).decode("utf-8", "replace")


def relay_state(console, wait=0.12):
    rep = cmd(console, "state", wait)
    try:
        return int(rep.strip().split()[-1], 16)
    except Exception:
        return None


def test_console(con, ck):
    print("== 控制台 ==")
    hello = read_all(con, 0.4).decode("utf-8", "replace")
    if "HELLO" in hello:
        ck.expect("board=STM32F1" in hello, "上电 HELLO (board=STM32F1)", repr(hello[:80]))
    else:
        # HELLO 只在重新枚举后第一次打开时出现，已被读走则跳过
        ck.skip("上电 HELLO（已在上一次打开时读走；重新插拔 USB 可复现）")

    rep = cmd(con, "help")
    ck.expect("ttl" in rep and "setmask" in rep, "help 列出完整命令", repr(rep[:80]))

    rep = cmd(con, "version")
    ck.expect(rep.startswith("VERSION"), "version", repr(rep))
    rep = cmd(con, "id")
    ck.expect(rep.startswith("ID "), "id", repr(rep))
    rep = cmd(con, "uptime")
    ck.expect(rep.startswith("UPTIME "), "uptime", repr(rep))

    cmd(con, "all off")
    ck.expect(relay_state(con) == 0x00, "all off -> STATE 0x00")
    cmd(con, "set 1 on")
    ck.expect(relay_state(con) == 0x01, "set 1 on -> STATE 0x01")
    cmd(con, "set 2 on")
    ck.expect(relay_state(con) == 0x03, "set 2 on -> STATE 0x03")
    cmd(con, "set 1 off")
    ck.expect(relay_state(con) == 0x02, "set 1 off -> STATE 0x02")
    cmd(con, "toggle 2")
    ck.expect(relay_state(con) == 0x00, "toggle 2 -> STATE 0x00")
    cmd(con, "setmask 0x03")
    ck.expect(relay_state(con) == 0x03, "setmask 0x03 -> STATE 0x03")
    cmd(con, "all off")
    ck.expect(relay_state(con) == 0x00, "all off -> STATE 0x00")

    # pulse：pulse-on 立刻吸合，到期后释放
    rep = cmd(con, "pulse-on 1 900", 0.04)
    st = relay_state(con, 0.04)
    ck.expect(st == 0x01, "pulse-on 1 900 期间 STATE 0x01", "got %r" % st)
    time.sleep(0.95)
    ck.expect(relay_state(con) == 0x00, "pulse-on 到期后回到 STATE 0x00", repr(rep))

    rep = cmd(con, "set 9 on")
    ck.expect("ERR invalid-relay" in rep, "越界继电器返回 ERR", repr(rep))
    rep = cmd(con, "bogus")
    ck.expect(rep.startswith("ERR"), "未知命令返回 ERR", repr(rep))

    rep = cmd(con, "ttl status")
    ck.expect("tx=PA9 rx=PA10" in rep, "ttl status 显示 PA9/PA10", repr(rep))
    rep = cmd(con, "ttl baud")
    ck.expect(rep.startswith("TTL baud="), "ttl baud 查询", repr(rep))


def test_ttl(con, ttl, ck, loopback):
    print("== TTL 桥 (COM 透传口) ==")
    read_all(ttl, 0.2)                      # 清掉旧数据
    cmd(con, "ttl clear")
    write_all(con, "ttl status\r\n")
    before = read_all(con, 0.15).decode("utf-8", "replace")
    rx0 = int(before.split("rxbytes=")[1].split()[0]) if "rxbytes=" in before else 0

    write_all(ttl, b"ping10")
    time.sleep(0.25)
    mid = cmd(con, "ttl status")
    tx = int(mid.split("txbytes=")[1].split()[0]) if "txbytes=" in mid else 0
    ck.expect(tx >= rx0 + 6, "COM 透传口写入 6 字节后 txbytes 增加", "tx=%r rx0=%r mid=%r" % (tx, rx0, mid))

    echo = read_all(ttl, 0.15)
    if loopback:
        ck.expect(echo == b"ping10", "PA9–PA10 环回：TTL 口回显 ping10", repr(echo))

    write_all(con, "ttl send hello\r\n")
    rep = read_all(con, 0.15).decode("utf-8", "replace")
    ck.expect("OK sent=7" in rep, "ttl send hello 自动附加 CRLF (sent=7)", repr(rep))

    write_all(con, "ttl dump 64\r\n")
    dump = read_all(con, 0.15).decode("utf-8", "replace")
    ck.expect("TTL-DUMP-BEGIN" in dump and "TTL-DUMP-END" in dump, "ttl dump 输出捕获内容", repr(dump[:120]))
    if loopback:
        ck.expect("ping10" in dump and "hello" in dump, "ttl dump 中包含环回数据", repr(dump))

    cmd(con, "ttl clear")
    rep = cmd(con, "ttl status")
    ck.expect("pending=0" in rep, "ttl clear 后 pending=0", repr(rep))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--console", default="COM9", help="控制台串口，例如 COM9")
    ap.add_argument("--ttl", default=None, help="TTL 透传串口，例如 COM10")
    ap.add_argument("--loopback", action="store_true", help="PA9-PA10 已短接时验证环回")
    args = ap.parse_args()

    ck = Checker()
    con = open_port(args.console)
    try:
        test_console(con, ck)
        if args.ttl:
            ttl = open_port(args.ttl)
            try:
                test_ttl(con, ttl, ck, args.loopback)
            finally:
                close_port(ttl)
    finally:
        close_port(con)

    print("\n结果: %d 通过, %d 失败" % (ck.ok, ck.fail))
    return 1 if ck.fail else 0


if __name__ == "__main__":
    sys.exit(main())
