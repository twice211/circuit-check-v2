# 电路智检 V2.0｜实采串口版 2.0-s1

**先用这版检查实物采样和串口输出。它不连接 4G，不向外发送网络请求，也不代表已上云。** 此模式只适用于既有 STM32F407ZGT6 的双表笔分压夹具；不是通用万用表或五类故障检测器。烧录、接线、串口保存和万用表对照由操作者完成。

## 上板操作

1. 保留原来的稳定 HEX。断电核对板上 3.3 V → 10 kΩ → X → 10 kΩ → A → 10 kΩ → 板上 GND。PA5 红笔接 X，PA4 黑笔接 A；两只 470 kΩ 下拉都留在 ADC 引脚侧，并共地。保留原串联电阻接法。核对 P11、P6 及板号，参见仓库 docs/HARDWARE.md。两笔都是输入，黑笔不是 GND；两路电压须各自在 0 至实际 VREF+ 之间，不接负电压、5 V、市电或外部带电电路。
2. 由操作者核对型号、自有下载器的擦写范围和 HEX 校验值，再选择本版 **CircuitCheck-Sprint-Telemetry-Serial.hex**。起始地址 0x08000000，最后字节 0x0800F737，未越过 0x08010000；该地址范围不保证具体下载工具配置正确。保留原有板上调试串口，USART1（PA9 TX、PA10 RX），115200、8N1、无流控、文本接收，不发指令。不需接 EC200U。
3. 先看正常接线。等读数稳定，保存连续若干帧及同一状态的 LCD 照片、万用表读数。**断电**后只断开 X 侧 E8 红来线，保留两只下拉、PA4 接线和 GND；上电重测。再断电恢复，重测。每次重上电单独存一个文件，建议正常、断线、恢复各保存至少 20 帧，不把这些短记录当成十分钟验收。
4. 正常、红路疑似开路、恢复的预期标记为 NORMAL → SUSPECT_OPEN → NORMAL。每组前两帧为 RETEST。若没达到阈值，保留原始数据并检查接线、下拉和 VREF+；不要为展示改结果。单凭红路低电压不能区分探头接触不良、信号断开或其他拉低原因。
5. 保存未经改写的串口纯文本，扩展名可用 .ndjson；关闭自动加时间戳、HEX 显示及本地回显。一次复位保存一个文件，第一行若只截到半帧请注明。如果仍出现 CSV 表头，先确认是否烧录了旧的 fixture/dual 版本。文件头含 SYNTHETIC 的样例仅用于离线软件测试。

## 输出约定

每帧一行 ASCII JSON，以 CRLF 结束，无 CSV 表头。以下是**合成测试示例，不是硬件实测**：

```json
{"device_id":"cc-f407-01","firmware_version":"2.0-s1","source":"REAL_ADC","mode":"DUAL","seq":1,"tick_ms":1000,"vref_mv":3300,"pa4_mv":1051,"pa5_mv":4,"delta_mv":-1047,"valid":true,"adc_status":"OK","alarm":"RETEST"}
{"device_id":"cc-f407-01","firmware_version":"2.0-s1","source":"REAL_ADC","mode":"DUAL","seq":2,"tick_ms":1137,"vref_mv":3300,"pa4_mv":null,"pa5_mv":null,"delta_mv":null,"valid":false,"adc_status":"TIMEOUT","alarm":"ADC_ERROR"}
```

- device_id 是单台演示板的公开别名，不是 IMEI、硬件唯一号或授权凭证。source 说明固件走 ADC 采集路径，**无法证明**输入来自实物。主机替换 HAL 时同一代码也输出 REAL_ADC，必须额外区分合成与实测来源。
- seq 从 1 开始；tick_ms 是采样前的毫秒计数，不是北京时间。两者均为无符号 32 位，可回卷；复位分开记录。跨系统核对同时使用设备别名、采集场次、seq、tick_ms、原始读数及接收时间。
- 两通道按 PA5 → PA4 采集，沿用 480 周期、切换后丢首样、每路 10 次取整平均。每路 mV = 平均码 × vref_mv ÷ 4096 向下取整；delta_mv = pa5_mv − pa4_mv。3300 是编译配置，不是 VREF+ 实测值。未测量的电流、电阻、功率等不填零。
- valid 只表示两路 ADC 本次读取成功，不保证表笔接触正确。任一通道有错，三项读数同时为 null，状态为 TIMEOUT 或 ERROR，alarm 为 ADC_ERROR，LCD 显示无效并重置判断；之后须重新连续确认。
- 两路有效且 PA4 为 900–1300 mV 时，PA5 在 1900–2450 mV 为正常候选，不超过 50 mV 为疑似红路开路候选。连续 3 帧同一候选才显示 NORMAL 或 SUSPECT_OPEN，其他情况退回 RETEST。阈值仅对应上述测试夹具，不能当作通用安全保护。
- 输出用 USART1 发送中断，单缓冲 288 字节，无动态队列。每轮固定延时 100 ms，另有 ADC 和 LCD 耗时；不是严格 10 Hz。若发射仍忙、HAL 拒绝或编码失败，跳过该行并增加 telemetry_dropped；下次采样和显示不等串口，接收端按序号缺口标记丢帧，不补造数据。串口单向，不等同于对端签收或断网补发。

## 复现与证据

```sh
python3 firmware/phase1/gcc/build.py --mode telemetry --vref-mv 3300 --samples 10
python3 -m unittest discover -s tests -v
```

- 基线 6784cc2。新增模式 6；默认构建仍为 normal。原 Keil 工程、HAL/LCD/ADC 驱动和独立 EC200U 示例未改。GCC 仅在 telemetry 下抑制原 LCD 初始化的串口打印，避免混入 JSON。
- 本轮 ARM GCC 14.2.1：Flash 跨度 63,288 B；RAM 占用 9,952 B。HEX SHA-256：`c50b659bf7694425656e1034e0659cb976b7ea043a5d1d3fd32f3d8d88af5d9b`。保留 Newlib 的 _close、_fstat、_isatty、_lseek、_read 五项桩函数告警，ELF 首个 LOAD 段仍为 RWE。normal、dual、pa4、pa5 和 fixture 五版 HEX 与先前同工具链产物逐字节一致。
- 主机 25 项软件测试通过，含 3 种屏幕尺寸、10/32 次均值、两通道错误与恢复、序号及毫秒计数回卷、中断缓冲占用及发送失败。附带 27 帧模拟 HAL 数据，20 帧有效、7 帧故障；这是程序回归结果，不是上板、Keil、4G、云端或稳定性验收。

## 与 EC200U 的边界

仓库 firmware/ec200u-demo/User/main.c 用 USART2 PA2/PA3、115200 8N1，发送固定模拟数据至公共明文 HTTP 回显站点。回显和实际平台鉴权、入库、设备绑定是三件不同的事。不要把真实数据或密钥发给回显站点。本版不初始化 USART2，无设备密钥和平台地址。

下一次接入只需先确认选定平台、产品/设备是否绑定、模组固件支持的接入方法及官方物模型字段。凭证由使用者在安全渠道配置，不写入公开仓库、日志或通用固件。只有同一场次、序号和测量值能在板端与平台真实记录中对应，才记为实测上云。
