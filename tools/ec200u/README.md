# 电路智检：涂鸦接入工具（由操作员在自己的电脑上执行）

两个工具都需要本机 Python 3 和 pyserial。缺少 pyserial 时可在 PowerShell 运行
`python -m pip install pyserial`。先关闭正在占用串口的工具。

1. **EC200U 的原生 USB AT 口**：先只读核验证书，将示例 COM12 换成设备管理器标为
   Quectel AT Port 的实际编号。不要使用 STM32 USB 串口、Quectel 诊断口。
   ```powershell
   python tools/ec200u/circuitcheck_tuya_ca.py --port COM12
   ```
   仅当工具报告没有找到证书时，再用同一命令加 `--install`。工具确认移远型号，
   只创建不存在的 `UFS:cc-tuya-g2.pem`，并重新读取、比对证书 DER SHA-256。
   同名文件不符会停止，不修改、不删除、不覆盖。模组必须空闲，先做这步再发登录配置。
2. **STM32 的 USB 串口**：把示例 COM8、cn、YOURDEVICEID 换成实物端口、涂鸦设备所在
   区域和 Device ID。区分 Device ID 和 Product ID。确认电脑时钟同步。
   ```powershell
   python tools/ec200u/circuitcheck_tuya_config.py --port COM8 --region cn --device-id YOURDEVICEID
   ```
   按隐藏提示亲自输入 Device Secret。不要将密钥贴到命令行、聊天、日志或仓库。
   工具只发送带短时签名的配置命令，不通过串口发送 Device Secret；不打印签名或原始应答。
3. **验证由操作员实际执行**：关闭工具后重新用 115200 监看 STM32 串口；保持板子通电。
   `cell_state=7` 表示 MQTT 登录后的在线阶段；`broker_seq>0` 和 `broker_mv` 表示模组
   接到过对应的 QoS1 应答，不等于涂鸦面板接收了属性。请另到涂鸦面板核对实际收到的数据。
   本仓库工具通过本地模拟测试，不代表真实连云。

协议来源：[涂鸦 MQTT 标准协议](https://developer.tuya.com/cn/docs/iot/MQTT-protocol?id=Kb65nphxrj8f1)；
[移远 EC200U 文件命令 V1.4](https://quectel.com/content/uploads/2024/02/Quectel_EC200UEG91xU_Series_FILE_Application_Note_V1.4.pdf)
2.3.2、2.3.4、2.3.5 节。无需设备的测试：
`python -m unittest discover -s tools/ec200u -p "test_circuitcheck_tuya*.py"`。
