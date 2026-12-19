# 字体扩展

font_ext 是一个运行时菜单模块，不是 Loader 的组成部分。它通过 Port 的字体绑定切换中文字体表，读取 NikonRuntime/data/font/cn_ext.hif，把简体中文字体库替换到机身的中文字体槽位，并支持恢复原厂指针。

真正执行字体表替换的是 ports/z6iii_c201/card_font_ext.inc。它会校验 HIF 头、字形尺寸、字库偏移和最大长度，再保存原厂指针后切换字体。五插件发布版不再带 font_ext 菜单模块，字体切换由 Port 初始化阶段直接完成。

因此，五插件发布组合里没有 font_ext。这不会改变 Loader 的加载过程，也不会自动加载 HIF。机身继续使用原厂字体表。若后续菜单文本需要原厂未覆盖的简体中文字符，应同时提供经过校验的 CN_EXT.HIF 并重新启用 font_ext，或者把字体切换作为 Port 的明确初始化功能。仅使用 ASCII、数字或原厂已有字形的五个插件不需要它。

当前构建已把经过校验的资源放在 resources/font/CN_EXT.HIF，并由 tools/card.py 复制到卡上的 NikonRuntime/DATA/FONT/CN_EXT.HIF。文件的 SHA-256 为 d9409188e49cd7de4886ef0acb1759d96d13b58f72e3f276140ac89feda12a4a。
