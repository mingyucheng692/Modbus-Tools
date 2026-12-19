# Modbus-Tools 使用手冊

本手冊介紹通訊鏈路設定、暫存器讀寫控制、訊框解析流程與系統設定規範。

---

## 1. 執行環境與儲存架構

`Modbus-Tools` 採用便攜目錄配置，執行階段檔案持久化於可執行檔同級目錄：

- `config.ini`：使用者偏好設定、歷史連線參數與介面狀態
- `logs/`：執行階段診斷日誌（基於 spdlog）
- `update/`：更新套件暫存目錄（Windows 自動安裝程式使用；Linux 提供終端機指令，macOS 跳轉下載頁）

> [!NOTE]
> **多執行個體並行排障**：監控多個實體序列埠或多台 PLC IP 時，可啟動多個應用程式處理程序。各執行個體透過作業系統處理程序邊界隔離；結束時對共享 `config.ini` 依最後寫入覆寫（Last-Write-Wins）規則儲存。從獨立複製的目錄啟動執行個體可隔離 `config.ini`、`logs/` 與 `update/`（各副本需單獨更新）。

---

## 2. 通訊鏈路設定

軟體在統一介面中支援三種傳輸協定：

| 協定類型 | 預設設定 | 通訊協定規範要求與時序特徵 |
|:---|:---|:---|
| **Modbus TCP** | `192.168.10.1:502` | 基於 TCP/IP 通訊，採用 7 位元組 MBAP 標頭（包含交易 ID (Transaction ID)、協定 ID、長度與單元 ID (Unit ID)） |
| **Modbus RTU** | 9600 鮑率，8 資料位元，無校驗 (None)，1 停止位元 | RS-485 / RS-232 序列埠鏈路，依循 3.5 字元時間 (t3.5) 訊框靜默間隔判定與 CRC16 校驗 |
| **Modbus ASCII** | 9600 鮑率，7 資料位元，偶校驗 (Even)，1 停止位元 | 7 資料位元 ASCII 編碼訊框，採用冒號 (`:`) 起始與歸位換行 (`\r\n`) 結尾，校驗採用 LRC |

---

## 3. 暫存器與線圈存取

### 支援的標準功能碼
- **離散量（位元操作）**：
  - `0x01` 讀線圈 (Read Coils) / `0x02` 讀離散輸入 (Read Discrete Inputs)
  - `0x05` 寫單線圈 (Write Single Coil) / `0x0F` 寫多線圈 (Write Multiple Coils)
- **暫存器（字組操作）**：
  - `0x03` 讀保持暫存器 (Read Holding Registers) / `0x04` 讀輸入暫存器 (Read Input Registers)
  - `0x06` 寫單暫存器 (Write Single Register) / `0x10` 寫多暫存器 (Write Multiple Registers)

### 輸入格式規範
- **單值寫入**：請先切換至對應進位模式（`DEC` / `HEX` / `BIN`）後再輸入數值。十六進位支援 `0x` 前綴或 `h`/`H` 後綴，二進位支援可選 `0b` 前綴（如 `1234`、`0x04D2`、`0b0000010011010010`）。
- **多值批次寫入**：在目前選取的進位模式下，支援空格、逗號 (`,`) 或分號 (`;`) 分隔的數值序列（例如 `0x1000 0x2000 0x1194`）。
- **位址模式 (Address Mode)**：可在 **Settings → Modbus Defaults** 中切換 `Offset (0-based)`（PDU 偏移 `0–65535`）或 `PLC Address (1-based)`（PLC 位址 `1–65536`，並支援 5/6 位 Modicon 格式如 `40001` / `400001`），並在 Modbus 工作台、訊框建構器（`Address Base`）與訊框分析器之間保持同步。

> [!WARNING]
> **實體設備風險**：寫線圈與寫暫存器操作可能直接修改所連接設備的暫存器或線圈狀態；下發前需核對目標從站 ID (Slave ID)、暫存器起始位址與系統安全連鎖狀態。

<p align="center">
  <img src="images/modbus-tcp-write-decimal.png" alt="Modbus 暫存器寫入操作介面" width="720" />
</p>

---

## 4. 週期輪詢與通訊流量監控

- **週期性輪詢**：支援設定輪詢間隔（毫秒）。連續失敗時輪詢狀態依 `Polling → Degraded → Escalated` 升級；若鏈路在 30 s 故障恢復等待視窗內持續不可用，則自動中斷工作階段。單次請求的指數退避重試於 **Settings → Modbus Defaults** 中單獨設定（預設關閉）。
- **流量監控器 (Traffic Monitor)**：透過統一的 **Filter** 下拉選單篩選方向或層級（`All` / `TX` / `RX` / `SYS` / `Err & Warn` / `Errors` / `Warnings`），支援 **Poll Frames** 取樣顯示開關（預設每 10 個輪詢週期記錄 1 次）、自動捲動、清空與日誌匯出（CSV / JSON）。

---

## 5. 視覺化訊框建構器與目前工作階段原始訊框傳送

`Modbus-Tools` 將離線請求編組與工作階段傳送解耦：

- **視覺化訊框建構器（Utilities → Frame Builder）**：
  - 透過圖形表單組裝請求參數，支援 `Address Base`（`0-Based` / `1-Based`），自動計算並填入校驗和：CRC16 (RTU)、MBAP 標頭 (TCP) 或 LRC (ASCII)。
  - 檢視結構化通訊協定欄位拆解，支援多格式匯出複製：空格 Hex、緊湊 Hex、或 C 語言陣列 (`const uint8_t frame[N] = { ... };`，ASCII 模式為 `const char frame[] = ":...\r\n";`)。
  - 透過「在分析器中檢視」將建構的訊框推送到訊框分析器。
