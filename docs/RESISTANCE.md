# 电路智检｜固定量程电阻与通断粗筛（B/C 实验版）

**单独烧录 `CircuitCheck-P0-Resistance.hex`。不是原电压测量接线，不能接在运行中的电路上。** 已做 ARM GCC 交叉构建、合成测试和直流仿真；尚无本夹具实测，未完成标定或整机验收。下文的读数均为理论值或建议的复测目标。

## 1. 先搭好被动夹具

![电阻固定量程接线示意](RESISTANCE_WIRING.svg)

1. 断开板电源及所有外部供电，拆掉上次的 X/A 夹具、两只 470 kΩ 下拉和外接信号。被测件必须是**脱离其他电路、无外加电压、已放电的单只电阻**；开路、导线样本仅用于本夹具检查。不要接电池、电容、带电板、负电压、5 V 或市电。本版无过压保护和自动带电检测。1 kΩ 串阻不是允许误接外部电源的保护装置。
2. 核对 P11 的 ADC–TPAD 跳帽已断开，ADC/DAC 不被其他外设搭接，摄像头不要接 PA4；按实板和对应原理图复核 P6、P8、P11。先把万用表切至电压挡，确认板上 3V3、VREF+ 均约 3.3 V，彼此接近。不要将 VREF+ 当供电输出。**先不接 PA4/PA5**，断电搭分压网络，先装已知 10 kΩ 作 Rx。
3. 仅用本板 3V3 供电，共用本板 GND。上电用万用表核对 S、X 对地应约为 1.320 V、0.660 V，均须在 **0 V 至实测 VREF+** 内。偏差明显先断电查线，不要接 ADC 试错。断电后再接两路 1 kΩ 采样支路，移除并联万用表，确认固件和接线匹配后再上电。所有换线和更换被测件均先断电。

| 从 | 经 | 到 |
|---|---|---|
| 板上 3V3 | 10 kΩ 固定电阻，建议 1% | S |
| S | 10 kΩ 固定电阻，建议 1% | 板上 GND |
| S | **10 kΩ 精密 Rref（1% 或更好，脱离电路实测）** | X |
| X | 待测电阻 Rx | 板上 GND |
| S | 独立 1 kΩ 串阻 | PA4 黑笔，P8-25，ADC1_IN4 |
| X | 独立 1 kΩ 串阻 | PA5 红笔，P8-26，ADC1_IN5 |

- 共需 3 只 10 kΩ、2 只 1 kΩ，另备已知待测件。以实板丝印为准，**黑笔现在测 S，不是地**。不要把三只 10 kΩ 照旧串成一条链。
- 各接点均以板上 GND 为参考。电阻由夹具被动限流，PA4、PA5 仅测量，没有切换量程的 GPIO 或蜂鸣器控制。只要接着 3V3，**即使复位、停机或换固件，夹具仍会激励 Rx**。回到原测压功能前须断电拆除整套激励电路，恢复原夹具及两只下拉，换回对应 HEX。

## 2. 最快三组实测

只更换 **X 至 GND** 间的 Rx，不拔 S、X 两根采样线。每组从开机表头开始单独保存串口 CSV，115200、8N1，不加接收时间前缀。建议每组至少 32 帧（含开头 2 帧确认），另拍 LCD。若只来得及首次验证，优先发一组独立万用表确认的 10 kΩ 数据。

| 样本（均先断电再更换） | 理论 PA4/S | 理论 PA5/X | 固件稳定后的预期显示 |
|---|---:|---:|---|
| 已知 10 kΩ | 1.320 V | 0.660 V | `NO_CONT?`、约 10 kΩ |
| 仅取下 Rx：X 与地之间留空 | 1.650 V | 1.650 V | `OPEN?`，不显示数值 |
| 确认接线后仅用导线跨 **X 与 GND**，绝不短接电源 | 1.100 V | 约 0 V | `CONT?`，不显示虚假的 0 Ω |

之后回接 10 kΩ，确认数值恢复；再测 4.7 kΩ（1.231 / 0.394 V）、1 kΩ（1.134 / 0.103 V）、47 kΩ（1.517 / 1.251 V）及 220 kΩ（1.615 / 1.545 V，预期 `OVER`）。可加 240 Ω 作灰区样本。只要出现异常电压、输入超界或有外部电源，先断电检查固定电阻、共地、下拉、跳帽和探针，不靠改阈值凑结果。

### 建议验收与校准

