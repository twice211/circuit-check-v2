# 技术参考与复用边界

核对日期：2026-12-16。下列案例用于选方案，不将其指标记入电路智检实测，未复制任何第三方应用源码。

| 参考 | 查到的原理及限制 | 展示版采用的取舍 |
|---|---|---|
| [2019 电赛 C 题获奖队报告](https://cloud.tencent.com/developer/article/1813585) | 作者报告使用 STM32F103、AD5933 和 DDS 激励，测复阻抗及有限网络结构，和本机硬件不同。 | 参考其从已知标准件到有边界故障模型的验收方法；本周不宣称具备交流阻抗测量。 |
| [2023 电赛 J 题题面](https://nuedc.org/problems/2023_J%E9%A2%98_%E7%BA%BF%E8%B7%AF%E6%95%85%E9%9A%9C%E8%87%AA%E5%8A%A8%E6%A3%80%E6%B5%8B%E7%B3%BB%E7%BB%9F.pdf)与[学校获奖报道](https://www.zzrvtc.edu.cn/_t91/2023/0829/c20a113520/page.htm) | 题面给定电气模型、故障组合和操作条件；校方报道证明获奖，不提供可复刻算法细节。 | 已知分压夹具只判有限状态，记录拒判和恢复；不宣称任意未知电路诊断。 |
| [STM32F1-open-source-multimeter](https://github.com/MartinD-CZ/STM32F1-open-source-multimeter) | 可访问，有硬件资料、测量固件和单独校准固件；仓库 [MIT](https://github.com/MartinD-CZ/STM32F1-open-source-multimeter/blob/master/LICENSE)。未在本项目硬件上复现。 | 参考将校准与测量分离；不移植 F1 驱动或双量程硬件。 |
| [stm32ComponentTester](https://github.com/mean00/stm32ComponentTester) | 可访问；含校准、采样、组件库、菜单和子模块。顶层许可说明 GPL v2／v2 或以后，不同依赖另有条款。 | 仅参考分测试路径的设计；不复制代码，不推断子模块或衍生许可。 |
| [LCR-meter-STM32-Bluepill](https://github.com/ZT-715/LCR-meter-STM32-Bluepill) | 可访问，有 Core/Drivers/Cube 配置；使用 Blue Pill 的 ADC 与外部信号源。根目录未找到整体许可；未复现其构建及实物。 | 只将 AC 测量和激励电路列入后续课题，无源码复制。 |
| [TI INA226 数据手册](https://www.ti.com/lit/ds/symlink/ina226.pdf) | 分流压和总线电压使用固定换算；有效电流／功率依赖已知的分流阻值及校准配置。 | 先读器件和原始量；未知分流不显示猜测电流，实物与仪表对照后再启用。 |
| [Quectel EC200U TCP/IP 指南](https://www.quectel.com/content/uploads/2024/02/Quectel_EC200UEG915U_Series_TCPIP_Application_Note_V1.1.pdf)及[赛事官方公告](https://forumschinese.quectel.com/t/topic/15738) | AT 数据链可做传输；官方要求使用移远硬件和物联网平台。平台授权、TLS 及设备映射须单独确认。 | USART 测量出口与平台传输分离；本机回放、历史日志、模拟数据与真实 4G 证据分开。 |
