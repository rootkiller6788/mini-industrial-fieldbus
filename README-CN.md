# Mini Industrial Fieldbus（迷你工业现场总线）

**从零开始、零依赖的 C 语言实现**，涵盖工业现场总线协议与实时以太网通信系统。每个模块对应多门大学关键课程及国际标准（IEC、IEEE、ISO），将协议规范与通信理论转化为可运行的 C 代码。

## 子模块总览

| 子模块 | 主题 | 参考课程 |
|--------|--------|-------------|
| [mini-ethercat-profinet](mini-ethercat-profinet/) | EtherCAT（IEC 61158 Type 12）：飞读处理、FMMU 映射、分布式时钟、FSoE；PROFINET（Type 10）：RT/IRT、VLAN 优先级、PROFIsafe、MRP | MIT 6.3020, RWTH Aachen Industrial Ethernet, IEC 61158/61784 |
| [mini-fieldbus-gateway](mini-fieldbus-gateway/) | 多协议网关：协议转换、CRC 算法（L3/L5）、帧格式处理、有限状态机、总线拓扑图论 | MIT 6.450, Stanford EE359, ETH 227-0436 |
| [mini-hart-wirelesshart](mini-hart-wirelesshart/) | HART 协议：FSK 调制解调（Bell 202）、命令处理、多挂接总线、WirelessHART 网状网络 | MIT 6.3020, IEC 62591 (WirelessHART) |
| [mini-industrial-ethernet](mini-industrial-ethernet/) | IEEE 802.3 帧结构、VLAN 标签、QoS（802.1Q）、PTP 时间同步、CRC-32、EtherNet/IP CIP 协议、工业拓扑 | Michigan EECS 411, IEC 61784-2, IEEE 802.3 |
| [mini-modbus-can](mini-modbus-can/) | CAN 2.0B（ISO 11898-1）：CSMA/CR 仲裁、位填充、CRC-15；CANopen（EN 50325-4 / CiA 301）；Modbus 到 CAN 网关 | MIT 6.3020, ISO 11898, CiA 301 |
| [mini-opic-ua](mini-opic-ua/) | OPC UA（IEC 62541）：地址空间有向多重图、二进制编码、安全策略、会话管理、订阅机制 | IEC 62541, Stanford CS249 |
| [mini-rs485-rs232](mini-rs485-rs232/) | RS-485 差分多点（TIA/EIA-485-A）、RS-232 单端（TIA/EIA-232-F）、UART 成帧、Modbus RTU/ASCII、线驱动器建模 | MIT 6.3020, TIA/EIA-485/232 |
| [mini-tsn-network](mini-tsn-network/) | 时间敏感网络：IEEE 802.1AS gPTP 时钟同步、802.1Qbv 时间感知调度、帧抢占、802.1CB FRER 冗余 | MIT 6.829, IEEE 802.1 TSN 任务组, EPFL COM-405 |

## 设计理念

- **零外部依赖** — 纯 C（C99/C11），仅使用 `libc` 和 `libm`
- **模块自包含** — 每个目录自带 `Makefile`、`include/`、`src/`、`examples/`、`demos/`、`tests/`
- **标准对齐** — 每个模块在头文件中引用相关的 IEC/IEEE/ISO 标准条款
- **分层知识覆盖** — 每个模块从 L1 定义到 L6 经典问题逐层记录，桥接协议规范与实现

## 构建方式

每个模块相互独立。进入模块目录后运行：

```bash
cd mini-ethercat-profinet
make all    # 构建全部
make test   # 运行测试
```

需要 **GCC** 和 **GNU Make**。

## 项目结构

```
mini-industrial-fieldbus/
├── mini-ethercat-profinet/       # EtherCAT（飞读处理）+ PROFINET（RT/IRT）
├── mini-fieldbus-gateway/        # 多协议网关与 CRC 引擎
├── mini-hart-wirelesshart/       # HART FSK 调制与 WirelessHART 网状网络
├── mini-industrial-ethernet/     # IEEE 802.3 帧、QoS、CIP、时间同步
├── mini-modbus-can/              # CAN 2.0B、CANopen、Modbus-CAN 桥接
├── mini-opic-ua/                 # OPC UA 地址空间、编码、安全
├── mini-rs485-rs232/             # RS-485 差分、RS-232 单端、UART
└── mini-tsn-network/             # TSN gPTP 时钟、时间感知调度、FRER
```

## 许可证

MIT