- 先断电、脱离电路测量并记录三只分压电阻及各 Rx 的万用表读数。默认参考值 10000 Ω；实测 9900–10100 Ω 内可按最接近的整数欧姆传入 `--rref-ohm` 重新构建。输入的 `--vref-mv` 应是板上实测 VREF+；两项都不是自动校准值。所发 HEX 未按你的板子定标。
- 每组上电待前 2 帧 `WAIT` 后，建议至少连续 30 帧状态与样本相符，无 ADC 失败、断号、异常跳变或旧数值残留。以独立万用表测得的阻值比较中位数误差。**演示筛选目标**：4.7 kΩ、10 kΩ 不超过 5%；1 kΩ、47 kΩ 不超过 10%。这是待验证目标，不是精度承诺。记录每组最大、最小值和误差，若 10 kΩ 偏大而 4.7 kΩ 偏小，不要强行用一个系数拟合。
- 通断校准应另收集多轮短导线、已知低阻（例如 100、240、510 Ω）、1 kΩ 与开路数据，重插后复验。比较 `pa5_raw`、`pa4_raw - pa5_raw` 分布及峰峰值；若短线和已知低阻的实测分布有重叠，不作该档通断承诺。保留灰区，不把输出 `?` 当商用万用表通断阈值。未核实蜂鸣器引脚及低阻能力，当前静音。
- 现场记录可带上板号、跳帽状态、3V3/VREF+ 实测、Rref 实测、Rx 实测、各组原始 CSV 与 LCD 照片。原始记录由操作者保管，非必要不公开上传。

## 3. 读数与异常

沿用 ADC1、12 位、480 周期、PA5 后 PA4、每路丢首样后默认平均 10 次。两路是同帧顺序采样，不是同步采样。串口保留双路原始序列，`mode=RESISTANCE`，新增 `rref_ohm,rx_ohm,ohm_state`。原 `delta_mv` 仍是 **X − S**，通常为负；电阻公式分母恰好相反。用平均原码 s=PA4、x=PA5 算比值，避免把两个已取整的 mV 再相减：

```text
Rx = Rref × Vx / (Vs − Vx) = Rref × x / (s − x)
```

- 先验证 ADC 状态和量程：1250 ≤ s ≤ 2200、3890 ≤ 3s − x ≤ 4300、x ≤ s + 8。理想等阻、板压等于参考电压时，S 点电流平衡给出 3s − x ≈ 4096。该窗口只发现部分错接，**不能判断有无外部电源或证明接线正确**。
- 有效的两路各自保留码极差均须 ≤16 码。接着若 |s − x| ≤8，则只报疑似开路，不除以接近零的数；否则先以整数乘法比对量程，仅有效区内才除法并四舍五入至整数 Ω。参考值和 12 位输入均有界，32 位运算无溢出。
- 候选标签连续 3 帧一致，且两路均值没有偏离该轮首帧超过 16 码才显示。数据突变、状态改变或 ADC 出错立即清除旧阻值。所有边界都是工程试验初值，未通过实物校准。

| LCD / CSV | 解释 |
|---|---|
| `NO_CONT?` + 估计值 | 计算值 500 Ω 至 100 kΩ（含边界）。仅指不是低阻通路，不等于电流为零。推荐先试 1 kΩ 至 47 kΩ，边界附近可能跨挡。 |
| `CONT?` | 估计 ≤150 Ω，可能导通，也可能是 PA5 贴地或异常。不能区分 0 Ω 和很小的电阻。 |
| `GREY` | 150 Ω 与 500 Ω 之间，暂不判定。 |
| `OVER` | 估计高于 100 kΩ，且两路仍有可分辨差值。 |
| `OPEN?` | 疑似开路或极高阻，也可能采样点被接在一起。 |
| `WAIT` / `UNSTABLE` / `INVALID` | 等待 3 帧、保留码波动过大、ADC 失败或节点组合无效。先检查接线。 |

## 4. 为什么先用 10 kΩ

