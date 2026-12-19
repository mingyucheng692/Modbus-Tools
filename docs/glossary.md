# Localization & Terminology Glossary

Single source of truth (SSOT) for engineering terminology across English source strings (`<source>`), Simplified Chinese (`ui/i18n/Modbus-Tools_zh_CN.ts`), Traditional Chinese (`ui/i18n/Modbus-Tools_zh_TW.ts`), and repository documentation.

## Priority Rules

When translating or authoring UI and documentation strings, apply this order:

1. **Regional engineering convention first** — `zh-CN` and `zh-TW` are independent regional locales, not mechanical character conversions.
   - `zh-CN`: Mainland China industrial/PLC and GB/T usage (`帧`, `寄存器`, `字节`, `波特率`, `奇偶校验`, `网关`, `设置`, `连接`, `二进制`, `异常`).
   - `zh-TW`: Taiwan IT/industrial usage (`訊框`, `暫存器`, `位元組`, `鮑率`, `同位檢查`, `閘道`, `設定`, `連線`, `二進位`, `異常`).
2. **Protocol specification accuracy** — Follow Modbus Application Protocol V1.1b3 (IEC 61158) and IEEE 754 semantics (`Transaction ID`, `Unit ID`, `Slave ID`, `Subnormal`, `Control Lines`).
3. **UI clarity & concise labels** — Keep standard industry abbreviations in English (`ID`, `ADU`, `PDU`, `MBAP`, `CRC16`, `LRC`, `TX`, `RX`, `SYS`, `HEX`, `DEC`, `BIN`, `NaN`, `Inf`, `DTR/RTS`, `COM/TTY`, `PLC`, `CSV`, `JSON`).
4. **Single source of truth** — One `<source>`, one `zh-CN` term, and one `zh-TW` term per concept across code, `.ts`, and docs.
5. **Non-translated technical tokens** — Keep protocol names, data-type identifiers, byte/word order codes, address-base tokens, and wire format strings untouched (`Modbus TCP/RTU/ASCII`, `UInt16/Int16/Int32/UInt32/Float32/Float64`, `ABCD/CDAB/BADC/DCBA`, `0-Based/1-Based`, `TX: %1`, `RTT: %1 ms`).

---

## Core Protocol & Field Terms

| English (`EN`) | `zh-CN` | `zh-TW` | Notes |
| :--- | :--- | :--- | :--- |
| Frame | 帧 | 訊框 | Avoid `幀` and mainland `報文` in `zh-TW`; in `zh-CN`, use `报文` only for the application-layer message object (e.g., Frame Builder). |
| ADU / PDU | ADU / PDU | ADU / PDU | Keep acronyms. |
| Header | 报头 | 標頭 | — |
| Payload | 载荷 | 酬載 | Avoid `負載` in `zh-TW`. |
| Transaction ID | 事务 ID | 交易 ID | Avoid `事務 ID`, `事务标识符`, and `交易識別碼` (keep `ID` token per Rule 3). |
| Protocol ID | 协议 ID | 協定 ID | Avoid `协议标识符`, `協定識別碼`, and mixed `通訊協定 ID` (keep `ID` token per Rule 3). |
| Length | 长度 | 長度 | — |
| Slave ID | 从站 ID | 從站 ID | Avoid `从机地址`, `從機位址`, `從站識別碼`. |
| Unit ID | 单元 ID | 單元 ID | Avoid `单元标识`, `單元識別碼`. |
| Function Code | 功能码 | 功能碼 | — |
| Exception | 异常 | 異常 | Avoid `例外` in `zh-TW`. |
| Exception Code | 异常码 | 異常碼 | Avoid `例外碼` in `zh-TW`. |
| Exception Response | 异常响应 | 異常回應 | Avoid `例外回應` in `zh-TW`. |
| Register | 寄存器 | 暫存器 | — |
| Holding / Input Register | 保持寄存器 / 输入寄存器 | 保持暫存器 / 輸入暫存器 | — |
| Coil / Discrete Input | 线圈 / 离散输入 | 線圈 / 離散輸入 | — |
| Checksum | 校验和 | 校驗和 | Keep `CRC16`, `LRC`. |
| Start delimiter ':' | 起始符 ':' | 起始符號 ':' | Shared across analyzer views. |

