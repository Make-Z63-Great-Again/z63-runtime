#!/usr/bin/env python3
# Z6P ESP32 key monitor: reads the ESP32 serial "EV seq sw0 sw1 sw2" lines,
# decodes the SW0/1/2 masks into camera key names, and shows press/release edges.
# Press Ctrl-C to quit.  It sends '1' to turn the ESP32 event log on and '0' on exit.
import argparse, glob, os, select, sys, termios

SW_NAMES = {
    0: {
        0x00000001: "LEFT_DOWN",
        0x00000002: "LEFT_UP",
        0x00000004: "RIGHT_DOWN",
        0x00000008: "RIGHT_UP",
        0x00000010: "DOWN",
        0x00000020: "UP",
        0x00000040: "LEFT",
        0x00000080: "RIGHT",
        0x00000100: "ILLUMINATE",
        0x00000200: "MAIN",
        0x00000400: "EXP_CORRECT",
        0x00000800: "EXP_MODE",
        0x00001000: "AEAF_LOCK_VPOS",
        0x00002000: "AEAF_LOCK",
        0x00004000: "FUNCTION",
        0x00008000: "CENTER",
        0x00010000: "BLANK_0x00010000u",
        0x00020000: "F_MIN",
        0x00040000: "BLANK_0x00040000u",
        0x00080000: "BLANK_0x00080000u",
        0x00100000: "AF_ON_VPOS",
        0x00200000: "AF_ON",
        0x00400000: "FLASH",
        0x00800000: "BRACKET",
        0x01000000: "BLANK_0x01000000u",
        0x02000000: "BLANK_0x02000000u",
        0x04000000: "RELEASE_ON_10PIN",
        0x08000000: "RELEASE_HALF_10PIN",
        0x10000000: "RELEASE_ON_VPOS",
        0x20000000: "RELEASE_HALF_VPOS",
        0x40000000: "RELEASE_ON",
        0x80000000: "RELEASE_HALF",
    },
    1: {
        0x00000001: "OK",
        0x00000002: "PLAY",
        0x00000004: "THUMBNAIL",
        0x00000008: "ZOOM",
        0x00000010: "LIVEVIEW",
        0x00000020: "PROTECT",
        0x00000040: "HELP",
        0x00000080: "INFO",
        0x00000100: "CENTER_VPOS",
        0x00000200: "BLANK_0x00000200u",
        0x00000400: "I",
        0x00000800: "PICTURE_CONTROL",
        0x00001000: "BLANK_0x00001000u",
        0x00002000: "MOVIE",
        0x00004000: "DELETE",
        0x00008000: "MENU",
        0x00010000: "LEFT_DOWN_VPOS",
        0x00020000: "LEFT_UP_VPOS",
        0x00040000: "RIGHT_DOWN_VPOS",
        0x00080000: "RIGHT_UP_VPOS",
        0x00100000: "DOWN_VPOS",
        0x00200000: "UP_VPOS",
        0x00400000: "LEFT_VPOS",
        0x00800000: "RIGHT_VPOS",
        0x01000000: "FUNCTION_10PIN",
        0x02000000: "FUNCTION_VPOS",
        0x04000000: "AE_MEASURE_MODE",
        0x08000000: "RELEASE_MODE",
        0x10000000: "AF_MODE",
        0x20000000: "ISO",
        0x40000000: "WB",
        0x80000000: "QUALITY",
    },
    2: {
        0x00000001: "SS_LEFT_DOWN",
        0x00000002: "SS_LEFT_UP",
        0x00000004: "SS_RIGHT_DOWN",
        0x00000008: "SS_RIGHT_UP",
        0x00000010: "SS_DOWN",
        0x00000020: "SS_UP",
        0x00000040: "SS_LEFT",
        0x00000080: "SS_RIGHT",
        0x00000100: "BLANK_0x00000100u",
        0x00000200: "BLANK_0x00000200u",
        0x00000400: "BLANK_0x00000400u",
        0x00000800: "BLANK_0x00000800u",
        0x00001000: "FN4",
        0x00002000: "FN3",
        0x00004000: "FN2",
        0x00008000: "SS_CENTER",
        0x00010000: "BLANK_0x00010000u",
        0x00020000: "BLANK_0x00020000u",
        0x00040000: "BLANK_0x00040000u",
        0x00080000: "FEATURE",
        0x00100000: "DISP",
        0x00200000: "ACTION",
        0x00400000: "MAP",
        0x00800000: "WIFI",
        0x01000000: "BLANK_0x01000000u",
        0x02000000: "BLANK_0x02000000u",
        0x04000000: "BLANK_0x04000000u",
        0x08000000: "BLANK_0x08000000u",
        0x10000000: "BLANK_0x10000000u",
        0x20000000: "BLANK_0x20000000u",
        0x40000000: "BLANK_0x40000000u",
        0x80000000: "BLANK_0x80000000u",
    },
}

