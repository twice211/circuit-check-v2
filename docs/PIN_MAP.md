# 展示分支引脚现状

这里只列源码已经使用或明确保留的功能，不是任何其他板版号的插线图。接线前核对开发板丝印及原理图。

| 模块 | 目前核实的端口 | 使用状态与注意 |
|---|---|---|
| 双路 ADC | PA5（红，原记录 P8-26）、PA4（黑，原记录 P8-25） | 同板 GND；确认 P11 的 ADC–TPAD 已断开；PA4 不作地 |
| USART1 | PA9 TX、PA10 RX，AF7 | 原有串口诊断；开发分支可能在该口输出另一种格式 |
| EC200U 独立示例 | USART2 PA2 TX、PA3 RX，AF7 | 独立例程；不代表 ADC 固件已接通。外接前核实电平、交叉方向和共地 |
| FSMC LCD 控制及背光 | PD4 RD、PD5 WR、PG12 CS、PF12 RS、PB15 BL | 保留原厂逻辑，不复用 |
| FSMC LCD 数据 | PD0、PD1、PD8–PD10、PD14、PD15、PE7–PE15 | AF12；不复用 |
| LED | PF9、PF10 | 原板载指示灯 |
| 板载按键 | 现有 KEY BSP：PE4、PE3、PE2 | 用于独立按键菜单测试；不用于驱动被测件 |
| INA226 与触摸 | 模块及屏幕实物待核 | 项目各自独立验证并记录最终选择，不按屏幕尺寸猜控制器或套用 I²C 接口 |

代码依据：[USART 驱动](../firmware/phase1/Drivers/SYSTEM/usart/usart.h)、[LCD 引脚](../firmware/phase1/Drivers/BSP/LCD/lcd.h)及 [FSMC 初始化](../firmware/phase1/Drivers/BSP/LCD/lcd.c)、[调制解调器示例](../firmware/ec200u-demo/User/main.c)、[板载按键定义](../firmware/ec200u-demo/Drivers/BSP/KEY/key.h)。[正点原子官方资料入口](https://www.openedv.com/docs/boards/stm32/zdyz_stm32f407_explorerV3.html)提供对应板卡资料。
