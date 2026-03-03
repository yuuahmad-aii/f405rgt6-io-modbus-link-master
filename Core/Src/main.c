/* USER CODE BEGIN Header */
/**
 ******************************************************************************
 * @file           : main.c
 * @brief          : Main program body
 ******************************************************************************
 * @attention
 *
 * Copyright (c) 2026 STMicroelectronics.
 * All rights reserved.
 *
 * This software is licensed under terms that can be found in the LICENSE file
 * in the root directory of this software component.
 * If no LICENSE file comes with this software, it is provided AS-IS.
 *
 ******************************************************************************
 */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "fatfs.h"
#include "usb_device.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "modbus_io_link.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
CAN_HandleTypeDef hcan1;
CAN_HandleTypeDef hcan2;

RTC_HandleTypeDef hrtc;

SD_HandleTypeDef hsd;

SPI_HandleTypeDef hspi1;

UART_HandleTypeDef huart4;
UART_HandleTypeDef huart1;
UART_HandleTypeDef huart2;
UART_HandleTypeDef huart3;
UART_HandleTypeDef huart6;

/* USER CODE BEGIN PV */
IOLink_Port ports[5]; // Array untuk menyimpan status ke-5 port
uint8_t rx_buffer[64];
uint8_t tx_buffer[64];

// Struktur pemetaan hardware (UART & GPIO) untuk 5 port
typedef struct {
	UART_HandleTypeDef *huart;
	GPIO_TypeDef *de_port;
	uint16_t de_pin;
} Port_HW_t;

// Asumsi deklarasi huart1 s/d huart5 (sesuaikan dengan nama di CubeMX Anda)
extern UART_HandleTypeDef huart1;
extern UART_HandleTypeDef huart2;
extern UART_HandleTypeDef huart3;
extern UART_HandleTypeDef huart4;
extern UART_HandleTypeDef huart5;

// Pemetaan masing-masing port ke Pin DE/RE MAX485
Port_HW_t port_hw[5] = { { &huart1, MODBUS1_SEL_GPIO_Port, MODBUS1_SEL_Pin }, {
		&huart2, MODBUS2_SEL_GPIO_Port, MODBUS2_SEL_Pin }, { &huart3,
		MODBUS3_SEL_GPIO_Port, MODBUS3_SEL_Pin }, { &huart4,
		MODBUS4_SEL_GPIO_Port, MODBUS4_SEL_Pin }, { &huart5,
		MODBUS5_SEL_GPIO_Port, MODBUS5_SEL_Pin } };

// Buffer untuk Parser Serial Terminal Monitor
char term_rx_buf[64];
uint8_t term_rx_idx = 0;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_CAN1_Init(void);
static void MX_CAN2_Init(void);
static void MX_RTC_Init(void);
static void MX_SDIO_SD_Init(void);
static void MX_SPI1_Init(void);
static void MX_UART4_Init(void);
static void MX_USART1_UART_Init(void);
static void MX_USART2_UART_Init(void);
static void MX_USART3_UART_Init(void);
static void MX_USART6_UART_Init(void);
/* USER CODE BEGIN PFP */
void Master_SendFrame(UART_HandleTypeDef *huart, GPIO_TypeDef *GPIOx,
		uint16_t GPIO_Pin, uint8_t *frame, uint16_t len);
void IOLink_Port_Process(void);
void Terminal_Process(void);
void Terminal_ExecuteCommand(char *cmd);
void Debug_Print(char *str);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
void Master_SendFrame(UART_HandleTypeDef *huart, GPIO_TypeDef *GPIOx,
		uint16_t GPIO_Pin, uint8_t *frame, uint16_t len) {
	// Tambahkan CRC
	uint16_t crc = Modbus_CalculateCRC(frame, len);
	frame[len] = crc & 0xFF;         // CRC Low
	frame[len + 1] = (crc >> 8) & 0xFF; // CRC High

	// Set RS485 ke mode Transmit (HIGH)
	HAL_GPIO_WritePin(GPIOx, GPIO_Pin, GPIO_PIN_SET);

	HAL_UART_Transmit(huart, frame, len + 2, 100);

	// Set RS485 kembali ke mode Receive (LOW)
	HAL_GPIO_WritePin(GPIOx, GPIO_Pin, GPIO_PIN_RESET);
}

