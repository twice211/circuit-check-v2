# 探索者 F407｜LCD 与按键独立自检

**这里只测三颗实体键和原有 LCD 的显示路径，不测触摸，也不测电路。** 软件编译和模拟检查已完成，按键极性、显示效果与实际模组仍待实板核对。要演示电压或分压夹具时，继续用相应测量固件；不必为了查看屏幕型号先换固件。

## 最快确认屏幕的方法

1. 已在用本仓库原 LCD 驱动时，可先看上电串口的 `LCD ID:` 行（USART1，115200，8N1）。这是**显示控制器**识别结果，有些编号经过驱动转换，不是触控芯片 ID；屏幕尺寸、横屏分辨率也不足以确定触控型号。
2. 已知是正点原子探索者 F407 原配 4.3 英寸屏。请在断电下拍主板型号与版本、屏背贴纸及 PCB 型号/版本、可见的触摸排线和芯片丝印、屏与主板的接口及方向。看不见就先给模组料号或配套资料，不撬屏、不剥胶、不带电拔插。
3. 最有用的原厂文件是对应版本的主板原理图（历史记录提到 `EXPLORER_V3.4.pdf`）、屏模组原理图、同板同屏的触摸例程中 `TOUCH` 目录和对应控制器手册。待核实供电、SDA/SCL、INT/RST、上拉、复位和地址时序及引脚复用后，才单独验证触控身份和坐标。**不盲扫地址、不切换猜测的 GPIO、不写触控配置。**

依据：[正点原子探索者 V3 资料页](https://www.openedv.com/docs/boards/stm32/zdyz_stm32f407_explorerV3.html)、[屏幕产品目录](https://www.openedv.com/docs/modules/lcd/index.html)、[4.3 英寸 TFTLCD 模组资料页](https://www.openedv.com/docs/modules/lcd/4.3-TFT%20LCD-800480.html)。[厂商触摸屏教程 §35.1](https://www.openedv.com/thread-354768-1-1.html)列举的 4.3 英寸 TFTLCD 控制器有 GT9147、GT917S、GT911、GT1151、GT9271 等；该教程的**主板是 H562**，这里只用于说明模组有多个版本，不把其中的 MCU 接线套到 F407。

## 可选的按键自检

仅在需要核验实体键时由使用者自行烧录。先保留可恢复的原测量 HEX，断开被测电路和外设，确认开发板是对应的探索者 F407、按键引脚没有被外部器件驱动，保留原配 LCD。不要更改 PA5 跳帽或额外接线。自检与原程序占同一 Flash 起始位置，**不是追加插件**。烧录前核对所选镜像、器件、擦除覆盖范围；不要整片擦除。若有自定义引导程序或 Flash 分区不符，先停下核对。

| 操作 | 预期现象 |
|---|---|
| 所有键松开后上电 | 显示 `KEY TEST / TOUCH OFF / 4G OFF` 和 LCD ID、宽高。首项高亮，底部 `ALL LOCKED / NO MEASUREMENT`。串口有一条 `KEYMENU` 状态行；`DRAWN` 只代表软件执行了绘制，不代表屏幕已经点亮。 |
| KEY0 按下再松开 | 高亮后移一格，按住不连跳；8 项循环。 |
| KEY1 按下再松开 | 显示当前项锁定原因，再按返回。没有数值、校准、档位开关或电激励。 |
| KEY2 按下再松开 | 回到首项并清除详情。 |
| 同时按两键或开机就按住 | 不触发，全部松开再单按。 |

拍下含 ID 和宽高的首页、三键结果即可。若出现白屏/花屏或 `UNSUPPORTED_SIZE`，停止自检，记录串口启动行和硬件型号；不要通过随机换接引脚排查。确认后按原来方式恢复测量固件。界面中的 OFF 指本程序**没有启用**这些功能，不代表外部模组物理断电。

## 引脚核对

| 功能 | 当前工程引脚及处理 |
|---|---|
| KEY0 / KEY1 / KEY2 | PE4 / PE3 / PE2，上拉输入、低有效。见仓库内正点原子 [key.h](../firmware/ec200u-demo/Drivers/BSP/KEY/key.h) 与 [key.c](../firmware/ec200u-demo/Drivers/BSP/KEY/key.c)。PA0 的 WK_UP 不启用。按键仍需核对实板。 |
| LCD 并口 | [lcd.h](../firmware/phase1/Drivers/BSP/LCD/lcd.h) 和 [lcd.c](../firmware/phase1/Drivers/BSP/LCD/lcd.c)：数据 PD0/1/8/9/10/14/15、PE7–15，读写 PD4/5，片选 PG12，RS 为 PF12，背光 PB15。现有配置不占 PE2–4。 |
| GPIO 复用 | [ST DS8626，第 49、68 页](https://www.st.com/resource/en/datasheet/stm32f407zg.pdf)：PE2–4 也可复用作同步跟踪和 FSMC A23/A19/A20，PE4 还可作摄像头 D4。不能同时开这些功能或接外部驱动。显示当前使用的是 A6，而不是这些地址线。 |
| 采样与通信 | [原采样入口](../firmware/phase1/User/main.c) 的 PA5、PA4 不配置、不采样。沿用原 USART1 PA9/10 输出启动信息；[EC200U 示例](../firmware/ec200u-demo/User/main.c) 的 USART2 PA2/3 不初始化，不发 AT 指令。未配置 INA226 或触控总线。 |
| 触摸 | P11 的 ADC–TPAD 是板上既有共享链路，不能据此推断屏幕触控脚。仓库没有可核实此实物版本的屏幕触控引脚表。 |

## 软件复核

在仓库根目录运行，ARM GCC 工具链已在 PATH 中：

```sh
python3 firmware/phase1/gcc/build.py --mode keymenu
python3 -m unittest tests.firmware.test_keymenu -v
```

输出 `firmware/phase1/Output/GCC/keymenu/CircuitCheck-KeyMenu.{hex,elf,map}`。这是独立 GCC 入口；不改原 Keil 目标及 LCD 驱动，不接受 ADC 选项。输入用 SysTick 计时消抖 25 ms，不等待按键释放；两次轮询间隔大于 10 ms 时要求重新稳定松开，避免把阻塞时间当作有效按压。LCD 初始绘制、局部刷新和启动串口仍是原驱动同步调用，不代表整机实时性已验证。

主机测试使用合成 GPIO、时间和显示缓冲，覆盖按住开机、抖动、组合键、长按、计数回绕、长间隔、8 项锁定与回到首页像素一致性。320×240、480×272、480×320、800×480 是布局测试尺寸，240×320 走拒绝分支。示例预览使用虚构的 `0xABCD` 和原工程字模，不是实拍，也不证明某一模组可用。
