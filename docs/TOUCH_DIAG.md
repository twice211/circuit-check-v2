# 探索者 V3.4 + ATK-MD0430 V1.7 电容屏：独立触控自检

**未上板，非 S2 主固件。型号和装配不明时不要烧录或解锁。** 本程序只测试屏幕，不测电压、不接负载，不配置 ADC、INA226、EC200U 或云端。屏幕尺寸或显示 ID 不能证明触控芯片型号；请先在 S2 电压页按 KEY0 打开菜单，查看顶栏 LCD ID，无须为了看 ID 再刷触控版，再按下文核对实物。屏幕不匹配时继续用按键，不影响测压。

## 先确认，再测试

1. 仅适用于主板丝印 **EXPLORER V3.4 / STM32F407ZGT6**、原配 34 针 FSMC 接口 **ATK-MD0430 V1.7 电容触摸版**，且能确认触摸用的是对应 GT 系列、触摸线为 3.3 V 开漏总线。不是 RGB、阻性触摸版或未知改版。若只有“4.3 寸”这一信息，先停；能看见的背板丝印、型号贴纸或购入时模组资料即可用于复核，无需撬开或拔排线。**不要另接杜邦线，不要改跳帽或焊电阻**。
2. 保留原 HEX。由操作者给所有设备断电，断开表笔、外接模块和排针连线；只留原装屏、开发板必需供电与原有下载/调试串口。核实没有其他电路驱动下表网络。烧录独立测试文件 `CircuitCheck-TouchDiag-E34-MD0430-CT-LOCKED.hex` 会替换当前程序；先核对自有引导和分区，勿整片擦除。USART1 115200 8N1 文本接收，关闭自动发送。
3. 先松开全部按键。显示 ID 必须为 0x5510 或 0x9806，横屏 800×480；有其他 ID 则串口提示 UNSUPPORTED，触摸线不启用。候选正确时出现 LOCKED。**只在上面的实物确认成立后**，松开全部按键 100 ms，单独按住 KEY0 约 1.5 秒再松开。开机就按住、按组合键均不放行。KEY2 可在坐标页停用触控；重新上电恢复锁定。
4. 串口查看 ADDR 和 ID_HEX，屏上查看 ID。若提示 BUS LOW、NO ACK、UNSUPPORTED ID、BUS / ID ERROR、BAD REPORT、I2C ERROR，停测并保留启动日志。程序不会拉复位线、强制改地址或写配置；某些模组需要指定复位时序才能应答，**NO ACK 不证明没有触摸或屏幕损坏**。此时只需给出屏幕版本与启动行，无须尝试短接引脚。
5. 依次轻触左上 1、右上 2、左下 3、右下 4、中心 5。每次按下出现 DOWN，松手才有一次 TAP+UP，对应按钮变绿。再长按中心约 1 秒，确认仅一次 HOLD，松手 UP；拖出按钮后松开不应点击。多指、越界或触点中断应取消，不代替松手。检查端点方向和四角位置，不以五点变绿代替精度校准。保留串口和屏幕照片。结束后按 KEY2，断电，按原接线和原程序恢复。
6. 只在上述触控动作由操作者实际复核后，再考虑集成；本版没有量程切换。若坐标镜像、某一轴反向或四角不一致，保留每点 rx/ry 与屏上 X/Y，不改传感器配置。

## 线路与依据

