# Modbus-Tools 使用手册

本手册介绍通信链路配置、寄存器读写控制、报文解析流程与系统设置规范。

---

## 1. 运行环境与存储架构

`Modbus-Tools` 采用便携目录布局，运行时文件持久化在可执行文件同级目录：

- `config.ini`：用户偏好设置、历史连接参数与界面状态
- `logs/`：运行时诊断日志（基于 spdlog）
- `update/`：更新包暂存目录（Windows 自动安装器使用；Linux 提供终端命令，macOS 跳转下载页）

> [!NOTE]
> **多实例并发排障**：监控多个物理串口或多台 PLC IP 时，可启动多个应用程序进程。各实例通过操作系统进程边界隔离；退出时对共享 `config.ini` 按最后写入覆盖（Last-Write-Wins）规则保存。从独立复制的目录启动实例可隔离 `config.ini`、`logs/` 与 `update/`（各副本需单独更新）。

---

## 2. 通信链路配置

软件在统一界面中支持三种传输协议：

| 协议类型 | 默认配置 | 协议规范要求与时序特征 |
|:---|:---|:---|
| **Modbus TCP** | `192.168.10.1:502` | 基于 TCP/IP 通信，采用 7 字节 MBAP 报头（包含事务 ID (Transaction ID)、协议 ID、长度与单元 ID (Unit ID)） |
| **Modbus RTU** | 9600 波特率，8 数据位，无校验 (None)，1 停止位 | RS-485 / RS-232 串口链路，遵循 3.5 字符时间 (t3.5) 帧静默间隔判定与 CRC16 校验 |
| **Modbus ASCII** | 9600 波特率，7 数据位，偶校验 (Even)，1 停止位 | 7 数据位 ASCII 编码帧，采用冒号 (`:`) 起始与回车换行 (`\r\n`) 终结，校验采用 LRC |

---

## 3. 寄存器与线圈访问

### 支持的标准功能码
- **离散量（位操作）**：
  - `0x01` 读线圈 (Read Coils) / `0x02` 读离散输入 (Read Discrete Inputs)
  - `0x05` 写单线圈 (Write Single Coil) / `0x0F` 写多线圈 (Write Multiple Coils)
- **寄存器（字操作）**：
  - `0x03` 读保持寄存器 (Read Holding Registers) / `0x04` 读输入寄存器 (Read Input Registers)
  - `0x06` 写单寄存器 (Write Single Register) / `0x10` 写多寄存器 (Write Multiple Registers)

### 输入格式规范
- **单值写入**：请先切换至对应进制模式（`DEC` / `HEX` / `BIN`）后再输入数值。十六进制支持 `0x` 前缀或 `h`/`H` 后缀，二进制支持可选 `0b` 前缀（如 `1234`、`0x04D2`、`0b0000010011010010`）。
- **多值批量写入**：在当前选中的进制模式下，支持空格、逗号 (`,`) 或分号 (`;`) 分隔的数值序列（例如 `0x1000 0x2000 0x1194`）。
- **地址模式 (Address Mode)**：可在 **Settings → Modbus Defaults** 中切换 `Offset (0-based)`（PDU 偏移 `0–65535`）或 `PLC Address (1-based)`（PLC 地址 `1–65536`，并支持 5/6 位 Modicon 格式如 `40001` / `400001`），并在 Modbus 工作台、报文构造器（`Address Base`）与报文分析器之间保持同步。

> [!WARNING]
> **物理设备风险**：写线圈与写寄存器操作可能直接修改所连接设备的寄存器或线圈状态；下发前需核对目标从站 ID (Slave ID)、寄存器起始地址与系统安全联锁状态。

<p align="center">
  <img src="images/modbus-tcp-write-decimal.png" alt="Modbus 寄存器写入操作界面" width="720" />
</p>

---

## 4. 周期轮询与通信流量监控

- **周期性轮询**：支持配置轮询间隔（毫秒）。连续失败时轮询状态按 `Polling → Degraded → Escalated` 升级；若链路在 30 s 故障恢复等待窗口内持续不可用，则自动断开会话。单次请求的指数退避重试在 **Settings → Modbus Defaults** 中单独配置（默认关闭）。
- **流量监控器 (Traffic Monitor)**：通过统一的 **Filter** 下拉框筛选方向或级别（`All` / `TX` / `RX` / `SYS` / `Err & Warn` / `Errors` / `Warnings`），支持 **Poll Frames** 采样显示开关（默认每 10 个轮询周期记录 1 次）、自动滚动、清空与日志导出（CSV / JSON）。

---

## 5. 可视化报文构造器与当前会话原始帧发送

`Modbus-Tools` 将离线请求编组与会话发送解耦：

- **可视化报文构造器（Utilities → Frame Builder）**：
  - 通过图形表单组装请求参数，支持 `Address Base`（`0-Based` / `1-Based`），自动计算并填充校验和：CRC16 (RTU)、MBAP 报头 (TCP) 或 LRC (ASCII)。
  - 查看结构化协议字段拆解，支持多格式导出复制：空格 Hex、紧凑 Hex、或 C 语言数组 (`const uint8_t frame[N] = { ... };`，ASCII 模式为 `const char frame[] = ":...\r\n";`)。
  - 通过“在分析器中查看”将构造报文推送到报文分析器。
