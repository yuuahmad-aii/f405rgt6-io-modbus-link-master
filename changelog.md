# Changelog

Semua perubahan penting pada project F405RGT6 IO-Link Modbus Gateway akan didokumentasikan di file ini.

Format changelog mengikuti [Keep a Changelog](https://keepachangelog.com/en/1.0.0/) dan versioning menggunakan [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

---

## [1.0.0] - 2026-03-03

### Added (Fitur Baru)

#### Core Modbus Implementation
- ✅ Implementasi **Modbus Master RTU** dengan 5 port RS485
- ✅ State machine per port: DISCONNECTED → DETECTING → OPERATIONAL → ERROR
- ✅ Modbus CRC16 CCITT (0xA001 polynomial) untuk integritas frame
- ✅ Support Modbus function codes:
  - `0x03` - Read Holding Registers
  - `0x06` - Write Single Register  
  - `0x10` - Write Multiple Registers

#### Hardware Support
- ✅ 5× UART/USART interfaces (USART1, USART2, USART3, UART4, USART6)
- ✅ Baud rate 921.6 kbps dengan 9 bits data + even parity
- ✅ RS485 DE/RE pin control (MAX485 transceiver)
- ✅ Dual CAN bus (CAN1, CAN2) - 500 kbps
- ✅ Real-Time Clock (RTC) dengan LSI
- ✅ SD Card interface via SDIO (FatFS support)
- ✅ SPI1 interface
- ✅ USB CDC for debugging & terminal interface

#### I/O & Peripherals
- ✅ User LED (PB5) untuk status indication
- ✅ User Button (PC13) untuk input
- ✅ SD Card detection pin (PB3)
- ✅ GPIO output pins untuk semua Modbus DE control
- ✅ HAL-based GPIO initialization

#### USB Terminal Interface
- ✅ USB CDC device stack
- ✅ Serial monitor debugging via USB
- ✅ Terminal command parser dengan sub-command support
- ✅ Command set:
  - `scan` - Scan dan deteksi slave devices
  - `read <port>` - Read sensor data dari port
  - `write <port> <value>` - Write control value ke port
  - `help` - Tampilkan help message
- ✅ Echo function untuk serial terminal feedback
- ✅ Response formatting dengan newline support

#### Data Structures
- ✅ `IOLink_Port` structure untuk tracking device per port:
  - Port ID, state machine, communication timestamp
  - Vendor ID, device ID, version info
  - Process data (temperature, distance, digital I/O)
  - Timeout counter untuk diagnostics
- ✅ `Port_HW_t` hardware mapping untuk UART dan DE pins
- ✅ RX/TX buffers (64 bytes) dengan CRC handling

#### Port Processing
- ✅ Non-blocking port polling dengan 100ms interval per port
- ✅ Automatic device detection protocol
- ✅ Process data read/write dalam operational state
- ✅ Timeout management dengan error counter
- ✅ Multi-port handling tanpa blocking main loop

#### Clock Configuration
- ✅ System clock 168 MHz via PLL (HSE 8 MHz × 21, div 2)
- ✅ APB1 clock 42 MHz (÷4 dari AHB)
- ✅ APB2 clock 84 MHz (÷2 dari AHB)
- ✅ Flash latency 5 WS
- ✅ SysTick 1ms interrupt

#### Development Support
- ✅ Debug_Print() function untuk USB CDC output
- ✅ Error handler dengan infinite loop
- ✅ Full assert macro support
- ✅ Comprehensive comments dalam source code
- ✅ Hardware abstraction untuk mudah porting

### Changed (Perubahan)

- N/A (Initial release)

### Deprecated (Deprecated)

- N/A

### Removed (Dihapus)

- N/A

### Fixed (Bug Fixes)

- N/A (Initial release)

### Security (Security Fixes)

- N/A

---

## Implementation Details

### Modbus Configuration Specifics

```c
// Baud rate
huart1.Init.BaudRate = 921600;

// Data format: 9 bits, 1 stop, even parity
huart1.Init.WordLength = UART_WORDLENGTH_9B;
huart1.Init.StopBits = UART_STOPBITS_1;
huart1.Init.Parity = UART_PARITY_EVEN;

// RS485 Mode
huart1.Init.Mode = UART_MODE_TX_RX;
```

### Port Hardware Mapping

| Port | UART | DE Pin (GPIO) | Baud Rate |
|------|------|---------------|-----------|
| 1 | USART1 | PA10 (MODBUS1_SEL) | 921.6k |
| 2 | USART2 | PA9 (MODBUS2_SEL) | 921.6k |
| 3 | USART3 | PB1 (MODBUS3_SEL) | 921.6k |
| 4 | UART4 | PC13 (MODBUS4_SEL) | 921.6k |
| 5 | USART6 | ? (MODBUS5_SEL) | 921.6k |

### State Transitions

```
PORT_STATE_DISCONNECTED
    ↓ (manual scan or auto-detect)
PORT_STATE_DETECTING
    ├─ Success → PORT_STATE_OPERATIONAL
    └─ Timeout → PORT_STATE_ERROR
    
PORT_STATE_OPERATIONAL
    ├─ Read OK → stay OPERATIONAL
    └─ Timeout/Error → PORT_STATE_ERROR

PORT_STATE_ERROR
    ↓ (recovery attempt)
    → PORT_STATE_DETECTING
```

### CRC Calculation Algorithm

Menggunakan CRC16 CCITT dengan polynomial 0xA001:
- Initial value: 0xFFFF
- Bit-wise calculation per byte
- LSB-first processing
- Appended di akhir frame: [CRC_Low, CRC_High]

### Terminal Command Processing

1. USB CDC receive interrupt → `USB_CDC_RxHandler()`
2. Character buffering dalam `term_rx_buf[64]`
3. Deteksi newline (\r atau \n)
4. Parse command via `Terminal_ExecuteCommand()`
5. Format response dan transmit ke USB

### Frame Transmission Sequence

```
1. Prepare Modbus frame (ID, Function, Data)
2. Calculate CRC16 dan append ke frame
3. Set RS485 DE pin HIGH (transmit mode)
4. Transmit via UART
5. Set RS485 DE pin LOW (receive mode)
6. Wait untuk response (timeout 20ms)
7. Parse response dan update port data
```

---

## Known Issues & Limitations

### Current Status

### Issue #1: USART5/UART5 Handling
**Status**: Open  
**Description**: Hanya 4 UART yang di-initialize (USART1-4, USART6). Port 5 menggunakan UART5 yang belum dikonfigurasi  
**Workaround**: Tambahkan `MX_UART5_Init()` di main  
**Planned**: v1.1.0

### Issue #2: Terminal Process Disabled
**Status**: Open  
**Description**: `Terminal_Process()` di-comment di main loop untuk fokus pada port processing  
**Impact**: Terminal commands hanya via interrupt handler  
**Planned**: v1.1.0 untuk fixed-time schedule

### Issue #3: SD Card Not Initialized
**Status**: Open  
**Description**: SDIO dan FatFS tidak diinisialisasi dalam main loop  
**Planned**: v1.1.0 - Logging & data storage

### Issue #4: CAN Interfaces Not Used
**Status**: Open  
**Description**: CAN1 & CAN2 diinit tapi tidak digunakan  
**Planned**: v1.1.0 - Industrial fieldbus integration

---

## Future Roadmap

### v1.1.0 (Planned: Q2 2026)

**Features**:
- [ ] Implement proper Terminal_Process() scheduling
- [ ] Add UART5 initialization dan port 5 support
- [ ] SD Card logging system
- [ ] Modbus error recovery mechanism
- [ ] Real-time performance monitoring
- [ ] Enhanced diagnostics & statistics

**Performance**:
- [ ] Reduce latency dengan interrupt-driven UART
- [ ] DMA-based data transfers
- [ ] Optimized CRC calculation (lookup table)

### v1.2.0 (Planned: Q3 2026)

**Features**:
- [ ] CAN gateway integration
- [ ] Advanced IO-Link protocol support
- [ ] Web interface via USB CDC
- [ ] Configuration storage di SD Card

### v2.0.0 (Planned: Q4 2026)

**Major Changes**:
- [ ] RTOS integration (FreeRTOS)
- [ ] Multi-threaded port processing
- [ ] Modular architecture refactoring

---

## Testing Status

### Unit Testing
- [ ] Modbus CRC calculation
- [ ] Frame parsing & validation
- [ ] State machine transitions
- [ ] Terminal command parsing

### Integration Testing  
- [ ] Single port communication
- [ ] Multi-port operation
- [ ] Slave device detection
- [ ] USB CDC communication
- [ ] Data integrity under load

### Hardware Testing
- [ ] RS485 signal integrity
- [ ] CAN bus operation
- [ ] SD Card access
- [ ] RTC functionality
- [ ] Power consumption

---

## Compatibility

### STM32 Devices
- Primary: STM32F405RGT6
- Compatible: STM32F405Rxx (other variants)

### IDE & Toolchain
- STM32CubeIDE 1.19.0+
- STM32CubeMX 6.x+
- ARM GCC Toolchain

### Middleware Versions
- STM32F4xx_HAL v1.27.0+
- FatFS v0.14+
- USB Device library 2.8+

---

## Migration Guide

### From v0.x to v1.0.0

This is the initial release. No migration needed.

---

## Contributors

- **Ahmad Yusuf Maulana** - Initial implementation

---

## Support & Documentation

- **README.md** - Comprehensive project overview
- **Inline comments** - Code documentation
- **STM32 Datasheet** - STM32F405/407 Reference Manual
- **Modbus RTU** - Modicon protocol documentation

---

**Last Updated**: 2026-03-03  
**Version**: 1.0.0  
**Status**: Active Development
