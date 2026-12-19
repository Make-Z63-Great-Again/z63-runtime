# z63-runtime

Nikon Z6III C2.01 卡载运行时。目标为 [Z63-Ultra-Loader v0.1.0](https://github.com/Make-Z63-Great-Again/Z63-Ultra-Loader/releases/tag/v0.1.0)。仓库只构建卡上的 BOOT、C2.01 Port 和 ZMOD 插件。构建不需要原厂固件、密钥或另一个仓库。

> [!IMPORTANT]
> 使用前请确保机内已经安装 [Make-Z63-Great-Again/Z63-Ultra-Loader](https://github.com/Make-Z63-Great-Again/Z63-Ultra-Loader) 底座。本仓库的 BOOT 已针对该底座适配。Z63-Ultra 主线的 BOOT 也依赖同一底座，因此安装底座不会妨碍切换到主线项目。切换时只需要更换存储卡上的 Runtime 和插件文件。
>
> Release 附件或仓库本地的 card_file 目录可以直接复制到 SD 卡或 CFB 卡根目录。也可以按本文档自行编译。

> [!important]
> 确保机内已安装 [Make-Z63-Great-Again/Z63-Ultra-Loader](https://github.com/Make-Z63-Great-Again/Z63-Ultra-Loader) 底座，本仓库已对该底座进行适配，同时 Z63-Ultra 项目主线的 boot.bin 也依赖该底座，因此安装该底座使用本项目不会影响到您切换到主线项目，只需要更换存储卡内的插件文件即可。
> 安装完成后，将 release（或者 /card_file/*）中的文件拷贝到存储卡（SD卡或者CFB卡均可）根目录即可，您亦可自行编译。
> 打开相机后，在 `我的菜单` 最下方有 `Z63RT` 选项，出现该选项说明加载成功。
> 1. 快门声
> 将 WAV 文件保存至 NikonRuntime/DATA/shutter_sound/ 下，然后在 `设定菜单 > 照相机声音 > 类型` 下选择自己存入的文件名即可。编译后默认提供一个“哈基米”音频。
> 2. 网格解锁
> 照片模式：在 `自定义设定菜单 > d 拍摄/显示 > d17 网格类型` 下可以选择全部相机内置的网格，例如只给视频模式提供的 `2.35:1`，让你拍照也有电影感。
> 视频模式：在 `自定义设定菜单 > g 视频 > g16 网格类型` 下全部解锁
> 3. 语言切换
> 在 `设定菜单 > 语言（Language）` 下可以选择机内全部的语言选项。
> 4. 竖拍方向
> 在 `Z63RT` 中可以配置竖拍方向信息的写入规则。
> 5. 二维码扫描
> 默认关闭，需要到 `Z63RT` 中开启，开启后进入照片取景后面对二维码，取景框左上角会显示扫描结果。

## 构建

需要 Python 3.11+、GNU Make、主机 C 编译器，以及可执行的 clang 和 ld.lld。macOS 使用 Homebrew 时可将 LLVM 和 LLD 的 bin 目录加入 PATH。迁移验收使用 LLVM 22。

```sh
make -j4
make test
```

| 命令 | 结果 |
|---|---|
| `make boot` | 生成 `build/dist/FENESTRA/BOOT.BIN` |
| `make port` | 生成 `build/dist/ports/z6iii-c201.port` |
| `make plugins` | 生成 `build/dist/modules/` 下的五个正式插件 |
| `make card` | 在 `build/card/` 重建包含所选插件的目录 |
| `make test` | 构建并执行主机测试、容器校验和启动参数检查 |

默认卡目录包含竖拍方向、快门声音、网格解锁、语言切换和二维码扫描。选择其他组合时使用[插件清单](plugins/README.md)中的名称，不带扩展名。例如只选择语言与网格功能时运行以下命令。

```sh
make card MODULES="video_orient shutter_sound grid_unlock lang_switch qr_scan"
```

`make card` 会重新生成本地暂存目录。不要将 BUILD 指向实体卡。复制前备份已有的同名文件。NikonRuntime 和 Fenestra 共用一处 BOOT 入口，替换该文件会切换本次启动的运行时。

## 卡目录及启动

```text
FENESTRA/BOOT.BIN
NikonRuntime/ports/Z6III-C201.PORT
NikonRuntime/autoload.txt
NikonRuntime/TRACE.ON
NikonRuntime/DATA/FONT/CN_EXT.HIF
NikonRuntime/modules/video_orient.zmod
NikonRuntime/modules/shutter_sound.zmod
NikonRuntime/modules/grid_unlock.zmod
NikonRuntime/modules/lang_switch.zmod
NikonRuntime/modules/qr_scan.zmod
```

1. Loader 选择启动盘，并按 ABI 3 调用 [boot/entry.c](boot/entry.c)。BOOT 是 FNB3/FPI1 格式，直接包含 [Runtime](runtime/entry.c)。无需另配 RUNTIME.BIN、MENU25.ON 或旧版 EG 引导器。
2. BOOT 检查交接参数、原厂服务入口、Loader 的 7,208 字节代码摘要和页表状态。当前只接受已验证的 v0.1.0 构建。相同 ABI 的其他 Loader 构建也可能因代码摘要不同而退出。关机取消信号和挂载状态只在入口调用期间读取。
3. 从同一盘加载 ports/Z6III-C201.PORT。Port 提供菜单、取景、文件、任务等平台服务，并在初始化阶段尝试加载 DATA/FONT/CN_EXT.HIF。Runtime 根据 autoload.txt 依次校验模块身份和能力。启动清单只包含五个正式插件，卡上不应残留旧的实验模块。切换组合时应同步整个 modules 目录，清理不再使用的旧副本。
4. [modules.def](configs/modules.def) 定义逻辑插件名和物理短文件名，避免不同文件系统分配不同别名。文件内容仍为 [ZMOD v1](plugins/ZMOD_FORMAT.md)。部分插件沿用旧运行时的数据、字体和声音资源。旧版 USB 调试的文件推送路径仍按原目录处理，不能用它直接替换新目录下的 Port 和插件。
5. 创建 `NikonRuntime/DISABLE` 可以阻止 Port 和插件启动。`TRACE.ON` 开启启动记录，输出到 `NikonRuntime/BOOT.LOG`。最新一行在表头之后，数值用十六进制表示。drive 为 41 或 42，分别表示 A 或 B。rc、failed 为零且 loaded 符合预期才表示加载成功。启动日志不记录关机是否完成。

## 迁移验证范围

- 主机测试覆盖 A/B 路径、非法盘符、短参数、错误 ABI、容器、权限和插件生命周期。C2.01 Port 和全部插件均已编译，部分功能仍为诊断用途。
- 使用 v0.1.0 对应的 EG 在 QEMU 虚拟 A 槽上验证默认组合。Runtime 读取一份独立 Port，三个插件成功、零失败。我的菜单增加至 25 行，关机进入 shutdown。
- 先前真机验证使用分离的适配层和 RUNTIME.BIN。本仓库的合并入口尚待真机冷启动、SD 卡和软关机唤醒复测。QEMU 的 shutdown 状态无法证明下一次唤醒正常。
- 迁移保留 [quirc 的许可](plugins/qr_scan/quirc/LICENSE)。本地审阅版本未为项目新增授权条款。

每次 make card 还会同步生成仓库根目录的 card_file/。该目录保持 SD 卡根目录布局，可以直接复制到 SD 卡。它包含本仓库生成的 FENESTRA/BOOT.BIN、C2.01 Port、五个插件、CN_EXT.HIF 和 HAJIMI.WAV。日志、相机运行后产生的配置文件和旧版未保留插件不会被构建过程伪造。