// ------------------- SERIAL MONITOR TERMINAL (USB CDC) -------------------
void Debug_Print(char* str) {
    // Fungsi CDC_Transmit_FS dapat mengembalikan status BUSY jika buffer USB host belum siap.
    // Loop retry digunakan agar karakter tidak terpotong (hilang).
    uint8_t result;
    uint32_t timeout = 0x0FFF;
    do {
        result = CDC_Transmit_FS((uint8_t*)str, strlen(str));
        timeout--;
    } while(result == USBD_BUSY && timeout > 0);
}

void IOLink_Port_Process(void) {
	uint32_t tick = HAL_GetTick();

	// Loop untuk memproses kelima port secara bergantian
	for (int i = 0; i < 5; i++) {
		// Polling setiap 100ms per port agar antrian tidak memblokir (blocking)
		if (tick - ports[i].last_comm_time < 100)
			continue;
		ports[i].last_comm_time = tick;

		switch (ports[i].state) {
		case PORT_STATE_DISCONNECTED:
		case PORT_STATE_DETECTING:
			tx_buffer[0] = 0x01; // Slave ID
			tx_buffer[1] = FUNC_READ_HOLDING;
			tx_buffer[2] = 0x00; // Alamat High
			tx_buffer[3] = 0x00; // Alamat Low
			tx_buffer[4] = 0x00; // Jumlah Word High
			tx_buffer[5] = 0x05; // Jumlah Word Low

			Master_SendFrame(port_hw[i].huart, port_hw[i].de_port,
					port_hw[i].de_pin, tx_buffer, 6);

			if (HAL_UART_Receive(port_hw[i].huart, rx_buffer, 15, 20)
					== HAL_OK) {
				if (rx_buffer[1] == FUNC_READ_HOLDING
						&& Modbus_CalculateCRC(rx_buffer, 13)
								== ((rx_buffer[14] << 8) | rx_buffer[13])) {
					ports[i].vendor_id = (rx_buffer[3] << 8) | rx_buffer[4];
					ports[i].device_id = (rx_buffer[5] << 8) | rx_buffer[6];
					ports[i].pd_in_words = (rx_buffer[9] << 8) | rx_buffer[10];
					ports[i].pd_out_words = (rx_buffer[11] << 8)
							| rx_buffer[12];

					ports[i].state = PORT_STATE_OPERATIONAL;
					ports[i].timeout_cnt = 0;

					// Kirim Notifikasi Auto-Detect ke Serial PC
					char msg[64];
					sprintf(msg,
							"\r\n[!] Port %d: Device Terhubung (ID: 0x%04X)\r\n",
							i + 1, ports[i].device_id);
					Debug_Print(msg);
				}
			}
			break;

		case PORT_STATE_OPERATIONAL:
			// --- BACA SENSOR (PROCESS DATA IN) ---
			tx_buffer[0] = 0x01;
			tx_buffer[1] = FUNC_READ_HOLDING;
			tx_buffer[2] = 0x10; // 0x1000
			tx_buffer[3] = 0x00;
			tx_buffer[4] = 0x00;
			tx_buffer[5] = 0x03; // 3 Word

			Master_SendFrame(port_hw[i].huart, port_hw[i].de_port,
					port_hw[i].de_pin, tx_buffer, 6);

			if (HAL_UART_Receive(port_hw[i].huart, rx_buffer, 11, 20)
					== HAL_OK) {
				ports[i].timeout_cnt = 0;
				ports[i].temperature = (rx_buffer[3] << 8) | rx_buffer[4];
				ports[i].distance = (rx_buffer[5] << 8) | rx_buffer[6];
				ports[i].digital_inputs = rx_buffer[8];
			} else {
				ports[i].timeout_cnt++;
			}

			// --- TULIS AKTUATOR (PROCESS DATA OUT) ---
			HAL_Delay(5); // Kasih jeda sesaat bagi slave
			tx_buffer[0] = 0x01;
			tx_buffer[1] = FUNC_WRITE_SINGLE;
			tx_buffer[2] = 0x20; // 0x2000
			tx_buffer[3] = 0x00;
			tx_buffer[4] = 0x00;
			tx_buffer[5] = ports[i].digital_outputs;

			Master_SendFrame(port_hw[i].huart, port_hw[i].de_port,
					port_hw[i].de_pin, tx_buffer, 6);

			if (HAL_UART_Receive(port_hw[i].huart, rx_buffer, 8, 20)
					!= HAL_OK) {
				ports[i].timeout_cnt++;
			}

			// Fallback otomatis jika device dicabut (Hot-Swappable)
			if (ports[i].timeout_cnt > 5) {
				ports[i].state = PORT_STATE_DISCONNECTED;
				char msg[64];
				sprintf(msg, "\r\n[!] Port %d: Device Terputus!\r\n", i + 1);
				Debug_Print(msg);
			}
			break;
		}
	}
}