def bit_names(bank, m):
    out = []
    x = m
    while x:
        low = x & -x
        bit = low.bit_length() - 1
        nm = SW_NAMES[bank].get(low)
        if nm is None:
            nm = "UNKNOWN_SW%d_%08X" % (bank, low)
        out.append(nm)
        x &= x - 1
    return out

def main():
    ap = argparse.ArgumentParser(description="显示 ESP32 从相机 BLE 收到的按键")
    ap.add_argument("--port", default=os.environ.get("Z6P_PORT"))
    a = ap.parse_args()
    port = a.port
    if not port:
        ports = sorted(glob.glob("/dev/cu.usbmodem*"))
        if not ports:
            print("没有找到 /dev/cu.usbmodem*。请确认 ESP32 已插上；或用 --port 指定。")
            return 1
        if len(ports) > 1:
            print("发现多个串口，用第一个:", ports[0], "（可用 --port 指定）")
        port = ports[0]
    fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    attrs = termios.tcgetattr(fd)
    attrs[0] = 0; attrs[1] = 0
    attrs[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
    attrs[3] = 0
    attrs[4] = termios.B115200; attrs[5] = termios.B115200
    termios.tcsetattr(fd, termios.TCSANOW, attrs)
    try:
        os.write(fd, b"1\n")
        print("Z6P 按键监视器  %s  (Ctrl-C 退出)" % port)
        print("在相机上按一个键；出现“新按下: ...”就是 ESP32 收到了。\n")
        buf = b""
        prev = None
        prev_t = None
        prev_seq = None
        last_st = None
        while True:
            r, _, _ = select.select([fd], [], [], 0.2)
            if not r:
                continue
            try:
                data = os.read(fd, 4096)
            except BlockingIOError:
                continue
            if not data:
                continue
            buf += data
            while b"\n" in buf:
                line, buf = buf.split(b"\n", 1)
                line = line.decode("utf-8", "replace").strip()
                if line.startswith("RAW "):
                    print("  " + line); sys.stdout.flush(); continue
                if line.startswith("ST "):
                    try:
                        st = [int(x) for x in line.split()[1:6]]
                    except ValueError:
                        continue
                    if last_st is not None and st[0] > last_st[0]:
                        dt = (st[0] - last_st[0]) / 1000.0
                        print("  [统计] 广播包 %.1f/s, Z6P包 %.1f/s, 新seq %.1f/s, 丢EV=%d" % (
                            (st[1]-last_st[1])/dt, (st[2]-last_st[2])/dt, (st[3]-last_st[3])/dt, st[4]))
                        sys.stdout.flush()
                    last_st = st
                    continue
                if not line.startswith("EV "):
                    continue
                p = line.split()
                if len(p) not in (5, 6):
                    continue
                try:
                    seq = int(p[1]); ms = [int(x, 16) for x in p[2:5]]
                    t = int(p[5]) if len(p) == 6 else None
                except ValueError:
                    continue
                cur = []
                for bank in range(3):
                    for nm in bit_names(bank, ms[bank]):
                        if bank == 0 and nm == "MAIN": continue  # 常驻位
                        cur.append(nm)
                added = []; removed = []
                if prev is not None:
                    for bank in range(3):
                        diff = ms[bank] ^ prev[bank]
                        x = diff
                        while x:
                            low = x & -x
                            nm = SW_NAMES[bank].get(low) or ("UNKNOWN_SW%d_%08X" % (bank, low))
                            (added if (ms[bank] & low) else removed).append(nm)
                            x &= x - 1
                extra = ""
                if t is not None:
                    extra += "  t=%dms" % t
                    if prev_t is not None: extra += " (+%dms)" % (t - prev_t)
                    prev_t = t
                if prev_seq is not None and seq != (prev_seq + 1) & 0xffff:
                    extra += "  跳过%d个seq" % (((seq - prev_seq) & 0xffff) - 1)
                prev_seq = seq
                print("seq=%d  SW0=%08X SW1=%08X SW2=%08X%s" % (seq, ms[0], ms[1], ms[2], extra))
                print("  当前按下: " + (", ".join(cur) if cur else "无"))
                if prev is not None:
                    if added:   print("  新按下: " + ", ".join(added))
                    if removed: print("  新松开: " + ", ".join(removed))
                    if not added and not removed: print("  (掩码无变化)")
                prev = ms
                sys.stdout.flush()
    except KeyboardInterrupt:
        print("\n退出")
    finally:
        try: os.write(fd, b"0\n")
        except OSError: pass
        os.close(fd)
    return 0

if __name__ == "__main__":
    sys.exit(main())
