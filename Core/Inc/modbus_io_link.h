/*
 * modbus_io_link.h
 *
 *  Created on: Mar 3, 2026
 *      Author: ahmad yusuf maulana
 */
#ifndef MODBUS_IO_LINK_H
#define MODBUS_IO_LINK_H

#include <stdint.h>

/* Modbus Function Codes */
#define FUNC_READ_HOLDING    0x03
#define FUNC_WRITE_SINGLE    0x06
#define FUNC_WRITE_MULTIPLE  0x10

/* State Machine untuk Port Master */
typedef enum {
    PORT_STATE_DISCONNECTED = 0,
    PORT_STATE_DETECTING,
    PORT_STATE_OPERATIONAL,
    PORT_STATE_ERROR
} IOLink_PortState;

/* Struktur Data Port */
typedef struct {
    uint8_t port_id;
    IOLink_PortState state;
    uint32_t last_comm_time;

    /* Device Data */
    uint16_t vendor_id;
    uint16_t device_id;
    uint16_t version;
    uint16_t pd_in_words;
    uint16_t pd_out_words;

    /* Process Data */
    uint16_t temperature;
    uint16_t distance;
    uint8_t  digital_inputs;
    uint8_t  digital_outputs; // Data yang akan dikirim ke slave

    /* Error Counter */
    uint16_t timeout_cnt;
} IOLink_Port;

/* Fungsi Kalkulasi CRC16 Modbus */
uint16_t Modbus_CalculateCRC(uint8_t *data, uint16_t length) {
    uint16_t crc = 0xFFFF;
    for (uint16_t pos = 0; pos < length; pos++) {
        crc ^= (uint16_t)data[pos];
        for (int i = 8; i != 0; i--) {
            if ((crc & 0x0001) != 0) {
                crc >>= 1;
                crc ^= 0xA001;
            } else {
                crc >>= 1;
            }
        }
    }
    return crc;
}

#endif // MODBUS_IO_LINK_H
