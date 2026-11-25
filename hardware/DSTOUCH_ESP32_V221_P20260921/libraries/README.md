# 工程本地库

本工程使用 KiCad 10.0.3 制作，建议使用该版本或更新的稳定版本打开工程目录中的 .kicad_pro 文件。项目库表使用 ${KIPRJMOD}，复制工程时请保留 libraries、fp-lib-table 和 sym-lib-table。

| 库名称 | 项目内位置 | 内容 |
| --- | --- | --- |
| Library | Library.pretty | 本工程使用的 7 种自定义封装 |
| Button_Switch_SMD | Button_Switch_SMD.pretty | 本工程使用的按钮封装 |
| library | library.kicad_sym | 本工程使用的 7 类符号 |

符号与自定义封装来自本项目原工程库。按钮封装 `Button_Switch_SMD.pretty/SW_SPST_TS-1088-xR020.kicad_mod` 来自 KiCad 社区的 [kicad-footprints 10.0.3](https://gitlab.com/kicad/libraries/kicad-footprints/-/blob/10.0.3/Button_Switch_SMD.pretty/SW_SPST_TS-1088-xR020.kicad_mod)。本工程移除了该封装的外部 3D 模型引用。

该按钮封装沿用 [CC-BY-SA-4.0](https://creativecommons.org/licenses/by-sa/4.0/deed.zh-hans) 及 KiCad 的设计例外。使用该封装设计电路板时，可为板卡设计选择单独的许可证。重新分发封装库时，保留[随附的 KiCad 库许可及例外原文](kicad_footprints_license.txt)。

J2 对应的 `PinHeader_1x04_P1.27mm_Vertical` 排针有意不装，工程中已标记为不装配并排除在 BOM 和元件位置文件之外。PCB 焊盘、原理图符号和本地封装定义均保留；不装配设置仅作用于本工程中的 J2，不改变库内通用定义。

本工程不配置外部 3D 模型。PCB 和本地封装库均无 model 引用，复制工程无需准备 3D 模型文件。
