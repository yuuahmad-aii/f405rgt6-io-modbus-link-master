# F405RGT6 IO-Link Modbus Gateway

Proyek STM32F405RGT6 untuk implementasi IO-Link/Modbus Master dengan support 5 port RS485 dan berbagai interface komunikasi lainnya.

## Overview

Sistem ini beroperasi sebagai **Modbus Master** yang mengelola hingga **5 slave device** melalui komunikasi Modbus RTU berbasis RS485. Setiap port memiliki state machine untuk deteksi perangkat, operasional, dan penanganan error.

### Fitur Utama

- **5 Port Modbus RS485** - Komunikasi dengan slave devices menggunakan MAX485 transceiver
- **State Machine Per Port** - Status tracking: DISCONNECTED → DETECTING → OPERATIONAL
- **USB CDC Terminal** - Interface debugging via USB dengan command terminal
- **CAN Bus Support** - Dual CAN (CAN1, CAN2) untuk komunikasi industrial
- **Real-Time Clock (RTC)** - Sinkronisasi waktu sistem
- **SD Card Interface** - Storage menggunakan FatFS
- **SPI Interface** - Komunikasi dengan peripheral lainnya
- **Modbus CRC** - Kalkulasi CRC16 otomatis untuk integritas data

## Hardware

### MCU & Oscillator
- **µC**: STM32F405RGT6 (Arm Cortex-M4, 168 MHz)
- **Flash**: 1 MB
- **RAM**: 192 KB
- **Osc**: 8 MHz HSE (PLL × 168/4 = 168 MHz)

### Peripheral Interfaces

#### UART/Modbus
| Port | USART | Baud Rate | Config | DE Pin |
|------|-------|-----------|--------|--------|
| 1 | USART1 | 921.6 kbps | 9N1 Even Parity | PA10 |
| 2 | USART2 | 921.6 kbps | 9N1 Even Parity | PA9 |
| 3 | USART3 | 921.6 kbps | 9N1 Even Parity | PB1 |
| 4 | UART4  | 921.6 kbps | 9N1 Even Parity | PC13 |
| 5 | USART6 | 921.6 kbps | 9N1 Even Parity | - |

#### Lainnya
- **CAN1/CAN2**: Dual CAN Bus 500 kbps
- **RTC**: Real-Time Clock dengan LSI
- **SDIO**: SD Card untuk storage data
- **SPI1**: Interface SPI dengan CS pin (PC4)
- **USB**: CDC device untuk terminal monitoring

### GPIO Control
- **USER_LED**: PB5 (LED Status)
- **USER_BTN**: PC13 (User Button)
- **SDIO_DET**: PB3 (SD Card Detection)
- **Modbus DE Pins**: Untuk RS485 transmit enable

## Software Architecture

### State Machine Per Port

```
DISCONNECTED → DETECTING → OPERATIONAL
    ↓            ↓
   ERROR         ERROR
```

- **DISCONNECTED**: Port idle, menunggu perintah scan
- **DETECTING**: Mengirim frame Modbus untuk deteksi slave
- **OPERATIONAL**: Port aktif, membaca sensor & control devices
- **ERROR**: Timeout atau error komunikasi

### Main Loop Process

```c
while(1) {
    IOLink_Port_Process();    // Process 5 port secara bergantian
    // Terminal_Process();    // Uncomment untuk enable terminal
}
```

Setiap port dipoll setiap 100ms untuk non-blocking operation.

### Struktur Data Port

```c
typedef struct {
    uint8_t port_id;                // ID port (0-4)
    IOLink_PortState state;         // State machine
    uint32_t last_comm_time;        // Timestamp komunikasi terakhir
    
    // Device Information (dari Modbus Read)
    uint16_t vendor_id;             // Vendor ID slave
    uint16_t device_id;             // Device Type ID
    uint16_t version;               // Firmware version
    uint16_t pd_in_words;           // Process Data In (from slave)
    uint16_t pd_out_words;          // Process Data Out (to slave)
    
    // Sensor Data
    uint16_t temperature;           
    uint16_t distance;              
    uint8_t digital_inputs;         
    uint8_t digital_outputs;        // Output yang dikirim ke slave
    
    // Diagnostics
    uint16_t timeout_cnt;           // Error counter
} IOLink_Port;
```

### Modbus Protocol

#### Konfigurasi
- **Mode**: RTU (Binary)
- **Baud**: 921.6 kbps
- **Data Bits**: 9
- **Stop Bits**: 1
- **Parity**: Even
- **CRC**: CRC16 CCITT (0xA001 polynomial)

#### Function Codes
- `0x03` - Read Holding Registers
- `0x06` - Write Single Register
- `0x10` - Write Multiple Registers

#### Frame Structure
```
[Slave ID] [Function Code] [Data...] [CRC Low] [CRC High]
```

## USB CDC Terminal Commands

### Available Commands

```bash
scan              # Scan dan deteksi semua slave devices di 5 port
read <port>       # Baca data dari port tertentu (1-5)
write <port> <val> # Tulis value ke port tertentu (1-5)
help              # Tampilkan help message
```

### Contoh

```
> scan
=== HASIL SCAN ===
Port 1: Slave 0x01 - Vendor: 0x1234, Device: 0x5678
Port 2: Slave 0x01 - Vendor: 0x1234, Device: 0x5678
...
==================

> read 1
Port 1 Data: Temperature=25.5°C, Distance=150mm

> write 1 0xFF
Port 1: Wrote 0xFF successfully
```

## Source Files Structure

```
Core/
├── Inc/
│   ├── main.h                    # Header utama
│   └── modbus_io_link.h          # Modbus & IOLink definitions
└── Src/
    ├── main.c                    # Main program (port processing, terminal)
    ├── stm32f4xx_hal_msp.c       # HAL MSP callbacks
    ├── stm32f4xx_it.c            # Interrupt handlers
    ├── system_stm32f4xx.c        # System initialization
    ├── syscalls.c                # Newlib stubs
    └── sysmem.c                  # Memory management

Drivers/
├── CMSIS/                        # ARM CMSIS headers
└── STM32F4xx_HAL_Driver/         # STM32 HAL drivers

USB_DEVICE/                        # USB CDC device stack
FATFS/                             # File system for SD card
Middlewares/                       # 3rd party middleware
```

## Clock Configuration

- **System Clock**: 168 MHz (PLL output)
- **AHB Clock**: 168 MHz
- **APB1 Clock**: 42 MHz (CLK ÷ 4)
- **APB2 Clock**: 84 MHz (CLK ÷ 2)
- **SysTick**: 1 ms interrupt

## Build & Configuration

### Required Tools
- STM32CubeIDE 1.19.0+
- STM32F4xx_DFP device pack
- STM32 HAL drivers
- ARM Toolchain

### Configuration Files
- `*.ioc` - STM32CubeMX project file
- `STM32F405RGTX_FLASH.ld` - Flash linker script
- `STM32F405RGTX_RAM.ld` - RAM linker script

## Development Notes

### Untuk Enable Terminal
Uncomment di `main()`:
```c
// Terminal_Process();  // Uncomment ini
```

### Modbus Response Timeout
Default timeout: **20ms** per port (HAL_UART_Receive timeout)

### Port Processing Interval
Setiap port diproses dengan interval minimal **100ms** untuk avoid blocking

### USB CDC Debug Output
Gunakan `Debug_Print()` function untuk output ke terminal USB

## Dependencies

- STM32F4xx HAL library
- FatFS (File system)
- USB Device middleware
- CMSIS library

## Author

Ahmad Yusuf Maulana  
Created: Mar 3, 2026

## License

Lihat LICENSE file di root directory project
