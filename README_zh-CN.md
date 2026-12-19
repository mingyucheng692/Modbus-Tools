<div align="center">

<img src="assets/logo.svg" alt="Modbus-Tools Logo" width="96">

# Modbus-Tools

**基于 C++20 与 Qt 6 构建的便携式 Modbus 协议分析与主站诊断工具。**

[![CI](https://github.com/mingyucheng692/Modbus-Tools/actions/workflows/ci.yml/badge.svg)](https://github.com/mingyucheng692/Modbus-Tools/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

[English](README.md) | **简体中文** | [繁體中文](README_zh-TW.md)

<br/>

<img src="docs/images/demo.gif" alt="Modbus-Tools 演示" width="860">

</div>

## 核心特性

| 子系统 | 技术规格与能力 |
|:---|:---|
| **Modbus 主站** | • **通信链路**：Modbus TCP (Client)、Modbus RTU、Modbus ASCII<br/>• **功能码支持**：`0x01`–`0x06`、`0x0F`、`0x10`<br/>• **诊断与监控**：周期轮询（故障状态升级与可选指数退避重试）、统一流量筛选（`All`/`TX`/`RX`/`SYS`/级别）与轮询帧采样及 CSV/JSON 日志导出、帧间隔静默时间判定 |
| **协议分析器** | • **报文解析**：启发式协议推断、ADU/PDU 字段拆解、CRC16/LRC 校验检验、异常码说明、全局 `0-Based`/`1-Based` 地址基准与起始地址 PDU 实时预览<br/>• **寄存器表格**：多类型解码（`Int16/32`、`UInt16/32`、`Float32/64`），支持 4 种字节/字序（`ABCD`、`CDAB`、`BADC`、`DCBA`）<br/>• **联动与导出**：当前会话捕获联动、JSON 寄存器配置导入导出、CSV 导出 |
| **实用工具与通用通信** | • **可视化报文构造器**：请求参数交互式组装、字段拆解、多格式（紧凑 Hex、空格 Hex、C 数组）复制导出<br/>• **IEEE 754 转换器**：双向十六进制/浮点/整型换算，支持 NaN / Infinity / 非规格化数 (Subnormal) 识别<br/>• **通用通信调试**：通用 TCP 客户端/服务端、UDP 调试器及 COM/TTY 串口调试 |
| **运行时架构** | • **便携部署**：配置 (`config.ini`)、日志 (`logs/`) 与 Windows 更新暂存 (`update/`) 存储于可执行文件同级目录，应用配置不写入 Windows 注册表<br/>• **并发模型**：“单实例单会话”进程级隔离<br/>• **国际化**：英文、简体中文与繁体中文运行时动态切换 |

## 快速上手

### 预编译可执行文件
独立便携运行包发布在 [Releases](https://github.com/mingyucheng692/Modbus-Tools/releases)：
- **Windows (x64)**：便携压缩包 (`.zip`)
- **Linux (x86_64, glibc 2.35+)**：自包含便携运行包 (`.tar.gz`，内置 Qt 运行时)

### 从源码构建
环境要求：C++20 编译器、CMake 3.25+、Qt 6.6+ (`Core`, `Concurrent`, `Network`, `SerialPort`, `Svg`, `Widgets`, `LinguistTools`, `Test`)。

```bash
git clone --recursive https://github.com/mingyucheng692/Modbus-Tools.git
cd Modbus-Tools

# 多配置生成器（Visual Studio）
cmake -S . -B build
cmake --build build --config Release --parallel

# 单配置生成器（Linux/macOS Ninja 或 Makefiles）
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

若 CMake 未自动发现 Qt，传入 `-DCMAKE_PREFIX_PATH=<Qt 安装目录>`。
生成器选择（含 Windows Ninja `Release` 构建所需的 `MODBUS_TOOLS_UPDATER_SHA256` 门禁）、单元测试、AddressSanitizer 与静态分析见 [CONTRIBUTING.md](CONTRIBUTING.md)。

## 运行边界与安全规范

- **主站角色约束**：仅提供主动主站/客户端诊断能力，不支持从站/服务端仿真。
- **物理设备影响**：写操作（`0x05`、`0x06`、`0x0F`、`0x10`）可能直接修改所连接设备的寄存器或线圈状态；下发前需核对目标从站 ID、寄存器偏移及设备安全联锁状态。
- **安全适用性**：面向工程研发、实验室验证与现场排障，未获安全完整性等级 (SIL) 或工业安全认证，不适用于人身安全或应急保护控制回路（见 [DISCLAIMER.md](DISCLAIMER.md)）。
- **并发与持久化**：采用便携式目录结构。多实例并发运行时各进程相互隔离，退出时对共享 `config.ini` 按最后写入覆盖（Last-Write-Wins）规则保存。

## 文档指引

- [使用手册](docs/user-guide_zh-CN.md) — 任务导向操作指南、报文解析与诊断流程
- [开发者与贡献指南](CONTRIBUTING.md) — 仓库结构、编译选项、测试执行与 CI 门禁规范
- [架构决策记录 (ADR)](docs/adr/README.md) — 核心系统设计与架构红线
- [免责声明](DISCLAIMER.md) · [开源许可证](LICENSE)

## 第三方开源组件与技术栈

本工具基于以下开源项目构建：
- [Qt Framework](https://www.qt.io/) (LGPLv3) — 图形界面、跨平台事件循环与网络/串口 I/O 通道
- [spdlog](https://github.com/gabime/spdlog) & [{fmt}](https://github.com/fmtlib/fmt) (MIT) — 结构化异步日志库
- [GoogleTest](https://github.com/google/googletest) (BSD-3-Clause) — 单元测试、模拟对象与模糊测试套件
- [Lucide Icons](https://lucide.dev/) ([ISC](assets/icons/LICENSE)) — 单色界面矢量图标集
