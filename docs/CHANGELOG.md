# 修改记录

## 阶段 1：云端复现与 PA5 专项诊断（待实板验收）

- 继承 `main` 基线 `477a935ee27f51ed9df175f14757c382cd4213b9`。不替换 Keil 工程、HAL/CMSIS、LCD 驱动或 EC200U 工程。
- GCC 构建保留原有入口、默认行为与默认产物名，新增独立的双路、仅 PA5、仅 PA4 诊断构建，以及 VREF+ 与平均次数配置。
- 不增加原本已有的 480 周期采样、首样丢弃或 10 次平均。诊断串口提供按通道的丢弃首样、保留样本、统计值和时间戳；不把低电平当作断线检测。
- 离线分析与模型均为软件工具，不接触串口或硬件。现有 341 mV 尖峰与连续 10 分钟运行仍待用户实测。

### 本轮软件验证

- 原脚本在中文工程路径写 ASCII 链接响应文件会失败；改为从输出目录链接并在响应文件使用对象文件名，不改原 Keil 文件。含中文、空格和逗号的路径用实际 GCC 复测通过。
- 原版、常规版、双路诊断、仅 PA5、仅 PA4 均编译并输出 HEX、ELF、MAP。常规版 HEX 与**同一 Linux 工具链重编**的原版逐字节相同，不是说它与历史 HEX 相同。诊断版中最大 Flash 地址跨度为 64,264 字节（双路），末地址 0x0800FB07。各交付件主 SRAM 含堆栈预留为 9,656 字节。本次镜像均未触及 0x08010000；换参数或编译器后重新核对地址。
- 固件入口模拟和离线 CSV 合计 13 项测试通过。PA5 电路模型 4 项测试通过，包含 ngspice 开关 RC 仿真。模拟输入只能证明程序处理与模型计算，不能判定尖峰根因。

## 阶段 2：单个已知分压夹具样例

- 独立 `fixture` 构建增加三态判断：正常、疑似红路开路、需复测。连续三帧确认，任一通道无效或读数脱离范围就清除旧状态。原阶段 1 测量和诊断路径不变。
- 已有实板数据只用于离线回放：三份记录各有两帧为初始确认等待，之后分别得到 152 帧正常、61 和 498 帧疑似开路。适用条件及测试边界见 [样例说明](PHASE2_FIXTURE.md)。
- 既有普通、双路、仅 PA5 和仅 PA4 四种 HEX，使用同一工具链重新构建后均与阶段 1 发布件逐字节一致。新样例尚未上板；其余四类故障未做。

### P0: separate simple divider image (software-tested only)

- Optional `--mode resistance --simple-ohm`; preserves the original image,
  wiring rules, STM32F407 ADC/LCD and whole main branch.
- Passive divider ratio, per-channel sample median and three-observation
  rolling median; rough/noisy readings are distinguished from invalid ones.
  ARM GCC compilation, HEX checks and synthetic regressions are not real
  hardware acceptance.