## Addressing, Data Types & Formats

| English (`EN`) | `zh-CN` | `zh-TW` | Notes |
| :--- | :--- | :--- | :--- |
| Address Base | 地址基准 | 位址基準 | Unify Settings `Address Mode` to `Address Base` in a follow-up UI PR. |
| Offset (0-Based) | 0-Based (偏移地址) | 0-Based (偏移位址) | UI `SettingsPage` source currently uses lowercase `0-based`; Workbench pinned to `0-Based (偏移寻址)` by `I18nWidgetTest`; migrate together. |
| PLC Address (1-Based) | 1-Based (PLC 地址) | 1-Based (PLC 位址) | UI `SettingsPage` source currently uses lowercase `1-based`; Workbench pinned to `1-Based (常规寻址)` by `I18nWidgetTest`; migrate together. |
| Byte / Word Order | 字节/字序 | 位元組/字組序 | Compact label `Order:` uses `字节序:` / `位元組序:`; avoid `端序:`. |
| Decimal | 十进制 | 十進位 | Avoid `十進制` in `zh-TW`. |
| Hexadecimal / Hex / HEX | 十六进制 / `HEX` | 十六進位 / `HEX` | Avoid `16进制`. |
| Binary | 二进制 | 二進位 | Avoid `二進制` in `zh-TW`. |
| Scale | 缩放系数 | 縮放係數 | Multiplier factor; avoid `乘法缩放系数`. |
| Value | 数值 | 數值 | Avoid bare `值` in table headers. |
| Subnormal | 非规格化数 (Subnormal) | 非正規化數 (Subnormal) | Avoid `次正规数` in `zh-CN` and mainland `非規格化數` in `zh-TW` (`次正規數` is also acceptable in TW academic prose). |
| NaN / ±Infinity | NaN / ±Infinity | NaN / ±Infinity | Optional parenthetical explanation in prose only. |
| `<Incomplete>` | `<数据不完整>` | `<資料不完整>` | — |
| `[%1 W%2]` | `[%1 第 %2 字]` | `[%1 第 %2 字組]` | Avoid `[%1 字%2]`. |

## Modules, Controls & Preferences

| English (`EN`) | `zh-CN` | `zh-TW` | Notes |
| :--- | :--- | :--- | :--- |
| Modbus Master | Modbus 主站 | Modbus 主站 | TCP role noted as `Client` / `用戶端`. |
| Utilities | 实用工具 | 實用工具 | Avoid `信号辅助工具` / `Signal Workbench`. |
| Frame Builder | 报文构造器 | 訊框建構器 | Avoid `帧构建器` in `zh-CN` and mainland `報文建構器` in `zh-TW`. |
| Frame Analyzer | 报文分析器 | 訊框分析器 | Avoid `帧分析器` / `協定分析器`. |
| Inspect in Analyzer | 在分析器中查看 | 在分析器中檢視 | Keep same verb when paired with `↗`. |
| Raw Frame | 原始帧 | 原始訊框 | Avoid `物理链路原始帧`. |
| Traffic Monitor | 流量监控 | 流量監控 | — |
| Poll Frames | 轮询帧 | 輪詢訊框 | Avoid `轮询报文` / `輪詢採樣幀` (`幀`). |
| Poll Frame Sample Rate | 轮询帧采样率 | 輪詢訊框取樣率 | Avoid `轮询报文采样率` / `輪詢封包採樣率`. |
| Unresponsive Threshold | 无响应断开阈值 | 無回應斷線門檻 | Default `3`, `0 = disabled`; prefer `門檻` over mainland/academic `閾值` in `zh-TW` UI. |
| Auto-Scroll | 自动滚动 | 自動捲動 | — |
| Clear | 清空 | 清空 | Standardize logs, history, and input boxes to `清空`. |
| History | 历史记录 | 歷史紀錄 | Avoid bare `历史` / `歷史`; use noun `紀錄` (not verb `記錄`) in `zh-TW`. |
| Export Log... | 导出日志... | 匯出日誌... | — |
| Settings | 设置 | 設定 | — |
| Follow System | 跟随系统 | 跟隨系統 | — |
| Modbus Defaults | Modbus 默认参数 | Modbus 預設參數 | — |
| Diagnostics & Logs | 诊断与日志 | 診斷與日誌 | — |
| About & Updates | 关于与更新 | 關於與更新 | — |
| Log Level | 日志级别 | 日誌層級 | Options: `Debug` / `Info` / `Warning` / `Error`. |
| Control Lines (DTR/RTS) | DTR/RTS 控制线 | DTR/RTS 控制線 | Avoid `引脚` / `針腳`. |

