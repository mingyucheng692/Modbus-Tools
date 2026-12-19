# Modbus-Tools User Guide

This guide details transport configuration, register reading/writing, frame parsing workflows, and system preferences.

---

## 1. Runtime Environment & Storage Model

`Modbus-Tools` uses a portable directory layout adjacent to the executable:

- `config.ini`: User preferences, connection history, and UI state
- `logs/`: Diagnostic runtime logs (via spdlog)
- `update/`: Staging directory for transient update packages (Windows automatic installer; Linux uses terminal commands and macOS opens the download page)

> [!NOTE]
> **Multi-Instance Concurrency**: To monitor multiple serial lines or IP targets simultaneously, launch multiple application instances. Each instance is isolated via OS process boundaries. Concurrent instances share `config.ini` with last-write-wins semantics upon exit. Running instances from separate copied directories isolates `config.ini`, `logs/`, and `update/` (each copy updates independently).

---

## 2. Transport Configuration

Three transport modes are supported within a unified interface:

| Transport | Default Parameters | Protocol Requirements & Timing Boundaries |
|:---|:---|:---|
| **Modbus TCP** | `192.168.10.1:502` | TCP/IP socket using a 7-byte MBAP header (Transaction ID, Protocol ID, Length, and Unit ID) |
| **Modbus RTU** | 9600 baud, 8 data bits, None parity, 1 stop bit | RS-485 / RS-232 serial link bounded by 3.5 character time (t3.5) inter-frame silent intervals and CRC16 checksums |
| **Modbus ASCII** | 9600 baud, 7 data bits, Even parity, 1 stop bit | 7-data-bit ASCII framing prefixed with `:` and terminated by `\r\n`, verified by LRC checksums |

---

## 3. Reading and Writing Registers & Coils

### Supported Function Codes
- **Bit Access (Discretes)**:
  - `0x01` Read Coils / `0x02` Read Discrete Inputs
  - `0x05` Write Single Coil / `0x0F` Write Multiple Coils
- **Register Access (Words)**:
  - `0x03` Read Holding Registers / `0x04` Read Input Registers
  - `0x06` Write Single Register / `0x10` Write Multiple Registers

### Input Value Syntax
- **Single Values**: Select the matching radix mode (`DEC`, `HEX`, or `BIN`) before entering values. Hex accepts `0x` prefix or `h`/`H` suffix; Binary accepts optional `0b` prefix (e.g., `1234`, `0x04D2`, `0b0000010011010010`).
- **Batch Values**: Accepts sequences separated by spaces, commas (`,`), or semicolons (`;`) in the selected radix mode (e.g., `0x1000 0x2000 0x1194`).
- **Address Mode**: Choose `Offset (0-based)` (PDU offset `0–65535`) or `PLC Address (1-based)` (PLC address `1–65536`, plus 5/6-digit Modicon notation such as `40001` / `400001`) in **Settings → Modbus Defaults**. The selected mode stays synchronized across the Modbus workbench, Frame Builder (`Address Base`), and Frame Analyzer.

> [!WARNING]
> **Physical Equipment Safety**: Write commands may directly modify register or coil states on connected devices. Target slave IDs, register addresses, and operational safety interlocks should be verified prior to dispatch.

<p align="center">
  <img src="images/modbus-tcp-write-decimal.png" alt="Modbus Register Write Operation" width="720" />
</p>

---

## 4. Cyclic Polling & Traffic Monitoring

- **Cyclic Polling**: Configurable execution interval (ms). Consecutive errors escalate polling state (`Polling → Degraded → Escalated`); if the link remains unavailable past the 30 s recovery window, the session disconnects automatically. Request-level exponential backoff retries are configured separately under **Settings → Modbus Defaults** (disabled by default).
- **Traffic Monitor**: Inspect live Rx/Tx frame streams with a unified **Filter** selector (`All`, `TX`, `RX`, `SYS`, `Err & Warn`, `Errors`, `Warnings`), a **Poll Frames** toggle with configurable sampling rate (default: 1 of every 10 polling cycles), **Auto-Scroll**, **Clear**, and **Export Log...** (CSV / JSON).

---

## 5. Visual Frame Builder & Raw Frame Injection

`Modbus-Tools` decouples offline request composition from session transmission:

- **Visual Frame Builder (Utilities → Frame Builder)**:
  - Assemble requests visually with `Address Base` (`0-Based` / `1-Based`) support and automatic calculation of CRC16 (RTU), MBAP header (TCP), or LRC (ASCII).
  - Inspect structured protocol field decomposition and copy frames in multiple formats: spaced Hex, compact Hex, or C-array syntax (`const uint8_t frame[N] = { ... };`, or `const char frame[] = ":...\r\n";` for ASCII).
  - Send assembled frames to the Frame Analyzer via "Inspect in Analyzer".
- **Active Session Raw Frame Dispatch (Modbus Session View)**:
  - **Raw Frame** mode transmits custom hex bytes on the active Modbus session without PDU assembly.

<p align="center">
  <img src="images/modbus-tcp-frame-builder.png" alt="Modbus Frame Builder" width="720" />
</p>

---

## 6. Frame Analyzer & Live Session Linkage

The **Frame Analyzer** decomposes raw hex byte streams into structured protocol objects:

- **Offline Analysis**: Paste hex byte strings or Modbus ASCII frames (`:...`) to parse Header, Function Code, Exception Codes, Payload, and Checksum fields via heuristic protocol detection or manual override. Start address parsing respects the configured **Address Base** (`0-Based` / `1-Based`) and displays a live `PDU: 0xXXXX (N)` preview.
- **Session Linkage**: Stream responses from an active Modbus session into the analyzer with pause/resume support.
- **Capture History**: Stores previous frames in a collapsible drawer for recall and comparison.

<p align="center">
  <img src="images/frame-analyzer-overview.png" alt="Frame Analyzer Protocol Breakdown" width="720" />
</p>

---

## 7. Register Decoding Grid & Byte Order Matrix

The analyzer translates payload bytes into typed register grids:

- **Supported Data Types**: `Int16`, `UInt16`, `Int32`, `UInt32`, `Float32`, `Float64`.
- **4-Way Byte Order Matrix**:
  - `ABCD`: Big-Endian (Motorola format, standard Modbus default)
  - `CDAB`: Word-Swapped (Mid-Little, common for 32-bit floats in some PLCs such as Schneider / Modicon)
  - `BADC`: Byte-Swapped (Mid-Big)
  - `DCBA`: Total-Swapped Little-Endian (Intel format)
- **Batch Editing & Reset**: Multi-select rows to assign data types; `Delete` or `Backspace` resets customized rows to default.
- **Scaling & Metadata**: Configure custom descriptions and scaling multipliers (`Scale`). Register configurations can be exported/imported via JSON; decoded grid records can be exported to CSV.

<p align="center">
  <img src="images/frame-analyzer-address-scale-description.png" alt="Register Addressing, Scaling, and Description Editing" width="720" />
</p>

---

## 8. Standalone IEEE 754 Converter

Accessible from the Utilities menu:

- Bidirectional conversion: Float32 / Float64 ⇄ Hexadecimal ⇄ Signed / Unsigned Integers.
- Edge-case detection: flags NaN, ±Infinity, and Subnormal values.
- Conversion across all 4 register byte/word order variants.

---

## 9. Generic Network & Serial Debuggers

Utility debuggers for low-level connection diagnostics:

- **TCP Client**: Test raw TCP connectivity and stream transmission.
- **TCP Server**: Listen on a local port, accept multiple inbound client connections, inspect traffic, and send data manually to a selected client.
- **UDP Debugger**: Bind a local socket and transmit/receive unicast datagrams with a configured remote peer.
- **Serial Debugger**: Connect to COM/TTY serial devices with raw Hex / ASCII logging and DTR/RTS control lines.

---

## 10. System Preferences

Organized into tiered subpages under **Settings**:

- **Language**: Dynamically switch between `Follow System`, English, Simplified Chinese (`简体中文`), and Traditional Chinese (`繁體中文`) without restarting.
- **Theme**: Choose between Auto (follow OS appearance), Light, or Dark mode.
- **Modbus Defaults**: Configure request timeout, retry toggle/count/interval, global **Address Mode** (`Offset (0-based)` / `PLC Address (1-based)`), and **Advanced** options (`Unresponsive Threshold` consecutive timeout cutoff, default `3`, `0 = disabled`; and `Poll Frame Sample Rate`, default `10`, `1 = log all`).
- **Diagnostics & Logs**: Switch runtime log level (`Debug` / `Info` / `Warning` / `Error`), open the log or config directory, and reset window layout.
- **Disclaimer**: Review the read-only safety disclaimer.
- **About & Updates**: Toggle automatic update checks, select the update channel (`Stable` / `Pre-release`; config values `stable` / `prerelease`), inspect in-page release notes, and apply updates via platform-specific guidance (Windows automatic installer, Linux terminal command, or macOS download page).