void Terminal_ExecuteCommand(char *cmd) {
	char response[128];
	if (strncmp(cmd, "scan", 4) == 0) {
		Debug_Print("\r\n=== HASIL SCAN ===\r\n");
		for (int i = 0; i < 5; i++) {
			if (ports[i].state == PORT_STATE_OPERATIONAL) {
				sprintf(response,
						"Port %d: Connected [VID: 0x%04X, PID: 0x%04X]\r\n",
						i + 1, ports[i].vendor_id, ports[i].device_id);
			} else {
				sprintf(response, "Port %d: Disconnected\r\n", i + 1);
			}
			Debug_Print(response);
		}
		Debug_Print("==================\r\n");
	} else if (strncmp(cmd, "read", 4) == 0) {
		int p;
		if (sscanf(cmd, "read %d", &p) == 1 && p >= 1 && p <= 5) {
			int i = p - 1; // Konversi ke index array (0-4)
			if (ports[i].state == PORT_STATE_OPERATIONAL) {
				sprintf(response,
						"Port %d Data -> Temp: %d, Dist: %d, DI: 0x%02X\r\n", p,
						ports[i].temperature, ports[i].distance,
						ports[i].digital_inputs);
			} else {
				sprintf(response, "Port %d is offline.\r\n", p);
			}
			Debug_Print(response);
		} else {
			Debug_Print("Format salah. Gunakan: read <1-5>\r\n");
		}
	} else if (strncmp(cmd, "write", 5) == 0) {
		int p, val;
		if (sscanf(cmd, "write %d %d", &p, &val) == 2 && p >= 1 && p <= 5) {
			ports[p - 1].digital_outputs = (uint8_t) val;
			sprintf(response, "Port %d DO diset ke: %d\r\n", p, val);
			Debug_Print(response);
		} else {
			Debug_Print("Format salah. Gunakan: write <port 1-5> <value>\r\n");
		}
	} else {
		Debug_Print(
				"Perintah tidak dikenali.\r\nCommand list:\r\n - scan\r\n - read <port>\r\n - write <port> <val>\r\n");
	}
}