- 上侧两只 10 kΩ 的戴维南等效是 1.65 V 串 5 kΩ。开路时两个 ADC 最多约 1.65 V；理想导线短接 X 对地时，电流为 1.65 V / (5 kΩ + 10 kΩ) ≈ **110 µA**。这是正确接线下的标称值，不是故障保护额定值。量程取决于信号分离度，不能只看 ADC 位数。
- 若误保留两只 470 kΩ 且两根采样线各串 1 kΩ，理想直流下两路相同比例的衰减相消，但计算得到的是 **Rx ∥ 471 kΩ**。10 kΩ 会约为 9.792 kΩ；47 kΩ 约为 42.736 kΩ；开路约为 471 kΩ，可能误报超量程。单边保留或阻值不匹配时该简式也不成立，必须拆掉两只。
- 同一 ADC 的共同增益和稳定 VREF+ 在比值中一阶抵消；零偏、漏电、参考在两次转换间变化、串扰、触点、模拟地和并表负载不能抵消。参考阻误差近似按比例传递。1 kΩ 只串在采样支路，不串入 Rx；每 1 µA 输入电流可在该串阻上造成 1 mV 额外压降，且会加载夹具。
- S、X 理想开路时从 ADC 看入的源阻分别约 6 kΩ、16 kΩ（含 1 kΩ），都低于 [ST DS8626 Rev 12 表 67](https://www.st.com/resource/en/datasheet/stm32f407zg.pdf) 的 50 kΩ。表 68 的误差测试条件为 30 MHz、源阻小于 10 kΩ，本工程为 21 MHz，X 支路可能超过 10 kΩ，不能照搬其精度指标。

在上侧分压不变、参考为 3.300 V 时，1 码约 0.806 mV。下表只比较理论选型；**本固件只支持 10 kΩ 这一档**，不能直接替换参考电阻。

| Rref | X 对地短接电流 | 近零区约 Ω/码 | 47 kΩ 样本 s−x（码） | 100 kΩ 样本 s−x（码） |
|---|---:|---:|---:|---:|
| 2.4 kΩ | 223 µA | 3.61 | 90 | 46 |
| 4.7 kΩ | 170 µA | 4.74 | 170 | 88 |
| 10 kΩ | 110 µA | 7.32 | 330 | 178 |
| 20 kΩ | 66 µA | 12.21 | 569 | 328 |

4.7 kΩ 对低阻更敏感，但到 100 kΩ 时分母只剩约 88 码；取 10 kΩ 是在常见阻值、短接电流和中高阻分辨率之间折中。估计误差对 ADC 码扰动的一阶关系为
`δR/R ≈ δRref/Rref + δx/x − (δs−δx)/(s−x)`。近零和近开路两端误差容易放大。

**合成灵敏度算例，不是实测或最坏情况保证。** 三只 10 kΩ 取 ±1% 端点，固件仍按 10000 Ω，假设两路各叠加 ±5 码，再比较各端增加 ±1 µA 偏置的情况。公式算值在边界可能已被固件屏蔽；下面给的是数学误差，不代表都会显示。

| Rx | 不加输入漏电 | 再加每路 ±1 µA |
|---|---:|---:|
| 1 kΩ | −6.40% 至 +5.63% | −8.53% 至 +7.87% |
| 4.7 kΩ | −3.12% 至 +3.09% | −4.75% 至 +4.81% |
| 10 kΩ | −2.91% 至 +2.89% | −4.81% 至 +5.05% |
| 47 kΩ | −4.32% 至 +4.62% | −8.51% 至 +9.92% |
| 100 kΩ | −6.68% 至 +7.71% | −13.66% 至 +18.42% |

## 5. 复现与日志复核

在仓库根目录运行。默认 `normal`、`dual`、`pa5`、`pa4`、`fixture` 各模式不自动切换到本夹具。输出位于 `firmware/phase1/Output/GCC/resistance/`。

```sh
python3 firmware/phase1/gcc/build.py --mode resistance --rref-ohm 10000 --samples 10 --vref-mv 3300
python3 -m unittest discover -s tests -v
python3 models/resistance/divider.py --ngspice
python3 tools/check_resistance.py 10k.csv --known-ohm 10000
python3 tools/check_resistance.py open.csv --case open
python3 tools/check_resistance.py wire.csv --case wire
```

`--known-ohm` 请实际填写万用表测得的数值。日志工具只读已有文件，校验表头、原始序列、转换值、状态切换、阻值和时间连续性，不接串口或网络。`steady_log` 仅表示本组前 2 帧等待后至少 30 帧均为预期标签；另看 `median_error_pct` 和峰峰值。它既不判断实际接线，也不自动通过验收。开机前开始记录，缺表头、截取中段、混入另一组记录时请重新分组采集。

模型脚本不传 `--ngspice` 时仅算节点方程；加参数时用 ngspice 复核 64 种直流情况，包含两档参考、下拉影响、近短路、近开路与假设漏电。未模拟瞬态、真实 ADC 寄生、机械抖动及现场干扰。

### Optional simple divider mode

For bench use only with the existing passive low-voltage fixture, build with
`--mode resistance --simple-ohm`. The LCD title is `OHM SIMPLE`, the CSV mode
is `RESISTANCE_SIMPLE`; the stock CSV verifier remains for `RESISTANCE` logs
only. The default build and reference wiring do not change. No live circuit,
external voltage source, or charged component may be attached.

See the divider approach in
[anyway-sc/stm32-freertos-multimeter, dmm.c](https://github.com/anyway-sc/stm32-freertos-multimeter/blob/main/code/App/dmm.c).
The original example uses a fixed source voltage; here S and X are measured
on the same ADC, whose common scale cancels in `Rref * X/(S-X)`. No example
code, constants, wiring or hardware dependencies are transplanted.

Per-channel medians make isolated samples irrelevant. A median of the last
three plausible resistance estimates rejects short transients. Moderate
variation is labeled NOISY ESTIMATE; substantial variation suppresses the
number. ADC failures, implausible wiring, brief/very low resistance, overrange
and near-open conditions do not display a precise resistance. Estimates use an
uncalibrated nominal reference and require separate bench verification.
