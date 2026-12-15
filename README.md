# 电路智检 V2.0

STM32F407 探索者上的共地低压双表笔电压表。PA5 接红笔，PA4 接黑笔。LCD 显示两路电压和带符号差值，串口输出采样记录。

## 当前状态

阶段 1 已完成双表笔接地、同点、正反接和万用表对照。两路 470 kΩ 下拉后，单拔 PA5 仍出现过 341 mV 尖峰，10 分钟连续运行尚待测试。阶段 2 尚未开始。EC200U 独立固件已验证模拟数据自主上传，实际测量数据尚未上云。

## 工程入口

- [阶段 1 工程](firmware/phase1/)，Keil 工程在 Projects/MDK-ARM。VS Code 默认任务使用 ARM GCC。
- [独立 EC200U 上传示例](firmware/ec200u-demo/)，使用模拟数据。
- [烧录文件](hex/)。
- [项目状态和构建](docs/PROJECT_STATUS.md) · [验收记录](docs/TEST_RECORD.md)。
- [下拉图](docs/Dual-Probe-1M-Wiring.png) · [单拔 PA5](docs/PA5-Unplug-Complete.png) · [单拔 PA4](docs/PA4-Unplug-Complete.png)。图中是原方案 1 MΩ，当前实测双路用 470 kΩ。

Keil 已尝试构建，本机链接器报容量限制 L6047U。阶段 1 HEX 由 ARM GCC 构建。另机重编译须配置 ARM GNU Toolchain。测试只适用于共地、输入在实际 VREF+ 范围内的低压电路。

## 官方资料

- [正点原子探索者 V3](https://www.openedv.com/docs/boards/stm32/zdyz_stm32f407_explorerV3.html)
- [STM32F407 数据手册](https://www.st.com/resource/en/datasheet/stm32f407zg.pdf)
- [移远 UniKnect 官方仓库](https://github.com/quectel-develop/uniknect-micropython)
- [涂鸦 TuyaLink 文档](https://developer.tuya.com/cn/docs/iot/device-connection?id=Kb46bqq71kwtd)
- [嘉立创 EDA 网页版](https://pro.lceda.cn/editor)，具体工程未确认。