[正点原子探索者 V3 资料页](https://www.openedv.com/docs/boards/stm32/zdyz_stm32f407_explorerV3.html)；[原厂 4.3 寸 TFTLCD](https://www.openedv.com/docs/modules/lcd/4.3-TFT%20LCD-800480.html)。以下为实读的正点原子资料盘[第三方镜像，固定提交 0bf0f11](https://github.com/Limitlloss/STM32F407_Explore_Files/tree/0bf0f112e680862880a09b35b693ca7cbcef2af6)，并非原厂托管。用镜像 Git 对象哈希核验下载内容，不能据此证明用户手中板卡的版本。

- 3，原理图：EXPLORER_V3.4.pdf 第 2、3 页，2023-05-25；ATK-MD0430 V1.7.pdf 第 1 页，2022-05-19。按原图在 TFTLCD 接口逐针核对。电容版 R3/R5/R8/R10 是选择路径，R11 和 R12 各 4.7 kΩ 拉到 3.3 V；屏上另画了电阻触摸支路，图纸本身不等同于具体装配。28 针为背光供电 5 V，**不是触摸逻辑电源**。
- 4，程序源码 / 2，标准例程-HAL库版本 / 实验28 触摸屏实验 / Drivers/BSP：TOUCH 下 ctiic.h、gt9xxx.h、gt9xxx.c、touch.c 与上述网名、GT 寄存器、横屏关系交叉核对。LCD/lcd.c 和 lcd.h 与本项目 phase1 文件逐字节相同。保持本仓库原 LCD 驱动；新诊断逻辑独立实现，不复制或附带未确认再分发许可的外部例程和图纸。
- [Linux Goodix 设备树绑定](https://github.com/torvalds/linux/blob/master/Documentation/devicetree/bindings/input/touchscreen/goodix.yaml)列出两个可选 7 位地址；[驱动寄存器定义](https://github.com/torvalds/linux/blob/master/drivers/input/touchscreen/goodix.h)。原实验的写读字节 0x28/0x29 对应 7 位地址 0x14。

| 网络 | 核对结果 | 本版行为 |
|---|---|---|
| TFTLCD 34 / T_SCK，屏 T_CLK | PB0 → R8 → CT_SCL | 解锁后只用开漏，无内部上拉 |
| TFTLCD 30 / T_MOSI | PF11 → R5 → CT_SDA | 同上；不与 PF12 混淆 |
| TFTLCD 31 / T_PEN | PB1 → R3 → CT_INT | 不配置、不主动驱动 |
| TFTLCD 33 / T_CS | PC13 → R10 → CT_RST | 不配置、不主动驱动 |
| TFTLCD 29 / T_MISO | PB2 兼 BOOT1 | 不使用，不调整启动配置 |
| LCD | PD0/1/4/5/8/9/10/14/15、PE7–15、PF12、PG12、PB15 | 原驱动；与 PB0/PF11 不重合 |
| 按键、蜂鸣器 | PE4/3/2 为 KEY0/1/2，PF8 为 BEEP | 仅按键输入；不启用蜂鸣器 |
| ADC、串口 | PA4/5；PA9/10 为 USART1，PA2/3 为 USART2 | 仅 USART1 调试；不涉及 P11 的 ADC–TPAD |
| 板载 I²C | P9-1=PB9/SDA、P9-2=PB8/SCL，与板载器件共用 | 与本触控线不同，不配置或探测该总线 |

## 协议与判据

解锁后先检查两线空闲，再用 PB0、PF11 开漏通信。只读 0x8140 的 4 字节产品 ID，首选 0x14，**只在初始地址明确 NACK** 时尝试 0x5D 一次，不扫描总线。两次一致且符合实验28判定的 911（带零终止）、9147、1158 或 9271 才放行；沿用实际 ID 字节，不把 1158 硬等同于某个销售型号。未知 ID 不写任何配置。读寄存器仍需发地址指针，不是无源监听。

坐标阶段读取 0x814E 状态和单指 0x8150 起四字节，再仅向 0x814E 写零确认已取走的就绪报告，不作软件复位、不写配置表。不扫描其他地址，不写 Flash。以 480×800 原始纵向坐标为候选，用零基 (799−ry, rx) 映射横屏，范围外不夹紧。连续按住 700 ms 判长按；短于 20 ms、移出目标、多指及有效触点报告中断超过 250 ms 不作点击。这些都是软件初值，非触控采样率或实测响应保证。

## 复现与验证

```sh
python3 firmware/phase1/gcc/build.py --mode touchdiag --touch-profile explorer34-md0430v17-ct
python3 -m unittest discover -s tests -v
```

独立模式以 6784cc2 为基线，不改 Keil 目标、原 LCD 驱动及测量入口。ARM GCC 14.2.1；历史 5 个 HEX（normal、dual、pa4、pa5、fixture）逐字节相同。保留 Newlib 五项桩告警（_close、_fstat、_isatty、_lseek、_read）及首个 LOAD 段 RWE。主机合成测试覆盖：强制 profile、上电按住、多键与时钟回卷、双读 ID 与不匹配、两地址、总线低电平、逐位收发、空帧与报告确认、四角中心、长按、拖出、异常和丢失。软件验证不是硬件验收；未用实板验证电平、传输时序、识别结果或方向，未用 Keil 构建。此项为数字接口自检，不涉及新的模拟测量前端。
