# ⚡ ESP32 CC-Tool Pro (Flasher & Debugger)

![License](https://img.shields.io/badge/license-GPLv3-blue.svg)
![Platform](https://img.shields.io/badge/platform-ESP32-green.svg)
![Status](https://img.shields.io/badge/status-stable-success.svg)
![AI Support](https://img.shields.io/badge/AI-Gemini-8E75B2.svg)

**A fully web-based Flasher and Debugger for Texas Instruments CCxxxx Microcontrollers (8051 core), powered by an ESP32.**

This tool allows you to flash, verify, dump, and debug TI CC-series chips (including **CC2510**) from a web browser over Wi-Fi. The default programmer is the **M5Stack ATOM Lite** (ESP32-PICO-D4).

> **Note:** This project is a heavily modified and expanded fork of the [ESP_CC_Flasher](https://github.com/atc1441/ESP_CC_Flasher) by [atc1441](https://github.com/atc1441).

<p align="center">
  <img src="assets/flasher-tab.png" width="32%" alt="Flasher Tab" />
  <img src="assets/debugger-tab.png" width="32%" alt="Debugger Tab" />
  <img src="assets/log-tab.png" width="32%" alt="Log Tab" />
</p>

## ✨ Features

### 🔥 Flasher
* **Read/Dump Flash:** Backup existing firmware to a `.bin` file directly to your device.
* **Write Firmware:** Wireless upload and flashing of `.bin` files.
* **Verify:** Ensure data integrity by comparing flash content with the uploaded file.
* **Chip Erase:** Unlock read-protected chips (mass erase).
* **Lock Chip:** Set lock bits to prevent firmware readout.
* **Smart Detection:** Auto-detects Chip Model and Flash size (supports banking up to 256KB).

### 🐛 Debugger (Real-time)
* **Execution Control:** Halt, Resume, and Single Step through instructions.
* **Live Registers:** Real-time view of **PC, ACC, SP, PSW, DPTR**, and **R0-R7** (with Register Bank support).
* **Memory Editor:** View and modify **XDATA/RAM** live via the Hex-Editor.
* **Disassembler:** Integrated 8051 disassembler converts hex codes to Assembly (ASM) for easy tracing.
* **Breakpoints:** Support for hardware breakpoints.

### 🌐 Web Interface
* **Modern UI:** Dark theme, responsive design, fast updates.
* **Multi-Language:** Fully translated into **EN, DE, ES, FR, IT, PL, CS, JA, ZH**.
* **Cross-Platform:** Works in Chrome, Firefox, Safari, Edge (Desktop & Mobile).

## 🔌 Hardware Setup

### ATOM Lite 接线与刷写（CC2510）

断电后，按 ATOM Lite **底部排针的丝印**接线。下表的信号线按 3.3 V 电平直连。[M5Stack ATOM Lite 引脚图](https://docs.m5stack.com/en/core/Atom-Lite) · [TI CC2510 数据手册，第 11 章](https://www.ti.com/lit/ds/symlink/cc2510.pdf#page=68)

| ATOM Lite | CC2510 目标板 | 用途 |
| --- | --- | --- |
| G22 | P2_2 / DC | 调试时钟 |
| G19 | P2_1 / DD | 双向调试数据 |
| G23 | RESET_N | 低电平复位 |
| GND | GND | 共地，目标板独立供电时也要连接 |
| 3V3 | VDD / 3V3 | 仅在用 ATOM 给 3.3 V 目标板供电时连接 |

目标板独立供电时，请断开两板之间的电源线。若目标板工作在低于 3.3 V 的电压，请使用匹配的电平转换器，DD 需支持双向传输。ATOM 的 **5V 和 Grove 红线不可接 CC2510 VDD**。[TI 供电及 I/O 规格](https://www.ti.com/lit/ds/symlink/cc2510.pdf)

1. 用 USB-C 数据线连接 ATOM Lite，在项目目录的 PlatformIO 终端执行以下命令。网页已嵌入固件。

   ```sh
   pio run -e m5stack-atom-lite -t upload
   ```

   也可使用[预编译的 ATOM Lite 烧录器固件](dist/atom-lite-cc-programmer.factory.bin)。在 ESP32 下载工具中选择 ESP32，将这个合并镜像写入 ATOM Lite 的 `0x0000` 地址。

2. 首次启动时，手机或电脑连接 Wi-Fi 热点 `ESP32-CC-Flasher`，密码为 `12345678`，然后访问 `http://192.168.4.1`。也可通过 `pio device monitor -b 115200` 查看地址。
3. 点击「初始化 / 复位」，在芯片详情中确认型号为 **CC2510**，再按实物丝印选择 **CC2510F8（8 KB）、CC2510F16（16 KB）或 CC2510F32（32 KB）**。三者的调试 ID 都是 `0x81`，空白芯片也使用相同 ID。[TI 调试接口规范，表 5](https://www.ti.com/lit/ug/swra124/swra124.pdf#page=7)
4. 如需保留原程序，先点击「读取闪存 (Dump)」并保存下载的 `dump.bin`。点击「烧录」后选择**从地址 0 开始的原始 CC2510 固件 `.bin`**。烧录会整片擦除，写入后自动读回校验。日志出现 `Success: Flash & Verify OK!` 时，目标芯片已复位运行。点击「校验」可单独比较文件与芯片内容。

CC2510 的 Flash 写时序默认按目标板 **26 MHz 晶振**设置。使用其他晶振时，可在所用环境的 `build_flags` 添加例如 `-DCC2510_XOSC_MHZ=24`，重新编译并上传。[TI 写时序表](https://www.ti.com/lit/ug/swra124/swra124.pdf#page=14)

#### 擦除后仍提示锁定

整片擦除会清空原程序和锁定位。若旧版显示 `ERASED` 后又显示 `LOCKED`，先更新 ATOM 固件并重新初始化，避免重复擦除。实测 CC2510 rev 04 在调试复位后可能先返回 `0xB6`。新版在判断锁定前执行一次 NOP 刷新状态，已解锁的样板返回 `0xB2`。[TI 调试锁定位说明，第 69 页](https://www.ti.com/lit/ds/symlink/cc2510.pdf#page=69)

新版擦除时通过 115200 波特率串口记录状态。对 CC2510，程序检查擦除忙和完成状态、复位后的锁定位、内部型号寄存器和 Flash 开头 16 字节。擦除后 CPU 保持暂停，空白芯片没有程序驱动指示灯。

### ESP32-S3 DevKitC-1

Select the `esp32s3` environment for the original board. Its wiring is GPIO4 → DC, GPIO5 → DD, GPIO6 → RESET_N, plus common GND. Both boards take their pin assignments from `platformio.ini` and report them in the web interface.

## 🚀 Installation

1.  **Clone this repository:**
    ```bash
    git clone https://github.com/z9m/ESP32-CC-Tool-Pro.git
    ```
2.  **Open Project:** Open the folder in VS Code with the **PlatformIO** extension installed.
3.  **Flash ESP32:** Connect your ESP32 via USB and click the "Upload" arrow in PlatformIO.
    * *Note: The web interface files are embedded in the firmware PROGMEM, so no separate filesystem upload is required.*

## 📖 Usage

1.  **Power up** the ESP32.
2.  **Initial Setup (AP Mode):**
    * Connect to the WiFi Hotspot: `ESP32-CC-Flasher`
    * Password: `12345678`
3.  **Connect to Home WiFi (Station Mode):**
    * Open the Web GUI at `http://192.168.4.1` (default AP IP).
    * A popup or the settings logic will allow you to enter your local WiFi credentials.
    * Enter your SSID and Password and click **Save**. The ESP32 will reboot and connect to your local network.
4.  **Open the Tool:**
    * Navigate to `http://cc-tool.local` or use the IP address shown in your router or Serial Monitor.

## 🛠 Supported Chips

The tool implements the standard Texas Instruments Debug Interface (2-wire) and works with most 8051-based CC-chips.

* **CC253x Family:** CC2530, CC2531 (common in ZigBee sticks)
* **CC111x Family:** CC1110, CC1111 (Sub-1GHz)
* **CC2510:** CC2510F8, CC2510F16 and CC2510F32, with flash capacity selected from the part marking.
* **CC254x Family:** (Likely compatible, untested)

## 📄 License

This project is licensed under the **GNU General Public License v3.0 (GPLv3)** - see the [LICENSE](LICENSE) file for details.

## 🤝 Acknowledgments

* **Original Author:** Based on the excellent work by [atc1441](https://github.com/atc1441/ESP_CC_Flasher).
* **AI Assistance:** Code refactoring, documentation, and optimization supported by **Gemini AI**.

---
*Disclaimer: This tool is intended for educational and development purposes. Use with care on production devices.*
