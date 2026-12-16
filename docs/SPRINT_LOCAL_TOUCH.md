# 电路智检｜S2 触摸联测版（仅 5510 / GT911）

**先只刷 `CircuitCheck-Sprint-Local-GT911-5D.hex`。** 它在 S2 电压版上增加触摸操作，保留原接线、ADC、串口和实体按键，不启用其他测量档或联网。

1. 沿用此前的主板、屏幕和低压接线。使用之前已核对的 STM32F407ZGT6 烧录方式；先保留原 S2 HEX 备份，不整片擦除。本镜像只占 Flash 扇区 0–3（0x08000000–0x0800F6F3）。
2. 上电时先别碰屏。看到电压页右侧的 `TOUCH MENU` 后，用一根手指点一下再松开，点 `V  Voltage` 返回电压页。再打开菜单，点 `A  Current` 应只出现 `LOCKED / INA226 OFF`；点右下 `BACK` 返回。
3. 如果没有 `TOUCH MENU`，或中途回到 `S2 / K0 MENU`，用 KEY0 打开/切换、KEY1 确认/看原因、KEY2 返回即可。拍一张当前页面或录一段短视频，不换线、不反复刷。

## 范围与保护

- 原机历史验证：LCD 返回 0x5510、800×480；无主动复位时 GT911 在固定 I²C 0x5D 双读产品 ID `39 31 31 00`；独立画线固件已验证五点与分开的笔画。此次 S2 集成只有 GCC 和软件测试，通过后仍需原机实测，不能用以前的画线代替。
- 只使用 PB0/SCL、PF11/SDA，不动 PC13/RESET、PB1/INT，不扫地址，不发其他地址或配置，沿用旧屏幕驱动。只在确切 LCD 型号和分辨率符合时检查 I²C 空闲；切换开漏前连续 8 次读空闲。产品 ID 必须两次都完全一致；之后只读取 0x814E 有效报告及单点 0x8150 坐标、只写 0x814E 的 ready 清零。任何读写/非法点数故障都关闭触摸、两线回输入；无自动重试。前台 12 ms 间隔轮询；一次双读或一帧总线过程的毫秒预算约 7 ms。实体按键消抖仍由 SysTick 处理。
- 横屏变换 `x = 800 − raw_y, y = raw_x`（x=800 限为 799），依据用户提供的正点原子《STM32F407 探索者开发指南 V1.3》印刷 pp.627、630、639–640、642–645 和原机独立验证。拒绝超界坐标。一根手指在同一个区域点完、收到确切抬手报告后才生效；24–750 ms、已观察到的位移不超过 40 像素。启动时先等明确抬手或空闲，按键优先，多指、拖动、已有按键、迟迟不松手或总线报错不会触发菜单动作。
- 电压仍按 PA5−PA4，菜单不暂停后台采集。USART1 仍为 115200、8N1、原样单行 JSON、`firmware_version=2.0-s2`；没有混入触摸启动日志。其余测量档仍锁定；没有访问云端或更改 Tuya。

## 复现与证据

仓库根目录，需要 Python 3、主机 C 编译器和 Arm GCC 14.2.1（含 Newlib Nano）：

```sh
python3 firmware/phase1/gcc/build.py --mode local-touch --touch-profile stock-5510-gt911-5d-local
python3 -m unittest discover -s tests -v
```

- 全量 37 个软件回归，通过 7 种整机条件、各 27 帧合成 ADC/串口输出：成功读屏、LCD ID 不符、尺寸不符、占线、首次/第二次 PID 错、地址 NACK，并在正常场景注入一处运行期故障。模拟 GPIO/ADC/LCD/USART、对照原 S2 固件和数据结构；这不是按键、电压或触摸实测。
- 新目标独立 `-Oz` 与 LTO；其他目标优化开关不变。旧 `local`、`keymenu`、`telemetry` 及其他 5 个构建模式的 HEX 均与原版逐字节一致；不改 Keil 工程。
- 新 HEX SHA-256 `a57f30dd9d14dbc70b71bb6cbf76a80c34a80ef75593cbca98058386f9425745`；Flash 跨度 63,220 B，RAM 9,804 B。构建程序检查 HEX 每条记录、边界及启动向量，任何超出扇区 0–3 的生成结果都拒绝作为可烧录 HEX。
- 源码基线为 S2 本机联测 [PR #9](https://github.com/twice211/circuit-check-v2/pull/9) 的 af24939e，固定地址驱动参考 [PR #14](https://github.com/twice211/circuit-check-v2/pull/14) 的 c07c665a。历史器件依据见[原厂资料页](https://www.openedv.com/docs/old-products/Old%20information/zdyz_stm32f407_explorer.html)。未验证 Keil 编译。
