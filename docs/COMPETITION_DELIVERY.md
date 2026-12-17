# 竞赛交付候选：触摸测压 → EC200U → 涂鸦
**软件实编/模拟应答已验证；未声称新 HEX、蜂窝上报或云端记录已经过实板验收。** #15（4194e4cd42886bbf04ffeb2c3c87f4dd22ea8c2d）的触摸/电压固件原样可回退；本候选保留这条测压路径，未合并电阻、INA226、未知故障或其他未经实物验收的模块。

**刷哪一个：** CircuitCheck-Sprint-Competition-Tuya-EC200U.hex。限定 STM32F407ZGT6 和现有 0x5510/GT911 组合。本 HEX 不是移远固件。检查下载器按 HEX 擦除/校验整个 0x08000000–0x080109E7（扇区 0 至 4 含 4），不是旧方案的 0 至 3；不整片擦除。扇区 4 为 0x08010000–0x0801FFFF，**若已有需保留的数据/引导或不知道其用途，先备份或保留 #15 不刷。** 不要在同一份个人配置或旧固件上覆盖。

**1｜断电接线。** 以下侧标对应 QADP-EC200UCNAA-Arduino V1.1 的已电平转换 Arduino 排针，不是裸 EC200U 的 1.8 V UART。只有实物丝印、跳帽与此版相符才照接：

|F407（115200 8N1）|扩展板（其原厂供电，不与 F407 并联电源）|
|---|---|
|PA2（USART2_TX）|D1/TX（主控发 → 模组收）|
|PA3（USART2_RX）|D0/RX（主控收 ← 模组发）|
|GND|GND|

QADP 上 J308 跨 1–3、2–4，核对实际主控串口没有其他并联驱动；不符或不是此板，停在这步。不要互接 3V3、5V，不把 GPIO 接裸模块、RS232 或不明电平。使用原配供电、天线和已开通数据的 SIM；PA5 测低压节点对 GND，PA4 沿用现有安全接线，两个 ADC 脚各自对地保持 0–3.3 V（不是只限制差值），勿接市电/5 V。J401 供原生 USB AT 初次安装**公开根证书**，不是 F407 的配置串口。分立 USB 接口不可选反。

**2｜只在操作者自己电脑做配置。** 首次按 `tools/ec200u` 的帮助，将指定公开 CA 安装并读回核验；没有正确可信根不启动上报。使用运营商已可用的 PDP context 1 / APN，模组 RTC 及电脑时间正确。未授权的地区、设备或缺少研究样机身份时停止，不尝试其他地区。设备必须属于已定义整数 mV、倍率0、范围0–3300、只上报属性 `x_voltage_mv` 的涂鸦产品。
```
py -m pip install pyserial
py tools/ec200u/circuitcheck_tuya_config.py --port COMx --region cn --device-id YOUR_DEVICE_ID
```
COMx 替换为 F407 的 USB 虚拟串口（先关闭占用的上位机/串口助手）；cn **仅是示例**，使用设备授权数据中心。密钥只在交互式无回显提示输入您自己的 DeviceSecret，不是网页账号密码。控制台只向 F407 RAM 投送有效时间有限的登录签名，断电后不会保留；不要复制该行到公共日志。完成授权后电脑不转发采样、不代用 Wi‑Fi；实际链路为 F407 USART2 → EC200U → 蜂窝 → 涂鸦。保持器件独立正常供电；切勿拔掉唯一供电冒充脱机。仅需每次上电后重新发送授权，不必每次写 CA。

**3｜确认是云端真实记录。** 保留新 HEX、板端 UART1 原始 NDJSON 与同场平台记录。默认仍本地触摸测量，未许可不上报；合法样本每约五秒择最近的一条，ADC失败/过期/越界不补发、不取旧值。上报 **PA5 对地毫伏 `pa5_mv`**，不是 LCD 同时显示的红黑差 `delta_mv`。上报响应在板端用 `broker_seq`、`broker_mv`、`broker_epoch` 标记；0 序号意为还未收到模组成功异步回执。云端消息 ID = `broker_epoch-broker_seq`，走 `tylink/<设备>/thing/property/report`。
- 让 PA5 在两个已用万用表核对、明显不同的安全低电压之间转换（例如原有两处分压节点，保持共地），每个稳定约 10–15 秒，等待非零 `broker_seq` 改变。
- 在同一设备的涂鸦设备日志/在线调试看到两条不同值，按时间顺序与 F407 的两组 mV 匹配，并保留截图/导出。**仅已读签名、MQTT 在线、QoS1 PUBACK、模拟数据或电脑 Wi‑Fi 上报均不构成验收。**
- 常态 0 等待授权、1去回显、2/3数据上下文、4 TLS配置、5开连接、6登录、7在线、8/9上报、10停止。状态 10 只记录 `cell_failed_at` 及 `cell_tls_step`（配置数组从0开始）；保留电压和本地按键，修正原因后复位、重新授权。默认每24小时必须重新授权。若模组仍保留旧 MQTT 连接，按原厂方法关闭旧连接或重新上电；不主动抢占其他业务。严禁关闭证书校验或切到1883来绕过故障。
- 报警阈值配置由平台或独立查看工具负责，不在测量固件内计作实板已验。

**软件复现：**
```
python3 firmware/phase1/gcc/build.py --mode competition --touch-profile stock-5510-gt911-5d-local --out-dir build/competition
cc -std=c99 -O2 -Wall -Wextra -Werror -fsanitize=address,undefined -no-pie tests/firmware/test_cell_native.c -o /tmp/cc-native
ASAN_OPTIONS=detect_leaks=0 /tmp/cc-native
python3 -m unittest discover -s tests/firmware -v
python3 -m unittest discover -s tools/ec200u -v
```
HEX SHA256: `8ec966dd7b3fbf3efcc288fdb6101a83471478d7e7269e614dda1161c51aed62`；ARM GCC 14.2.1；Flash 68072 B，RAM 11920 B，保留原工程五个 Newlib 裸机系统调用链接提示。不代表已用 Keil 或烧板。

依据：[涂鸦 MQTT](https://developer.tuya.com/en/docs/iot/MQTT-protocol?id=Kb65nphxrj8f1)，[涂鸦属性模型](https://developer.tuya.com/en/docs/iot/device_model?id=Kbt4gcmizz8f4)，移远 [EC200U MQTT](https://www.quectel.com/content/uploads/2024/02/Quectel_EC200UEG915U_Series_MQTT_Application_Note_V1.1.pdf)、[SSL](https://quectel.com/content/uploads/2024/02/Quectel_EC200UEG91xU_Series_SSL_Application_Note_V1.2.pdf)、[官方 J401 说明](https://forumschinese.quectel.com/t/topic/17057)、[同款 V1.1 实物接线记录（作者演示，非原理图）](https://forumschinese.quectel.com/t/topic/17622)。TLS 1.2，SNI、服务器认证、证书时间/签名/CN/证书链检查；缺安全配置时停止。本项目不曾接触任何私人电脑、物理串口或设备。