// Handler ini akan dipanggil otomatis saat ada data masuk dari USB CDC
void USB_CDC_RxHandler(uint8_t* buf, uint32_t len) {
    for(uint32_t i = 0; i < len; i++) {
        uint8_t term_rx_char = buf[i];

        // Echo kembali ke PC agar teks yang diketik nampak di monitor (opsional)
        CDC_Transmit_FS(&term_rx_char, 1);

        if (term_rx_char == '\r' || term_rx_char == '\n') {
            Debug_Print("\n"); // Baris baru
            term_rx_buf[term_rx_idx] = '\0'; // Tutup string
            if (term_rx_idx > 0) {
                Terminal_ExecuteCommand(term_rx_buf);
                term_rx_idx = 0; // Reset index untuk perintah selanjutnya
            }
        } else {
            // Simpan ke buffer jika belum penuh
            if (term_rx_idx < 63) term_rx_buf[term_rx_idx++] = term_rx_char;
        }
    }
}
/* USER CODE END 0 */

/**
 * @brief  The application entry point.
 * @retval int
 */
int main(void) {

	/* USER CODE BEGIN 1 */

	/* USER CODE END 1 */

	/* MCU Configuration--------------------------------------------------------*/

	/* Reset of all peripherals, Initializes the Flash interface and the Systick. */
	HAL_Init();

	/* USER CODE BEGIN Init */

	/* USER CODE END Init */

	/* Configure the system clock */
	SystemClock_Config();

	/* USER CODE BEGIN SysInit */

	/* USER CODE END SysInit */

	/* Initialize all configured peripherals */
	MX_GPIO_Init();
	MX_CAN1_Init();
	MX_CAN2_Init();
	MX_RTC_Init();
	MX_SDIO_SD_Init();
	MX_SPI1_Init();
	MX_UART4_Init();
	MX_USART1_UART_Init();
	MX_USART2_UART_Init();
	MX_USART3_UART_Init();
	MX_USART6_UART_Init();
	MX_FATFS_Init();
	MX_USB_DEVICE_Init();
	/* USER CODE BEGIN 2 */

	/* USER CODE END 2 */

	/* Infinite loop */
	/* USER CODE BEGIN WHILE */
	while (1) {
		IOLink_Port_Process();
//		Terminal_Process();
		/* USER CODE END WHILE */

		/* USER CODE BEGIN 3 */
	}
	/* USER CODE END 3 */
}

/**
 * @brief System Clock Configuration
 * @retval None
 */
void SystemClock_Config(void) {
	RCC_OscInitTypeDef RCC_OscInitStruct = { 0 };
	RCC_ClkInitTypeDef RCC_ClkInitStruct = { 0 };

	/** Configure the main internal regulator output voltage
	 */
	__HAL_RCC_PWR_CLK_ENABLE();
	__HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

	/** Initializes the RCC Oscillators according to the specified parameters
	 * in the RCC_OscInitTypeDef structure.
	 */
	RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_LSI
			| RCC_OSCILLATORTYPE_HSE;
	RCC_OscInitStruct.HSEState = RCC_HSE_ON;
	RCC_OscInitStruct.LSIState = RCC_LSI_ON;
	RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
	RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
	RCC_OscInitStruct.PLL.PLLM = 4;
	RCC_OscInitStruct.PLL.PLLN = 168;
	RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
	RCC_OscInitStruct.PLL.PLLQ = 7;
	if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK) {
		Error_Handler();
	}

	/** Initializes the CPU, AHB and APB buses clocks
	 */
	RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK
			| RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
	RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
	RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
	RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
	RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;

	if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5) != HAL_OK) {
		Error_Handler();
	}
}

/**
 * @brief CAN1 Initialization Function
 * @param None
 * @retval None
 */
