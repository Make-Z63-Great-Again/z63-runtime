# gamepad

`游戏手柄模式` is a Z63RT menu switch. While it is on, the module replaces the
C2.01 switch-service callback (`0xa0336bbf8`, normally `0x40d2ad70`), reads the
new raw switch masks at `0xa0336bdac` (SW0/SW1/SW2, three `u32` words), and
advances the previous-mask buffer `0xa0336be8c` by the same 0x34-byte copy the
stock handler would have done. It does not run the stock UI handler, so the
camera does not act on the captured key. `ID_SW1_DELETE` (SW1 bit `0x4000`)
restores the stock handler and writes `mode=0` to the config file.

This includes shutter half/full: `SW0` has `RELEASE_HALF = 0x80000000` and
`RELEASE_ON = 0x40000000` (verified for half in QEMU). The observed masks are
the same as the ID_SW0/1/2 name tables. Because the shutter contacts also have
an independent EXPEED EXT_INT path (INTID 59/60, callback 0x40fc7d7c in the
two GPIO line objects at 0xa0280c208/0xa0280c230), the module swaps those two
callback slots while enabled and swallows INTID 59/60 there. The MCU report
still carries the SW0 shutter bits to x26/BLE; other INTIDs sharing the same
stock callback are passed through.

## BLE advertisement

While enabled, edge changes are advertised as a manufacturer-specific
payload with company ID `0xffff`, interval 20 ms, 18 bytes:

```
offset  bytes  meaning
0       "Z6P"  magic
3       1      version
4..5    u16    sequence (little endian, increments per adv_set)
6..9    u32    SW0 current mask
10..13  u32    SW1 current mask
14..17  u32    SW2 current mask
```

Masks follow the `ID_SW0/1/2` name-table layout from the C2.01 firmware analysis.
The advertisement is refreshed only on mask changes (and once when enabling).
The BLE API is the Z63 runtime `adv_set` operation; QEMU has no BLE backend, so
the advertisement call returns UNSUPPORTED there and the key handling itself
still works.

## ESP32-S3 Receiver

`esp32/` contains the companion PlatformIO ESP32-S3 BLE-to-USB XInput/HID
receiver firmware (`platformio.ini`, `src/`) and host keymap configuration
tools (`tools/start_config.py`, `tools/z6p_config.html`, `tools/z6p_keymon.py`).
