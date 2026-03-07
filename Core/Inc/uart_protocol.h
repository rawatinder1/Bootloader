/**
 * @file    uart_protocol.h
 * @brief   UART Bootloader Protocol Definitions
 *
 * Packet Format (PC → STM32):
 *   [SOF:1][CMD:1][LEN:2][PAYLOAD:0-256][CRC32:4]
 *
 * Packet Format (STM32 → PC):
 *   [SOF:1][STATUS:1][PAYLOAD:0-4][CRC32:4]
 */

#ifndef UART_PROTOCOL_H
#define UART_PROTOCOL_H

#include <stdint.h>

/* ------------------------------------------------------------------ */
/*  SOF Bytes                                                           */
/* ------------------------------------------------------------------ */
#define SOF_REQUEST             0xAAU   /* PC  → STM32 */
#define SOF_RESPONSE            0xBBU   /* STM32 → PC  */

/* ------------------------------------------------------------------ */
/*  Commands (PC → STM32)                                              */
/* ------------------------------------------------------------------ */
#define CMD_HANDSHAKE           0x01U
#define CMD_FLASH_START         0x02U
#define CMD_FLASH_DATA          0x03U
#define CMD_FLASH_END           0x04U
#define CMD_FLASH_VERIFY        0x05U
#define CMD_JUMP_TO_APP         0x06U
#define CMD_GET_STATUS          0x07U
#define CMD_ERASE_FLASH         0x08U

/* ------------------------------------------------------------------ */
/*  Status Codes (sent from STM32 → PC)                               */
/* ------------------------------------------------------------------ */
#define STATUS_ACK              0x00U
#define STATUS_NAK              0x01U
#define STATUS_CRC_ERROR        0x02U
#define STATUS_INVALID_CMD      0x03U
#define STATUS_INVALID_LEN      0x04U
#define STATUS_FLASH_ERROR      0x05U
#define STATUS_VERIFY_ERROR     0x06U
#define STATUS_NOT_READY        0x07U
#define STATUS_OVERFLOW         0x08U

/* ------------------------------------------------------------------ */
/*  Packet Sizes                                                        */
/* ------------------------------------------------------------------ */
#define MAX_PAYLOAD_SIZE        256U
#define FLASH_DATA_CHUNK_SIZE   128U

/* Request packet structure   = SOF(1) + CMD(1) + LEN(2) + PAYLOAD(0-256) + CRC32(4) */
#define REQ_HEADER_SIZE         4U      /* SOF + CMD + LEN(2)       */
#define REQ_CRC_SIZE            4U
#define REQ_OVERHEAD            (REQ_HEADER_SIZE + REQ_CRC_SIZE)    /* 8  */
#define REQ_BUFFER_SIZE         (REQ_OVERHEAD + MAX_PAYLOAD_SIZE)   /* 8 + 256 = 264 */

/* Response = SOF(1) + STATUS(1) + PAYLOAD(0-4) + CRC32(4) */
#define RESP_HEADER_SIZE        2U      /* SOF + STATUS             */
#define RESP_CRC_SIZE           4U
#define RESP_MAX_PAYLOAD        4U
#define RESP_BUFFER_SIZE        (RESP_HEADER_SIZE + RESP_MAX_PAYLOAD + RESP_CRC_SIZE) /* 10 */

/* ------------------------------------------------------------------ */
/*  Offsets inside a raw request buffer                                 */
/* ------------------------------------------------------------------ */
#define REQ_OFFSET_SOF          0U
#define REQ_OFFSET_CMD          1U
#define REQ_OFFSET_LEN_LO       2U // (first byte)
#define REQ_OFFSET_LEN_HI       3U // (second byte)
#define REQ_OFFSET_PAYLOAD      4U

/* ------------------------------------------------------------------ */
/*  Payload layouts                                                     */
/* ------------------------------------------------------------------ */

/* CMD_FLASH_START payload  (8 bytes) */
typedef struct __attribute__((packed))
{
    uint32_t total_size;    /* total .bin size in bytes */
    uint32_t fw_crc32;      /* CRC32 of entire .bin file */
} FlashStartPayload_t;

/* CMD_FLASH_DATA payload (4 + 1..128 bytes) */
typedef struct __attribute__((packed))
{
    uint32_t offset;                        /* byte offset from APP_ADDRESS */
    uint8_t  data[FLASH_DATA_CHUNK_SIZE];   /* up to 128 bytes of firmware  */
} FlashDataPayload_t;

/* ------------------------------------------------------------------ */
/*  Parsed request structure (after decoding raw bytes)                 */
/* ------------------------------------------------------------------ */
typedef struct
{
    uint8_t  cmd;
    uint16_t length;
    uint8_t  payload[MAX_PAYLOAD_SIZE];
    uint32_t crc32;
} UartRequest_t;

#endif /* UART_PROTOCOL_H */