- **当前会话原始帧发送（Modbus 会话视图）**：
  - **Raw Frame** 模式在当前 Modbus 会话中不经协议组装发送自定义十六进制字节。

<p align="center">
  <img src="images/modbus-tcp-frame-builder.png" alt="Modbus 报文构造器" width="720" />
</p>

---

## 6. 报文分析器与会话联动

**报文分析器 (Frame Analyzer)** 负责将十六进制原始字节帧解析为结构化协议字段：

- **离线解析**：粘贴十六进制字节串或 ASCII 文本帧（`:...`），支持协议启发式推断或手动切换，拆解报头、功能码、异常码、数据载荷与校验和；起始地址解析遵循当前 **Address Base**（`0-Based` / `1-Based`）并实时预览 `PDU: 0xXXXX (N)`。
- **当前会话联动**：将主界面当前 Modbus 会话收到的响应推送至分析器，并支持捕获的暂停与继续。
- **历史记录管理**：历史解析记录保存在可折叠侧边栏抽屉中，支持快速回溯与清空。

<p align="center">
  <img src="images/frame-analyzer-overview.png" alt="报文分析器协议字段拆解" width="720" />
</p>

---

## 7. 寄存器解码表格与字节/字序矩阵

分析器将载荷字节解码为按数据类型解析的寄存器表格：

- **支持数据类型**：`Int16`、`UInt16`、`Int32`、`UInt32`、`Float32`、`Float64`。
- **4 种标准字节/字序**：
  - `ABCD`：标准大端 (Big-Endian / Motorola 格式，Modbus 标准默认)
  - `CDAB`：字交换大端 (Word-Swapped / Mid-Little，常见于 Schneider、Modicon 等部分 PLC 的 32 位浮点数)
  - `BADC`：字节交换 (Byte-Swapped / Mid-Big)
  - `DCBA`：全字节交换小端 (Little-Endian / Intel 格式)
- **批量设置与快捷重置**：支持多选行批量设置数据类型；按 `Delete` 或 `Backspace` 可重置选定行为默认类型。
- **缩放系数与描述元数据**：支持为寄存器配置缩放系数 (`Scale`，乘数) 及功能描述。寄存器映射配置支持通过 JSON 导入导出；解析后的表格数据支持导出为 CSV。

<p align="center">
  <img src="images/frame-analyzer-address-scale-description.png" alt="寄存器地址映射、缩放系数与描述编辑" width="720" />
</p>

---

## 8. 独立 IEEE 754 浮点数转换器

位于工具箱导航中，提供 IEEE 754 数值换算：

- **双向换算**：Float32 / Float64 ⇄ 十六进制字节 ⇄ 有符号 / 无符号整型。
- **浮点特殊边界识别**：标注非数 (NaN)、正负无穷大 (±Infinity) 与非规格化数 (Subnormal)。
- **字节/字序联动**：同步展示 4 种字节/字序下的变换结果，用于对照不同字节/字序解析结果。

---

## 9. 底层通用网络与串口调试工具

除 Modbus 协议栈外，内置底层通信排障工具：

- **TCP 客户端**：测试通用 TCP 服务端网络连通性与双向数据流收发。
- **TCP 服务端**：监听本地指定端口，接收多客户端连接、监控流量并支持手动向指定客户端发送数据。
- **UDP 调试器**：绑定本地端口，与指定远端对端进行单播数据报收发测试。
- **串口调试器**：打开 COM/TTY 串口设备，进行原始 Hex / ASCII 数据交互与 DTR/RTS 控制线操作。

---

## 10. 系统偏好设置

设置页采用分层子页面结构（**Settings**）：

- **语言 (Language)**：支持跟随系统 (`Follow System`)、英文 (English)、简体中文与繁体中文即时切换，无须重启应用。
- **主题 (Theme)**：支持自动跟随系统 (Auto)、浅色模式 (Light) 或深色模式 (Dark)。
- **Modbus 默认参数 (Modbus Defaults)**：配置请求超时、重试开关/次数/间隔、全局 **Address Mode**（`Offset (0-based)` / `PLC Address (1-based)`），以及 **Advanced** 项（`Unresponsive Threshold` 连续超时断连阈值，默认 `3`、`0 = disabled`；`Poll Frame Sample Rate` 轮询帧采样率，默认 `10`、`1 = log all`）。
- **诊断与日志 (Diagnostics & Logs)**：切换日志级别（`Debug` / `Info` / `Warning` / `Error`）、打开日志目录或配置目录，以及重置窗口布局。
- **免责声明 (Disclaimer)**：查看只读安全免责声明。
- **关于与更新 (About & Updates)**：开关自动检查更新、选择更新通道（`Stable` / `Pre-release`，配置键值 `stable` / `prerelease`）、在页面内查看版本说明，并按平台提供更新方式（Windows 自动安装器 / Linux 终端命令 / macOS 跳转下载页）。
