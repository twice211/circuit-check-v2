# 5510 触控芯片 ID：一次性诊断

这是单独的 ID 固件，不是普通电压固件，也不验证触控坐标。适用于用户提供原厂手写固件实际所配的探索者 F407 与 800×480/NT35510 屏组合。不要换屏、改跳帽、接触控引脚或带电插拔。从板上拔掉外接探针及外围实验接线，保留原配屏、供电及下载器。先前正常的工程固件保留待恢复。

1. 将 `CircuitCheck-Stock5510-TouchID-ONLY.hex` 烧录到同一块板。初次启动只检查屏幕；不匹配时触控线不初始化，USART1 会报 `LCD MISMATCH`。
2. 屏上有 `LCD 5510 / 800 x 480` 时，松开所有按键，再单独按 **KEY0 约 2 秒后松手**。不需要按屏幕；松手后才探测。
3. 把结果页拍下来。若见 `ID READ TWICE / MATCH`，请保留两行 HEX；ASCII 的点仅代表不可打印字节。 `BUS NOT IDLE`、`NO ACK`、`I2C ERROR` 或 `MISMATCH` 都是实际可报告的结果，不证明触控芯片坏了。无复位的被动启动不一定获得应答。不要更换引脚、不要尝试其他地址。
4. 一次尝试后两根线都已回输入，无需按键停止。退出时可恢复原工程的正常固件。只有通过真实上板回报，才能确认触控 ID；匹配还不足以证明触控坐标或交互正确。

## 为什么是这两根线

用户提供的原厂手写样例 `atk_f407.hex` 的 ARM 代码读循环在 `0x080070f0` 附近：`0x40020400` 的 bit 0 是 PB0 时钟，`0x40021400` 的 bit 11 是 PF11 数据。Goodix 探测在 `0x08007a98` 指向产品 ID `0x8140`，`0x08007b54` 发送的地址字节为 `0x28/0x29`（7 位 `0x14`）。厂商 V2.0 和 V3.4 板图给出相同的 MCU 接线；MD0430 触控部分与 LCD 控制器分离。LCD 5510 型号不是触控芯片型号。

这份固件只使能 PB0/PF11 的开漏驱动，先验证总线上拉稳定；仅用固定的 `0x14` 地址选择 `0x8140` 指针并读取四字节，正常应答才做第二次同样操作。无其他地址扫描、触控配置写、坐标状态清零、PC13 复位或 PB1 中断驱动，也无 ADC/INA226/EC200U/云平台功能。与原厂样例相比范围更小。

- [正点原子探索者 F407 V2 资料页](https://www.openedv.com/docs/old-products/Old%20information/zdyz_stm32f407_explorer.html)
- [正点原子原始 V2.0 原理图第 2 页（第三方镜像）](https://gaoyichao.com/Xiaotu/resource/refs/%E6%8E%A2%E7%B4%A2%E8%80%85%E5%8E%9F%E7%90%86%E5%9B%BE.pdf#page=2)
- [正点原子 4.3 寸 800×480 TFTLCD 官方资料](https://www.openedv.com/docs/modules/lcd/4.3-TFT%20LCD-800480.html)

## 构建验证

`python3 firmware/phase1/gcc/build.py --mode stock5510-id --touch-profile stock-5510-id-only --out-dir <输出目录>`

独立云端 ARM GCC 构建：Flash 43,964 B（HEX 有效数据 43,908 B），RAM 5,452 B。镜像地址为 `0x08000000–0x0800ABBB`，不涉及 STM32F407 的扇区 4。继承 Newlib 裸机系统调用桩提示。主机测试执行合成总线序列，不将软件测试当实测。