- **目前工作階段原始訊框傳送（Modbus 工作階段檢視）**：
  - **Raw Frame** 模式在目前 Modbus 工作階段中不經協定組裝傳送自訂十六進位位元組。

<p align="center">
  <img src="images/modbus-tcp-frame-builder.png" alt="Modbus 訊框建構器" width="720" />
</p>

---

## 6. 訊框分析器與工作階段連動

**訊框分析器 (Frame Analyzer)** 負責將十六進位原始位元組訊框解析為結構化協定欄位：

- **離線解析**：貼上十六進位位元組字串或 ASCII 文字訊框（`:...`），支援協定啟發式推斷或手動切換，拆解標頭、功能碼、異常碼、資料酬載與校驗和；起始位址解析遵循目前 **Address Base**（`0-Based` / `1-Based`）並即時預覽 `PDU: 0xXXXX (N)`。
- **目前工作階段連動**：將主介面目前 Modbus 工作階段收到的回應推送到分析器，並支援擷取的暫停與繼續。
- **歷史紀錄管理**：歷史解析紀錄保存在可折疊側邊欄抽屜中，支援快速回溯與清空。

<p align="center">
  <img src="images/frame-analyzer-overview.png" alt="訊框分析器通訊協定欄位拆解" width="720" />
</p>

---

## 7. 暫存器解碼表格與位元組/字組序矩陣

分析器將酬載位元組解碼為依資料型態解碼的暫存器表格：

- **支援資料型態**：`Int16`、`UInt16`、`Int32`、`UInt32`、`Float32`、`Float64`。
- **4 種標準位元組/字組序**：
  - `ABCD`：標準大端 (Big-Endian / Motorola 格式，Modbus 標準預設)
  - `CDAB`：字交換大端 (Word-Swapped / Mid-Little，常見於 Schneider、Modicon 等部分 PLC 的 32 位元浮點數)
  - `BADC`：位元組交換 (Byte-Swapped / Mid-Big)
  - `DCBA`：全位元組交換小端 (Little-Endian / Intel 格式)
- **批次設定與快捷重設**：支援多選列批次設定資料型態；按 `Delete` 或 `Backspace` 可重設選定列為預設型態。
- **縮放係數與描述元資料**：支援為暫存器設定縮放係數 (`Scale`，乘數) 及功能描述。暫存器對應設定支援透過 JSON 匯入匯出；解析後的表格資料支援匯出為 CSV。

<p align="center">
  <img src="images/frame-analyzer-address-scale-description.png" alt="暫存器位址對應、縮放係數與描述編輯" width="720" />
</p>

---

## 8. 獨立 IEEE 754 浮點數轉換器

位於工具箱導覽中，提供 IEEE 754 數值換算：

- **雙向換算**：Float32 / Float64 ⇄ 十六進位位元組 ⇄ 有符號 / 無符號整數。
- **浮點特殊邊界識別**：標註非數 (NaN)、正負無限大 (±Infinity) 與非正規化數 (Subnormal)。
- **位元組/字組序連動**：同步展示 4 種位元組/字組序下的轉換結果，用於對照不同位元組/字組序解析結果。

---

## 9. 底層通用網路與序列埠調試工具

除 Modbus 協定堆疊外，內建底層通訊排障工具：

- **TCP 用戶端**：測試通用 TCP 伺服端網路連通性與雙向資料流收發。
- **TCP 伺服端**：接聽本機指定連接埠，接收多用戶端連線、監控流量並支援手動向指定用戶端傳送資料。
- **UDP 調試器**：繫結本機連接埠，與指定遠端對端進行單播資料包收發測試。
- **序列埠調試器**：開啟 COM/TTY 序列埠裝置，進行原始 Hex / ASCII 資料互動與 DTR/RTS 控制線操作。

---

## 10. 系統偏好設定

設定頁採用分層子頁面結構（**Settings**）：

- **語言 (Language)**：支援跟隨系統 (`Follow System`)、英文 (English)、簡體中文與繁體中文即時切換，無須重新啟動應用程式。
- **主題 (Theme)**：支援自動跟隨系統 (Auto)、淺色模式 (Light) 或深色模式 (Dark)。
- **Modbus 預設參數 (Modbus Defaults)**：設定請求逾時、重試開關/次數/間隔、全域 **Address Mode**（`Offset (0-based)` / `PLC Address (1-based)`），以及 **Advanced** 項目（`Unresponsive Threshold` 連續逾時斷線門檻，預設 `3`、`0 = disabled`；`Poll Frame Sample Rate` 輪詢訊框取樣率，預設 `10`、`1 = log all`）。
- **診斷與日誌 (Diagnostics & Logs)**：切換日誌層級（`Debug` / `Info` / `Warning` / `Error`）、開啟日誌目錄或設定目錄，以及重設視窗版面配置。
- **免責聲明 (Disclaimer)**：檢視唯讀安全免責聲明。
- **關於與更新 (About & Updates)**：開關自動檢查更新、選擇更新通道（`Stable` / `Pre-release`，設定鍵值 `stable` / `prerelease`）、在頁面內檢視版本說明，並依平台提供更新方式（Windows 自動安裝程式 / Linux 終端機指令 / macOS 跳轉下載頁）。