## General Communication & UI Vocabulary

High-frequency terms whose regional conventions diverge sharply between `zh-CN` and `zh-TW`:

| English (`EN`) | `zh-CN` | `zh-TW` | Notes |
| :--- | :--- | :--- | :--- |
| Serial Port | 串口 | 序列埠 | — |
| Baud Rate | 波特率 | 鮑率 | — |
| Data Bits | 数据位 | 資料位元 | — |
| Parity | 奇偶校验 | 同位檢查 | — |
| Stop Bits | 停止位 | 停止位元 | — |
| Flow Control | 流控 | 流量控制 | — |
| Client | 客户端 | 用戶端 | — |
| Server | 服务端 | 伺服端 | — |
| Device | 设备 | 裝置 | Avoid `設備` for IT/protocol Device in `zh-TW` (`設備` is reserved for physical Equipment). |
| Data | 数据 | 資料 | — |
| Sample Rate | 采样率 | 取樣率 | — |
| Import / Export | 导入 / 导出 | 匯入 / 匯出 | — |
| Default | 默认 | 預設 | — |

## Connection States & Filters

| English (`EN`) | `zh-CN` | `zh-TW` | Notes |
| :--- | :--- | :--- | :--- |
| Disconnected | 已断开 | 已中斷連線 | Avoid `未连接` / `未連線` for disconnect state. |
| Connecting... | 正在连接... | 正在連線... | — |
| Connected | 已连接 | 已連線 | — |
| Disconnecting... | 正在断开... | 正在中斷連線... | Avoid `正在断开连接...` / `正在斷開...`. |
| Connection failed | 连接失败 | 連線失敗 | Avoid `連接失敗` in `zh-TW`. |
| All / TX / RX / SYS | 全部 / TX / RX / SYS | 全部 / TX / RX / SYS | Keep `TX`/`RX`/`SYS` tokens untranslated in filters. |
| Err & Warn | 错误与警告 | 錯誤與警告 | — |
| Warnings (filter) | 仅警告 | 僅警告 | Keep distinct from diagnostic count label `警告` (split `<source>` in a future UI PR). |

## Standard Modbus Exception Codes

| Code | English (`EN`) | `zh-CN` | `zh-TW` |
| :--- | :--- | :--- | :--- |
| `0x01` | Illegal Function | 非法功能码 | 非法功能碼 |
| `0x02` | Illegal Data Address | 非法数据地址 | 非法資料位址 |
| `0x03` | Illegal Data Value | 非法数据值 | 非法資料值 |
| `0x04` | Server Device Failure | 从站设备故障 | 從站裝置故障 |
| `0x05` | Acknowledge | 确认应答 | 確認應答 |
| `0x06` | Server Device Busy | 从站设备忙碌 | 從站裝置忙碌 |
| `0x07` | Negative Acknowledge | 否定应答 | 否定應答 |
| `0x08` | Memory Parity Error | 存储器奇偶校验错误 | 記憶體同位檢查錯誤 |
| `0x0A` | Gateway Path Unavailable | 网关路径不可用 | 閘道路徑不可用 |
| `0x0B` | Gateway Target Device Failed To Respond | 网关目标设备未响应 | 閘道目標裝置未回應 |
| — | Unknown Exception | 未知异常 | 未知異常 |