static void MX_CAN1_Init(void) {

	/* USER CODE BEGIN CAN1_Init 0 */

	/* USER CODE END CAN1_Init 0 */

	/* USER CODE BEGIN CAN1_Init 1 */

	/* USER CODE END CAN1_Init 1 */
	hcan1.Instance = CAN1;
	hcan1.Init.Prescaler = 16;
	hcan1.Init.Mode = CAN_MODE_NORMAL;
	hcan1.Init.SyncJumpWidth = CAN_SJW_1TQ;
	hcan1.Init.TimeSeg1 = CAN_BS1_1TQ;
	hcan1.Init.TimeSeg2 = CAN_BS2_1TQ;
	hcan1.Init.TimeTriggeredMode = DISABLE;
	hcan1.Init.AutoBusOff = DISABLE;
	hcan1.Init.AutoWakeUp = DISABLE;
	hcan1.Init.AutoRetransmission = DISABLE;
	hcan1.Init.ReceiveFifoLocked = DISABLE;
	hcan1.Init.TransmitFifoPriority = DISABLE;
	if (HAL_CAN_Init(&hcan1) != HAL_OK) {
		Error_Handler();
	}
	/* USER CODE BEGIN CAN1_Init 2 */

	/* USER CODE END CAN1_Init 2 */

}

/**
 * @brief CAN2 Initialization Function
 * @param None
 * @retval None
 */
static void MX_CAN2_Init(void) {

	/* USER CODE BEGIN CAN2_Init 0 */

	/* USER CODE END CAN2_Init 0 */

	/* USER CODE BEGIN CAN2_Init 1 */

	/* USER CODE END CAN2_Init 1 */
	hcan2.Instance = CAN2;
	hcan2.Init.Prescaler = 16;
	hcan2.Init.Mode = CAN_MODE_NORMAL;
	hcan2.Init.SyncJumpWidth = CAN_SJW_1TQ;
	hcan2.Init.TimeSeg1 = CAN_BS1_1TQ;
	hcan2.Init.TimeSeg2 = CAN_BS2_1TQ;
	hcan2.Init.TimeTriggeredMode = DISABLE;
	hcan2.Init.AutoBusOff = DISABLE;
	hcan2.Init.AutoWakeUp = DISABLE;
	hcan2.Init.AutoRetransmission = DISABLE;
	hcan2.Init.ReceiveFifoLocked = DISABLE;
	hcan2.Init.TransmitFifoPriority = DISABLE;
	if (HAL_CAN_Init(&hcan2) != HAL_OK) {
		Error_Handler();
	}
	/* USER CODE BEGIN CAN2_Init 2 */

	/* USER CODE END CAN2_Init 2 */

}

/**
 * @brief RTC Initialization Function
 * @param None
 * @retval None
 */
static void MX_RTC_Init(void) {

	/* USER CODE BEGIN RTC_Init 0 */

	/* USER CODE END RTC_Init 0 */

	RTC_TimeTypeDef sTime = { 0 };
	RTC_DateTypeDef sDate = { 0 };

	/* USER CODE BEGIN RTC_Init 1 */

	/* USER CODE END RTC_Init 1 */

	/** Initialize RTC Only
	 */
	hrtc.Instance = RTC;
	hrtc.Init.HourFormat = RTC_HOURFORMAT_24;
	hrtc.Init.AsynchPrediv = 127;
	hrtc.Init.SynchPrediv = 255;
	hrtc.Init.OutPut = RTC_OUTPUT_DISABLE;
	hrtc.Init.OutPutPolarity = RTC_OUTPUT_POLARITY_HIGH;
	hrtc.Init.OutPutType = RTC_OUTPUT_TYPE_OPENDRAIN;
	if (HAL_RTC_Init(&hrtc) != HAL_OK) {
		Error_Handler();
	}

	/* USER CODE BEGIN Check_RTC_BKUP */

	/* USER CODE END Check_RTC_BKUP */

	/** Initialize RTC and set the Time and Date
	 */
	sTime.Hours = 0x0;
	sTime.Minutes = 0x0;
	sTime.Seconds = 0x0;
	sTime.DayLightSaving = RTC_DAYLIGHTSAVING_NONE;
	sTime.StoreOperation = RTC_STOREOPERATION_RESET;
	if (HAL_RTC_SetTime(&hrtc, &sTime, RTC_FORMAT_BCD) != HAL_OK) {
		Error_Handler();
	}
	sDate.WeekDay = RTC_WEEKDAY_MONDAY;
	sDate.Month = RTC_MONTH_JANUARY;
	sDate.Date = 0x1;
	sDate.Year = 0x0;

	if (HAL_RTC_SetDate(&hrtc, &sDate, RTC_FORMAT_BCD) != HAL_OK) {
		Error_Handler();
	}
	/* USER CODE BEGIN RTC_Init 2 */

	/* USER CODE END RTC_Init 2 */

}

