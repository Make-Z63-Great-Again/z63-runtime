# Z63RT 插件清单

本地发布构建只包含五个已选定的正式插件。每个插件仍需在目标机身上逐项验收，构建通过不代表已经完成真机验证。

| 模块 | 卡上文件 | 用途 |
|---|---|---|
| video_orient | video_orient.zmod | 竖拍视频方向与旋转元数据 |
| shutter_sound | shutter_sound.zmod | 自定义快门声音 |
| grid_unlock | grid_unlock.zmod | 取景网格线选项 |
| lang_switch | lang_switch.zmod | 36 种语言解锁和切换 |
| qr_scan | qr_scan.zmod | 取景扫码和结果提示 |

本仓库只保留上述五个插件。诊断和实验插件没有放入新仓库。

普通构建不会自动带入额外字体资源。字体机制见 docs/font.md。