> Note: `0x04` and `0x06` historically retain `从站` / `從站` in Chinese UI copy instead of Modbus V1.1b3 `Server` (`服务端` / `伺服端`). `0x04`, `0x06`, and `0x0B` use `裝置` for `Device` in `zh-TW`; `0x07` uses `否定应答` / `否定應答` rather than colloquial `否认` / `否認`.

## Punctuation & Formatting Conventions

> **Pragmatic override note**: The ASCII colon (`:`), ASCII parentheses (`(...)`), and three-dot ellipsis (`...`) rules below are intentional engineering conventions kept for compatibility with existing widget test assertions and monospace alignment — they are not regional CJK full-width typography recommendations.

- **Form labels**: Use ASCII colon `:` without trailing space in Chinese `.ts` strings (matching existing assertions in `I18nWidgetTest.cpp` and `ModbusFrameBuilderWidgetTest.cpp`: `功能码:`, `起始地址:`, `数量:`, `协议:`, `字节序:`, `解码:`). English `<source>` uses ASCII `:`.
- **Log & metric key-value pairs**: Keep ASCII `: ` (`TX: %1`, `RX: %1`, `ERR: %1`, `RTT: %1 ms`, `PDU: 0x%1`).
- **Parenthetical English tokens**: One ASCII space before `(` and ASCII parentheses (`非规格化数 (Subnormal)`, `缩放系数 (Scale)`).
- **Ellipsis**: Three ASCII dots `...` (`Export Log...`, `Disconnecting...`).

## Pending Code / i18n Follow-Ups

- Consolidate duplicate protocol field descriptions shared by `FrameAnalyzerView` and `FrameProjection`, and duplicate exception names shared by `ModbusFrameParser` and `ModbusPagePresenter`.
- Merge `ValueFormatter`'s split translation contexts (`"modbus::analyzer::value_formatter"` vs `"ValueFormatter"`).
- Migrate `SettingsPage` (`Address Mode`) and `ModbusWorkbenchWidget` (`0-Based (偏移寻址)` / `1-Based (常规寻址)`) together with `I18nWidgetTest.cpp` to `Address Base`.
- Split filter label `Warnings` (`仅警告` / `僅警告`) into a distinct `<source>` (e.g., `Warnings Only`).
- Unify `Poll Frames` in `.ts` (currently `轮询采样帧` / `輪詢採樣幀`, containing disallowed `幀` in `zh-TW`) to `轮询帧` / `輪詢訊框`.
- Reconcile the three diverging `0-Based` / `1-Based` translations across Workbench (`0-Based (偏移寻址)`), Frame Builder (`0 基准`), and Settings (`偏移量 (从 0 开始)`), and normalize `0-based`/`1-based` casing in `SettingsPage`.
- Unify `Frame Analyzer` `.ts` strings (currently mixing `报文分析`, `帧分析器`, and `訊框分析器`).
- Sync `.ts` entries with the updated localized `glossary.md` terms (`zh-TW`: `訊框建構器`, `交易 ID`, `協定 ID`, `非正規化數`, `裝置`, `歷史紀錄`, `門檻`, `否定應答`, `二進位`/`十進位`, `酬載`, `清空`; `zh-CN`: `从站 ID`, `单元 ID`, `事务 ID`, `协议 ID`, `否定应答`, `存储器奇偶校验错误`).
- Decide localization policy (translated vs English-only structured log text) for remaining `core/` diagnostics (`ModbusFrameParser`, `RequestValidator`, `ModbusProtocolChecks`, `UpdateManager`, `ConnectionManager`, `ModbusPduBuilder`).