/**
 * @brief SDIO Initialization Function
 * @param None
 * @retval None
 */
static void MX_SDIO_SD_Init(void) {

	/* USER CODE BEGIN SDIO_Init 0 */

	/* USER CODE END SDIO_Init 0 */

	/* USER CODE BEGIN SDIO_Init 1 */

	/* USER CODE END SDIO_Init 1 */
	hsd.Instance = SDIO;
	hsd.Init.ClockEdge = SDIO_CLOCK_EDGE_RISING;
	hsd.Init.ClockBypass = SDIO_CLOCK_BYPASS_DISABLE;
	hsd.Init.ClockPowerSave = SDIO_CLOCK_POWER_SAVE_DISABLE;
	hsd.Init.BusWide = SDIO_BUS_WIDE_1B;
	hsd.Init.HardwareFlowControl = SDIO_HARDWARE_FLOW_CONTROL_DISABLE;
	hsd.Init.ClockDiv = 0;
	/* USER CODE BEGIN SDIO_Init 2 */

	/* USER CODE END SDIO_Init 2 */

}

/**
 * @brief SPI1 Initialization Function
 * @param None
 * @retval None
 */
static void MX_SPI1_Init(void) {

	/* USER CODE BEGIN SPI1_Init 0 */

	/* USER CODE END SPI1_Init 0 */

	/* USER CODE BEGIN SPI1_Init 1 */

	/* USER CODE END SPI1_Init 1 */
	/* SPI1 parameter configuration*/
	hspi1.Instance = SPI1;
	hspi1.Init.Mode = SPI_MODE_MASTER;
	hspi1.Init.Direction = SPI_DIRECTION_1LINE;
	hspi1.Init.DataSize = SPI_DATASIZE_8BIT;
	hspi1.Init.CLKPolarity = SPI_POLARITY_LOW;
	hspi1.Init.CLKPhase = SPI_PHASE_1EDGE;
	hspi1.Init.NSS = SPI_NSS_SOFT;
	hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_2;
	hspi1.Init.FirstBit = SPI_FIRSTBIT_MSB;
	hspi1.Init.TIMode = SPI_TIMODE_DISABLE;
	hspi1.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
	hspi1.Init.CRCPolynomial = 10;
	if (HAL_SPI_Init(&hspi1) != HAL_OK) {
		Error_Handler();
	}
	/* USER CODE BEGIN SPI1_Init 2 */

	/* USER CODE END SPI1_Init 2 */

}

/**
 * @brief UART4 Initialization Function
 * @param None
 * @retval None
 */
static void MX_UART4_Init(void) {

	/* USER CODE BEGIN UART4_Init 0 */

	/* USER CODE END UART4_Init 0 */

	/* USER CODE BEGIN UART4_Init 1 */

	/* USER CODE END UART4_Init 1 */
	huart4.Instance = UART4;
	huart4.Init.BaudRate = 921600;
	huart4.Init.WordLength = UART_WORDLENGTH_9B;
	huart4.Init.StopBits = UART_STOPBITS_1;
	huart4.Init.Parity = UART_PARITY_EVEN;
	huart4.Init.Mode = UART_MODE_TX_RX;
	huart4.Init.HwFlowCtl = UART_HWCONTROL_NONE;
	huart4.Init.OverSampling = UART_OVERSAMPLING_16;
	if (HAL_UART_Init(&huart4) != HAL_OK) {
		Error_Handler();
	}
	/* USER CODE BEGIN UART4_Init 2 */

	/* USER CODE END UART4_Init 2 */

}

