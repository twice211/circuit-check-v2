# 电路智检 V2.0

触摸联测候选：见 [S2 电压+触摸](docs/SPRINT_LOCAL_TOUCH.md)。只适用确认的 5510/GT911 组合；普通 S2 不变。

本机联测：见 [STM32 本机版 S2](docs/SPRINT_LOCAL.md)。只需一份固件即可联测双路电压、LCD、按键和串口；尚未上板，不含联网或其他测量档。

STM32F407 探索者上的共地低压双表笔电压表。PA5 接红笔，PA4 接黑笔。LCD 显示两路电压和带符号差值，串口输出采样记录。

## 当前状态

阶段 2 首个已知分压夹具样例见 [样例说明与演示](docs/PHASE2_FIXTURE.md)。阶段 1 的拔线实测已归档；10 分钟稳定性仍标为未测。

阶段 1 已完成双表笔接地、同点、正反接和万用表对照。历史单拔 PA5 曾出现 341 mV 尖峰；近期 62.5 秒复测未复现，10 分钟连续运行未测。EC200U 独立固件已验证模拟数据自主上传，实际测量数据尚未上云。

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

## 阶段 1 云端构建与 PA5 诊断

从仓库根目录运行。依赖 Python 3、Arm GNU Toolchain（含 Newlib Nano、`arm-none-eabi-size` 和 `arm-none-eabi-objcopy`）。编译前将示例的 3300 换成万用表量得的 VREF+（mV）；未测量只能用于复现默认构建。

```sh
python3 firmware/phase1/gcc/build.py
python3 firmware/phase1/gcc/build.py --mode dual --vref-mv 3300 --samples 10
python3 firmware/phase1/gcc/build.py --mode pa5 --vref-mv 3300 --samples 10
python3 firmware/phase1/gcc/build.py --mode pa4 --vref-mv 3300 --samples 10
```

无参数编译保留原文本输出和文件名。三个诊断版本使用单独输出目录、CSV 串口格式（115200，8N1）与固件名。单路版不转换另一通道、不输出差值；它用于判断换通道是否与尖峰有关，不能替代双路验收。

用户保存串口 CSV 后，再离线检查。拔线和持续运行请分别保存独立文件；第二条命令用于固定接线的双路连续记录，不依赖电脑估算的帧率。

```sh
python3 tools/analyze_phase1.py red-unplugged.csv --unplugged pa5
python3 tools/analyze_phase1.py dual-fixed.csv --require-600s
```

- [接线与 PA5 排查](docs/HARDWARE.md) · [测试记录](docs/TEST_RECORD.md)
- [项目状态](docs/PROJECT_STATUS.md) · [修改记录](docs/CHANGELOG.md) · [开发路线](docs/ROADMAP.md)

只有用户执行硬件操作和确认验收。请勿将旧版 `hex/`、本轮 GCC 产物、Keil 构建和实板结果混为一谈。

### 竞赛收尾候选（不代替稳定版本）
[触摸测压＋EC200U 真实 ADC 上报候选：接线、扇区、构建、验收](docs/COMPETITION_DELIVERY.md)。仅完成云端软件测试；涂鸦实际收数须对照实板证明。
