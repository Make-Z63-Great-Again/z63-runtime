# `.zmod` v1 二进制插件容器格式规范

本规范与 [include/zmod_abi.h](../include/zmod_abi.h) 及 [plugins/tools/zmod_pack.py](../plugins/tools/zmod_pack.py) 保持严格一致。所有整数字段均为 **Little-Endian**。


卡上插件保存为 `NikonRuntime/MODULES/*.ZMO`。逻辑名称与 8.3 文件名的对应关系见 [modules.def](../configs/modules.def)。BOOT 入口遵循 Z63-Ultra-Loader ABI 3。

---

## 1. 整体布局

```text
+--------------------------------------------------+ offset 0
| Fixed Header (128 bytes)                         |
+--------------------------------------------------+ offset 128
| Segment Table (segment_count * 24 bytes)         |
+--------------------------------------------------+ offset 128 + 24*N
| Relocation Table (reloc_count * 16 bytes)        |
+--------------------------------------------------+ payload_offset (aligned)
| Segment File Data (non-overlapping ranges)       |
+--------------------------------------------------+ total_file_size
```

---

## 2. 128 字节固定头部（`zmod_header_t`）

| 偏移 | 长度 | 类型 | 字段名 | 说明 |
|---:|---:|---|---|---|
| 0 | 8 | `char[8]` | `magic` | 固定 ASCII `"Z63MOD\0\0"` |
| 8 | 2 | `uint16` | `format_version` | 固定 `1` |
| 10 | 2 | `uint16` | `header_size` | 固定 `128` |
| 12 | 2 | `uint16` | `abi_version` | 所需最低 `z63_api_t` 版本（v1 = `1`） |
| 14 | 2 | `uint16` | `isa` | `1` = AArch64 |
| 16 | 2 | `uint16` | `kind` | `1` = `APP`（前台），`2` = `EXT`（常驻） |
| 18 | 2 | `uint16` | `segment_count` | 段数量，范围 `1..4` |
| 20 | 4 | `uint32` | `reloc_count` | 重定位条目数，范围 `0..1024` |
| 24 | 32 | `uint8[32]` | `target_fw_sha256` | 目标原厂固件 EG 组件的完整 SHA-256 |
| 56 | 32 | `uint8[32]` | `body_sha256` | 文件 `[128, total_file_size)` 全段字节的 SHA-256 |
| 88 | 4 | `uint32` | `total_file_size` | 整个 `.zmod` 文件精确字节数（上限 1 MiB） |
| 92 | 4 | `uint32` | `loaded_image_size` | 加载进 RAM 后的镜像总字节数（4 KiB 对齐，上限 4 MiB） |
| 96 | 4 | `uint32` | `entry_offset` | 入口点相对加载基址偏移（4 字节对齐，必须落于 `RX` 文件段内） |
| 100 | 4 | `uint32` | `stack_size` | 所需栈大小（4 KiB 对齐，范围 `8 KiB..256 KiB`） |
| 104 | 8 | `uint64` | `required_caps` | 所需能力位图（见 `include/zmod_abi.h`） |
| 112 | 16 | `uint8[16]` | `reserved` | 保留字段，**必须全 0**（非 0 拒绝加载） |

---

## 3. 段表（每条 24 字节，`<6I`）

| 字段 | 类型 | 说明 |
|---|---|---|
| `mem_offset` | `uint32` | 在加载镜像中的起始偏移（必须 4 KiB 页对齐） |
| `file_offset` | `uint32` | 数据在 `.zmod` 文件中的起始偏移（若 `file_size == 0` 可为 0） |
| `file_size` | `uint32` | 文件内实际字节数（`<= mem_size`） |
| `mem_size` | `uint32` | 内存占用总字节数（`mem_size - file_size` 为零填充 BSS） |
| `flags` | `uint32` | 权限位：`R=1`, `W=2`, `X=4` |
| `align` | `uint32` | 对齐要求（2 的幂，且 `>= 4096`） |

### 强制安全不变量（违反任一条立即拒收）
1. 每段必须可读（`flags & R != 0`），且不得包含未知标志位；
2. **严禁 `W+X`**：`(flags & (W | X)) == (W | X)` 一律拒绝；
3. 不同权限的段不得共享同一 4 KiB 原生内存页；
4. 所有段的内存区间 `[mem_offset, mem_offset + mem_size)` 不得重叠，且必须落在 `[0, loaded_image_size)` 内；
5. 所有文件数据区间 `[file_offset, file_offset + file_size)` 不得重叠，不得侵入头部/段表/重定位表区域，且落在 `[tables_end, total_file_size)` 内；
6. `entry_offset` 必须 4 字节对齐，且位于某个带 `X` 权限段的文件数据区间内（禁止落在 BSS 尾区）。

---

## 4. 重定位表（每条 16 字节，`<IIQ`）

| 字段 | 类型 | 说明 |
|---|---|---|
| `dest_offset` | `uint32` | 需修补的 64 位指针在镜像中的偏移（8 字节对齐，必须位于可写 `W` 段的文件区间内，且去重） |
| `reloc_type` | `uint32` | 仅允许 `1`（`R_AARCH64_RELATIVE`：`*(uint64*)(base + dest_offset) = base + target_offset`） |
| `target_offset` | `uint64` | 相对加载基址的目标偏移（必须落在 `[0, loaded_image_size)` 可读段内） |