/**
 * @brief USART1 Initialization Function
 * @param None
 * @retval None
 */
static void MX_USART1_UART_Init(void) {

	/* USER CODE BEGIN USART1_Init 0 */

	/* USER CODE END USART1_Init 0 */

	/* USER CODE BEGIN USART1_Init 1 */

	/* USER CODE END USART1_Init 1 */
	huart1.Instance = USART1;
	huart1.Init.BaudRate = 921600;
	huart1.Init.WordLength = UART_WORDLENGTH_9B;
	huart1.Init.StopBits = UART_STOPBITS_1;
	huart1.Init.Parity = UART_PARITY_EVEN;
	huart1.Init.Mode = UART_MODE_TX_RX;
	huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
	huart1.Init.OverSampling = UART_OVERSAMPLING_16;
	if (HAL_UART_Init(&huart1) != HAL_OK) {
		Error_Handler();
	}
	/* USER CODE BEGIN USART1_Init 2 */

	/* USER CODE END USART1_Init 2 */

}

/**
 * @brief USART2 Initialization Function
 * @param None
 * @retval None
 */
static void MX_USART2_UART_Init(void) {

	/* USER CODE BEGIN USART2_Init 0 */

	/* USER CODE END USART2_Init 0 */

	/* USER CODE BEGIN USART2_Init 1 */

	/* USER CODE END USART2_Init 1 */
	huart2.Instance = USART2;
	huart2.Init.BaudRate = 921600;
	huart2.Init.WordLength = UART_WORDLENGTH_9B;
	huart2.Init.StopBits = UART_STOPBITS_1;
	huart2.Init.Parity = UART_PARITY_EVEN;
	huart2.Init.Mode = UART_MODE_TX_RX;
	huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
	huart2.Init.OverSampling = UART_OVERSAMPLING_16;
	if (HAL_UART_Init(&huart2) != HAL_OK) {
		Error_Handler();
	}
	/* USER CODE BEGIN USART2_Init 2 */

	/* USER CODE END USART2_Init 2 */

}

/**
 * @brief USART3 Initialization Function
 * @param None
 * @retval None
 */
static void MX_USART3_UART_Init(void) {

	/* USER CODE BEGIN USART3_Init 0 */

	/* USER CODE END USART3_Init 0 */

	/* USER CODE BEGIN USART3_Init 1 */

	/* USER CODE END USART3_Init 1 */
	huart3.Instance = USART3;
	huart3.Init.BaudRate = 921600;
	huart3.Init.WordLength = UART_WORDLENGTH_9B;
	huart3.Init.StopBits = UART_STOPBITS_1;
	huart3.Init.Parity = UART_PARITY_EVEN;
	huart3.Init.Mode = UART_MODE_TX_RX;
	huart3.Init.HwFlowCtl = UART_HWCONTROL_NONE;
	huart3.Init.OverSampling = UART_OVERSAMPLING_16;
	if (HAL_UART_Init(&huart3) != HAL_OK) {
		Error_Handler();
	}
	/* USER CODE BEGIN USART3_Init 2 */

	/* USER CODE END USART3_Init 2 */

}

/**
 * @brief USART6 Initialization Function
 * @param None
 * @retval None
 */
static void MX_USART6_UART_Init(void) {

	/* USER CODE BEGIN USART6_Init 0 */

	/* USER CODE END USART6_Init 0 */

	/* USER CODE BEGIN USART6_Init 1 */

	/* USER CODE END USART6_Init 1 */
	huart6.Instance = USART6;
	huart6.Init.BaudRate = 921600;
	huart6.Init.WordLength = UART_WORDLENGTH_9B;
	huart6.Init.StopBits = UART_STOPBITS_1;
	huart6.Init.Parity = UART_PARITY_EVEN;
	huart6.Init.Mode = UART_MODE_TX_RX;
	huart6.Init.HwFlowCtl = UART_HWCONTROL_NONE;
	huart6.Init.OverSampling = UART_OVERSAMPLING_16;
	if (HAL_UART_Init(&huart6) != HAL_OK) {
		Error_Handler();
	}
	/* USER CODE BEGIN USART6_Init 2 */

	/* USER CODE END USART6_Init 2 */

}

