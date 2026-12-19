<div align="center">

<img src="assets/logo.svg" alt="Modbus-Tools Logo" width="96">

# Modbus-Tools

**基於 C++20 與 Qt 6 建構的便攜式 Modbus 通訊協定分析與主站診斷工具。**

[![CI](https://github.com/mingyucheng692/Modbus-Tools/actions/workflows/ci.yml/badge.svg)](https://github.com/mingyucheng692/Modbus-Tools/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

[English](README.md) | [简体中文](README_zh-CN.md) | **繁體中文**

<br/>

<img src="docs/images/demo.gif" alt="Modbus-Tools 示範" width="860">

</div>

## 核心特性

| 子系統 | 技術規格與能力 |
|:---|:---|
| **Modbus 主站** | • **通訊鏈路**：Modbus TCP (Client)、Modbus RTU、Modbus ASCII<br/>• **功能碼支援**：`0x01`–`0x06`、`0x0F`、`0x10`<br/>• **診斷與監控**：週期輪詢（故障狀態升級與可選指數退避重試）、統一流量篩選（`All`/`TX`/`RX`/`SYS`/層級）與輪詢訊框取樣及 CSV/JSON 日誌匯出、訊框間隔靜默時間判定 |
| **訊框分析器** | • **訊框解析**：啟發式協定推斷、ADU/PDU 欄位拆解、CRC16/LRC 校驗檢驗、異常碼說明、全域 `0-Based`/`1-Based` 位址基準與起始位址 PDU 即時預覽<br/>• **暫存器表格**：多型態解碼（`Int16/32`、`UInt16/32`、`Float32/64`），支援 4 種位元組/字組序（`ABCD`、`CDAB`、`BADC`、`DCBA`）<br/>• **連動與匯出**：目前工作階段擷取連動、JSON 暫存器設定匯入匯出、CSV 匯出 |
| **實用工具與通用通訊** | • **視覺化訊框建構器**：請求參數互動式組裝、欄位拆解、多格式（緊湊 Hex、空格 Hex、C 陣列）複製匯出<br/>• **IEEE 754 轉換器**：雙向十六進位/浮點/整數換算，支援 NaN / Infinity / 非正規化數 (Subnormal) 識別<br/>• **通用通訊調試**：通用 TCP 用戶端/伺服端、UDP 調試器及 COM/TTY 序列埠調試 |
| **執行階段架構** | • **便攜部署**：設定檔 (`config.ini`)、日誌 (`logs/`) 與 Windows 更新暫存 (`update/`) 儲存於可執行檔同級目錄，應用設定不寫入 Windows 登錄檔<br/>• **並行模型**：「單執行個體單工作階段」處理程序級隔離<br/>• **國際化**：英文、簡體中文與繁體中文執行階段動態切換 |

## 快速上手

### 預編譯執行檔
獨立便攜執行套件發布於 [Releases](https://github.com/mingyucheng692/Modbus-Tools/releases)：
- **Windows (x64)**：便攜壓縮包 (`.zip`)
- **Linux (x86_64, glibc 2.35+)**：自包含便攜執行套件 (`.tar.gz`，內建 Qt 執行階段)

### 從原始碼構建
環境需求：C++20 編譯器、CMake 3.25+、Qt 6.6+ (`Core`, `Concurrent`, `Network`, `SerialPort`, `Svg`, `Widgets`, `LinguistTools`, `Test`)。

```bash
git clone --recursive https://github.com/mingyucheng692/Modbus-Tools.git
cd Modbus-Tools

# 多配置產生器（Visual Studio）
cmake -S . -B build
cmake --build build --config Release --parallel

# 單配置產生器（Linux/macOS Ninja 或 Makefiles）
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

若 CMake 未自動找到 Qt，傳入 `-DCMAKE_PREFIX_PATH=<Qt 安裝目錄>`。
產生器選擇（含 Windows Ninja `Release` 建構所需的 `MODBUS_TOOLS_UPDATER_SHA256` 門禁）、單元測試、AddressSanitizer 與靜態分析見 [CONTRIBUTING.md](CONTRIBUTING.md)。

## 運行邊界與安全規範

- **主站角色約束**：僅提供主動主站/用戶端診斷能力，不包含從站/伺服端模擬。
- **實體設備影響**：寫操作（`0x05`、`0x06`、`0x0F`、`0x10`）可能直接修改所連接設備的暫存器或線圈狀態；下發前需核對目標從站 ID、暫存器偏移及設備安全連鎖狀態。
- **安全適用性**：面向工程研發、實驗室驗證與現場排障，未獲安全完整性等級 (SIL) 或工業安全認證，不適用於人身安全或緊急保護控制迴路（見 [DISCLAIMER.md](DISCLAIMER.md)）。
- **並行與持久化**：採用便攜式目錄結構。多個執行個體並行運作時各處理程序相互隔離，結束時對共享 `config.ini` 依最後寫入覆寫（Last-Write-Wins）規則儲存。

## 文件指引

- [使用手冊](docs/user-guide_zh-TW.md) — 任務導向操作指南、訊框解析與診斷流程
- [開發者與貢獻指南](CONTRIBUTING.md) — 倉庫結構、編譯選項、測試執行與 CI 門禁規範
- [架構決策記錄 (ADR)](docs/adr/README.md) — 核心系統設計與架構紅線
- [免責聲明](DISCLAIMER.md) · [開源授權條款](LICENSE)

## 第三方開源組件與技術堆疊

本工具基於以下開源專案建構：
- [Qt Framework](https://www.qt.io/) (LGPLv3) — 圖形介面、跨平台事件迴圈與網路/序列埠 I/O 通道
- [spdlog](https://github.com/gabime/spdlog) & [{fmt}](https://github.com/fmtlib/fmt) (MIT) — 結構化非同步日誌函式庫
- [GoogleTest](https://github.com/google/googletest) (BSD-3-Clause) — 單元測試、模擬物件與模糊測試套件
- [Lucide Icons](https://lucide.dev/) ([ISC](assets/icons/LICENSE)) — 單色介面向量圖示集
