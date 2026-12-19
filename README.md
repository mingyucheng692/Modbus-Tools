<div align="center">

<img src="assets/logo.svg" alt="Modbus-Tools Logo" width="96">

# Modbus-Tools

**Portable Modbus protocol analyzer and diagnostic master utility built with C++20 and Qt 6.**

[![CI](https://github.com/mingyucheng692/Modbus-Tools/actions/workflows/ci.yml/badge.svg)](https://github.com/mingyucheng692/Modbus-Tools/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

**English** | [简体中文](README_zh-CN.md) | [繁體中文](README_zh-TW.md)

<br/>

<img src="docs/images/demo.gif" alt="Modbus-Tools Demo" width="860">

</div>

## Capabilities

| Subsystem | Specifications |
|:---|:---|
| **Modbus Master** | • **Transports**: Modbus TCP (Client), Modbus RTU, Modbus ASCII<br/>• **Function Codes**: `0x01`–`0x06`, `0x0F`, `0x10`<br/>• **Diagnostics**: Cyclic polling with fault escalation and optional exponential-backoff retries, unified traffic monitor filter (`All`/`TX`/`RX`/`SYS`/severity) with poll-frame sampling and CSV/JSON log export, inter-frame silent interval (t3.5) validation |
| **Protocol Analyzer** | • **Decomposition**: Heuristic ADU/PDU field parsing, CRC16/LRC validation, exception code details, global `0-Based`/`1-Based` address base with live start-address PDU preview<br/>• **Data Grid**: Multi-type decoding (`Int16/32`, `UInt16/32`, `Float32/64`) across 4 register byte/word orders (`ABCD`, `CDAB`, `BADC`, `DCBA`)<br/>• **Interoperability**: Active session capture linkage, JSON register mapping import/export, CSV export |
| **Utilities & Raw Transports** | • **Visual Frame Builder**: Interactive frame assembler with field breakdown and Hex/C-array export<br/>• **IEEE 754 Converter**: Bidirectional Hex/Float/Integer conversion with NaN/Inf/Subnormal detection<br/>• **Raw Transports**: General-purpose TCP Client/Server, UDP socket, and COM/TTY serial monitors |
| **Runtime Architecture** | • **Deployment**: Portable layout (local `config.ini`, `logs/`, `update/` staging on Windows; no Windows registry writes for app config)<br/>• **Concurrency**: Process-isolated sessions ("One Instance, One Session")<br/>• **Localization**: Runtime dynamic switching (EN / zh-CN / zh-TW) |

## Quick Start

### Prebuilt Binaries
Standalone portable binaries are available under [Releases](https://github.com/mingyucheng692/Modbus-Tools/releases):
- **Windows (x64)**: Portable archive (`.zip`)
- **Linux (x86_64, glibc 2.35+)**: Self-contained portable archive (`.tar.gz`, bundled Qt runtimes)

### Build from Source
Prerequisites: C++20 compiler, CMake 3.25+, Qt 6.6+ (`Core`, `Concurrent`, `Network`, `SerialPort`, `Svg`, `Widgets`, `LinguistTools`, `Test`).

```bash
git clone --recursive https://github.com/mingyucheng692/Modbus-Tools.git
cd Modbus-Tools

# Multi-config generator (Visual Studio)
cmake -S . -B build
cmake --build build --config Release --parallel

# Single-config generator (Linux/macOS Ninja or Makefiles)
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

`-DCMAKE_PREFIX_PATH=<Qt install dir>` supplies the Qt path when CMake does not auto-discover it.
For generator selection (including Windows Ninja `Release` builds requiring `MODBUS_TOOLS_UPDATER_SHA256`), running the test suite, AddressSanitizer, and static analysis, see [CONTRIBUTING.md](CONTRIBUTING.md).

## Operational Boundaries & Safety

- **Master/Client Scope**: Implements active master/client operations (`TCP Client`, `RTU Master`, `ASCII Master`). Slave/server simulation is intentionally out of scope.
- **Physical Equipment Impact**: Write operations (`0x05`, `0x06`, `0x0F`, `0x10`) may directly modify register or coil states on connected devices. Target slave IDs, register addresses, and physical safety conditions require operator verification before dispatch.
- **Safety Criticality**: Designed for engineering development, lab testing, and field commissioning. Not certified to safety integrity standards (e.g., SIL) and not intended for safety-critical, fail-safe, or life-support control loops ([DISCLAIMER.md](DISCLAIMER.md)).
- **Concurrency & Storage**: Portable directory layout (`config.ini`, `logs/`, `update/`). Multi-instance execution uses process isolation with last-write-wins config persistence on exit.

## Documentation

- [User Guide](docs/user-guide.md) — Workflows, frame decoding, and operational procedures
- [Contributing Guide](CONTRIBUTING.md) — Toolchain setup, repository layout, build matrix, and CI test policies
- [Architecture Decision Records (ADRs)](docs/adr/README.md) — Architectural invariants and design rationale
- [Disclaimer](DISCLAIMER.md) · [License](LICENSE)

## Third-Party Components & Attribution

Modbus-Tools builds upon the following open-source libraries:
- [Qt Framework](https://www.qt.io/) (LGPLv3) — GUI layer, event loop, and asynchronous I/O channels
- [spdlog](https://github.com/gabime/spdlog) & [{fmt}](https://github.com/fmtlib/fmt) (MIT) — Structured asynchronous logging backend
- [GoogleTest](https://github.com/google/googletest) (BSD-3-Clause) — Unit, integration, and fuzz test harness
- [Lucide Icons](https://lucide.dev/) ([ISC](assets/icons/LICENSE)) — Monochrome UI vector icon set