/**
 * @brief GPIO Initialization Function
 * @param None
 * @retval None
 */
static void MX_GPIO_Init(void) {
	GPIO_InitTypeDef GPIO_InitStruct = { 0 };
	/* USER CODE BEGIN MX_GPIO_Init_1 */

	/* USER CODE END MX_GPIO_Init_1 */

	/* GPIO Ports Clock Enable */
	__HAL_RCC_GPIOC_CLK_ENABLE();
	__HAL_RCC_GPIOH_CLK_ENABLE();
	__HAL_RCC_GPIOA_CLK_ENABLE();
	__HAL_RCC_GPIOB_CLK_ENABLE();
	__HAL_RCC_GPIOD_CLK_ENABLE();

	/*Configure GPIO pin Output Level */
	HAL_GPIO_WritePin(GPIOC, MODBUS4_SEL_Pin | SPI1_CS_Pin, GPIO_PIN_RESET);

	/*Configure GPIO pin Output Level */
	HAL_GPIO_WritePin(GPIOA, MODBUS2_SEL_Pin | MODBUS1_SEL_Pin, GPIO_PIN_RESET);

	/*Configure GPIO pin Output Level */
	HAL_GPIO_WritePin(GPIOB, MODBUS3_SEL_Pin | USER_LED_Pin | MODBUS6_SEL_Pin,
			GPIO_PIN_RESET);

	/*Configure GPIO pin : USER_BTN_Pin */
	GPIO_InitStruct.Pin = USER_BTN_Pin;
	GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
	GPIO_InitStruct.Pull = GPIO_NOPULL;
	HAL_GPIO_Init(USER_BTN_GPIO_Port, &GPIO_InitStruct);

	/*Configure GPIO pins : MODBUS4_SEL_Pin SPI1_CS_Pin */
	GPIO_InitStruct.Pin = MODBUS4_SEL_Pin | SPI1_CS_Pin;
	GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
	GPIO_InitStruct.Pull = GPIO_NOPULL;
	GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
	HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

	/*Configure GPIO pins : MODBUS2_SEL_Pin MODBUS1_SEL_Pin */
	GPIO_InitStruct.Pin = MODBUS2_SEL_Pin | MODBUS1_SEL_Pin;
	GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
	GPIO_InitStruct.Pull = GPIO_NOPULL;
	GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
	HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

	/*Configure GPIO pins : MODBUS3_SEL_Pin USER_LED_Pin MODBUS6_SEL_Pin */
	GPIO_InitStruct.Pin = MODBUS3_SEL_Pin | USER_LED_Pin | MODBUS6_SEL_Pin;
	GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
	GPIO_InitStruct.Pull = GPIO_NOPULL;
	GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
	HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

	/*Configure GPIO pin : SDIO_DET_Pin */
	GPIO_InitStruct.Pin = SDIO_DET_Pin;
	GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
	GPIO_InitStruct.Pull = GPIO_NOPULL;
	HAL_GPIO_Init(SDIO_DET_GPIO_Port, &GPIO_InitStruct);

	/* USER CODE BEGIN MX_GPIO_Init_2 */

	/* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

/**
 * @brief  This function is executed in case of error occurrence.
 * @retval None
 */
void Error_Handler(void) {
	/* USER CODE BEGIN Error_Handler_Debug */
	/* User can add his own implementation to report the HAL error return state */
	__disable_irq();
	while (1) {
	}
	/* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
