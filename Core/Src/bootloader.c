/*
 * bootloader.c
 *
 *  Created on: Mar 7, 2026
 *      Author: rawatinder.singh
 *  * Packet format received (PC → STM32):
 *   [SOF:1][CMD:1][LEN_LO:1][LEN_HI:1][PAYLOAD:LEN][CRC32:4]
 *   CRC32 is computed over CMD + LEN_LO + LEN_HI + PAYLOAD
 *
 *   Packet format sent (STM32 → PC):
 *     [SOF:1][STATUS:1][PAYLOAD:0-4][CRC32:4]
 *     CRC32 is computed over STATUS + PAYLOAD
 */


#include "bootloader.h"
#include <stdint.h>
#define BOOTLOADER_VERSION 			0x0100U
#define UART_RX_TIMEOUT_MS 	5000U

#define APP_ADDRESS 	0x08008000UL
#define RAM_START       0x20000000UL   /* Start of SRAM                */
#define RAM_END         0x20020000UL   /* End of SRAM (128 KB)         */

/* ------------------------------------------------------------------ */
/*  Types                                                               */
/* ------------------------------------------------------------------ */
typedef void (*app_entry_t)(void);




/* ----------------------------------------------------------------------*/
/* Private Function Prototypes 											 */
/* ----------------------------------------------------------------------*/

static HAL_StatusTypeDef uart_read(uint8_t *buf,uint16_t len);
static uint8_t IsValidApp(void);



typedef void (*app_entry_t)(void);

static uint8_t IsValidApp(void)
{
    uint32_t sp = *(volatile uint32_t *)APP_ADDRESS;

    if (sp >= RAM_START && sp <= RAM_END)
    {
        return 1;
    }
    return 0;
}

 void JumpToApplication(void)
{
    uint32_t    appStack = *(volatile uint32_t *)APP_ADDRESS;
    uint32_t    appReset = *(volatile uint32_t *)(APP_ADDRESS + 4UL);
    app_entry_t appEntry = (app_entry_t)appReset;

    __disable_irq();

    SysTick->CTRL = 0UL;
    SysTick->LOAD = 0UL;
    SysTick->VAL  = 0UL;

    for (uint8_t i = 0; i < 8; i++)
    {
        NVIC->ICER[i] = 0xFFFFFFFFUL;   /* disable  */
        NVIC->ICPR[i] = 0xFFFFFFFFUL;   /* clear pending */
    }

    __enable_irq();

    SCB->VTOR = APP_ADDRESS;

    /* 6. Set the main stack pointer */
    __set_MSP(appStack);

    /* 7. Jump – never returns */
    appEntry();
}
/* ------------------------------------------------------------------ */
/*  Module-private state                                                */
/* ------------------------------------------------------------------ */
static UART_HandleTypeDef *s_huart       = NULL;
static BL_State_t          s_state       = BL_STATE_IDLE;
static uint32_t            s_total_size  = 0;   /* expected fw size   */
static uint32_t            s_fw_crc32    = 0;   /* expected fw crc    */
static uint32_t            s_bytes_written = 0; /* bytes flashed so far */

/* ------------------------------------------------------------------ */
/*  Low-level UART helpers                                              */
/* ------------------------------------------------------------------ */
static HAL_StatusTypeDef uart_read(uint8_t *buf, uint16_t len)
{
    return HAL_UART_Receive(s_huart, buf, len, UART_RX_TIMEOUT_MS);
}

static void uart_write(const uint8_t *buf, uint16_t len)
{
    HAL_UART_Transmit(s_huart, buf, len, HAL_MAX_DELAY);
}

/* ------------------------------------------------------------------ */
/*  Send response packet                                                */
/*                                                                      */
/*  Format: [SOF_RESPONSE][STATUS][PAYLOAD 0-4 bytes][CRC32 4 bytes]   */
/* ------------------------------------------------------------------ */
static void send_response(uint8_t status,
                          const uint8_t *payload,
                          uint8_t payload_len)
{
    uint8_t buf[RESP_BUFFER_SIZE];
    uint8_t idx = 0;

    /* SOF */
    buf[idx++] = SOF_RESPONSE;

    /* STATUS */
    buf[idx++] = status;

    /* PAYLOAD (optional, max 4 bytes) */
    if (payload != NULL && payload_len > 0)
    {
        for (uint8_t i = 0; i < payload_len && i < RESP_MAX_PAYLOAD; i++)
        {
            buf[idx++] = payload[i];
        }
    }

    /* CRC32 over STATUS + PAYLOAD */
    uint32_t crc = CRC32_Calculate(&buf[1], idx - 1);
    buf[idx++] = (uint8_t)(crc & 0xFFU);
    buf[idx++] = (uint8_t)((crc >> 8)  & 0xFFU);
    buf[idx++] = (uint8_t)((crc >> 16) & 0xFFU);
    buf[idx++] = (uint8_t)((crc >> 24) & 0xFFU);

    uart_write(buf, idx);
}

/* Convenience: ACK with no payload */
static inline void send_ack(void)
{
    send_response(STATUS_ACK, NULL, 0);
}

/* Convenience: ACK with a 4-byte value (e.g. echo offset back to PC) */
static void send_ack_u32(uint32_t value)
{
    uint8_t payload[4];
    payload[0] = (uint8_t)(value & 0xFFU);
    payload[1] = (uint8_t)((value >> 8)  & 0xFFU);
    payload[2] = (uint8_t)((value >> 16) & 0xFFU);
    payload[3] = (uint8_t)((value >> 24) & 0xFFU);
    send_response(STATUS_ACK, payload, 4);
}

/* Convenience: NAK with status code */
static inline void send_nak(uint8_t status_code)
{
    send_response(status_code, NULL, 0);
}

/* ------------------------------------------------------------------ */
/*  Receive and parse one full packet                                   */
/*                                                                      */
/*  Returns 1 on success (req filled), 0 on failure                    */
/* ------------------------------------------------------------------ */
static uint8_t receive_packet(UartRequest_t *req)
{
    uint8_t header[REQ_HEADER_SIZE];   /* SOF + CMD + LEN_LO + LEN_HI */

    /* ── 1. Receive header ─────────────────────────────────────────── */
    if (uart_read(header, REQ_HEADER_SIZE) != HAL_OK)
    {
        return 0;   /* timeout or error */
    }

    /* ── 2. Validate SOF ────────────────────────────────────────────── */
    if (header[REQ_OFFSET_SOF] != SOF_REQUEST)
    {
        send_nak(STATUS_INVALID_CMD);
        return 0;
    }

    /* ── 3. Extract CMD and LENGTH ──────────────────────────────────── */
    req->cmd    = header[REQ_OFFSET_CMD];
    req->length = (uint16_t)header[REQ_OFFSET_LEN_LO]
                | ((uint16_t)header[REQ_OFFSET_LEN_HI] << 8);

    /* ── 4. Validate LENGTH ─────────────────────────────────────────── */
    if (req->length > MAX_PAYLOAD_SIZE)
    {
        send_nak(STATUS_INVALID_LEN);
        return 0;
    }

    /* ── 5. Receive PAYLOAD (if any) ────────────────────────────────── */
    if (req->length > 0)
    {
        if (uart_read(req->payload, req->length) != HAL_OK)
        {
            return 0;
        }
    }

    /* ── 6. Receive CRC32 (4 bytes, little-endian) ──────────────────── */
    uint8_t crc_bytes[4];
    if (uart_read(crc_bytes, 4) != HAL_OK)
    {
        return 0;
    }

    req->crc32 = (uint32_t)crc_bytes[0]
               | ((uint32_t)crc_bytes[1] << 8)
               | ((uint32_t)crc_bytes[2] << 16)
               | ((uint32_t)crc_bytes[3] << 24);

    /* ── 7. Verify CRC32 ────────────────────────────────────────────── */
    /*       CRC is computed over CMD + LEN_LO + LEN_HI + PAYLOAD       */

    /* Feed payload into the same CRC32 computation */
    /* We must do it in two steps since we don't have a streaming API   */
    /* so we recompute over the full region in a local buffer            */
    uint8_t  crc_buf[3 + MAX_PAYLOAD_SIZE];
    crc_buf[0] = header[REQ_OFFSET_CMD];
    crc_buf[1] = header[REQ_OFFSET_LEN_LO];
    crc_buf[2] = header[REQ_OFFSET_LEN_HI];

    for (uint16_t i = 0; i < req->length; i++)
    {
        crc_buf[3 + i] = req->payload[i];
    }

    uint32_t computed_crc = CRC32_Calculate(crc_buf, 3 + req->length);

    if (computed_crc != req->crc32)
    {
        send_nak(STATUS_CRC_ERROR);
        return 0;
    }

    return 1;   /* packet is valid */
}

/* ------------------------------------------------------------------ */
/*  Command Handlers                                                    */
/* ------------------------------------------------------------------ */

/**
 * CMD_HANDSHAKE (0x01)
 * Payload in  : none
 * Payload out : version (2 bytes, little-endian)
 */
static void handle_handshake(const UartRequest_t *req)
{
    if (req->length != 0)
    {
        send_nak(STATUS_INVALID_LEN);
        return;
    }

    s_state = BL_STATE_READY;

    uint8_t version[2];
    version[0] = (uint8_t)(BOOTLOADER_VERSION & 0xFFU);        /* minor */
    version[1] = (uint8_t)((BOOTLOADER_VERSION >> 8) & 0xFFU); /* major */

    send_response(STATUS_ACK, version, 2);
}

/**
 * CMD_ERASE_FLASH (0x08)
 * Payload in  : none
 * Payload out : none
 * Calls your flash driver's erase function
 */
static void handle_erase_flash(const UartRequest_t *req)
{
    if (s_state < BL_STATE_READY)
    {
        send_nak(STATUS_NOT_READY);
        return;
    }

    if (req->length != 0)
    {
        send_nak(STATUS_INVALID_LEN);
        return;
    }
    for(int i=2;i<=7;i++) {

    	if (flash_erase_sector(i,2) != FLASH_OK)
    	    {
    	        send_nak(STATUS_FLASH_ERROR);
    	        return;
    	    }

    }

    send_ack();
}

/**
 * CMD_FLASH_START (0x02)
 * Payload in  : total_size(4) + fw_crc32(4) = 8 bytes
 * Payload out : none
 * Saves expected size and global firmware CRC for later verification
 */
static void handle_flash_start(const UartRequest_t *req)
{
    if (s_state < BL_STATE_READY)
    {
        send_nak(STATUS_NOT_READY);
        return;
    }

    if (req->length != sizeof(FlashStartPayload_t))
    {
        send_nak(STATUS_INVALID_LEN);
        return;
    }

    const FlashStartPayload_t *p = (const FlashStartPayload_t *)req->payload;

    s_total_size    = p->total_size;
    s_fw_crc32      = p->fw_crc32;
    s_bytes_written = 0;
    s_state         = BL_STATE_RECEIVING;

    send_ack();
}

/**
 * CMD_FLASH_DATA (0x03)
 * Payload in  : offset(4) + data(1..128) = 5..132 bytes
 * Payload out : offset echoed back (4 bytes) so PC can confirm
 *
 * Writes payload data to flash at APP_ADDRESS + offset
 * Data must be multiple of 4 bytes (word-aligned for flash write)
 */
static void handle_flash_data(const UartRequest_t *req)
{
    if (s_state != BL_STATE_RECEIVING)
    {
        send_nak(STATUS_NOT_READY);
        return;
    }

    /* Minimum: 4 bytes offset + at least 4 bytes data */
    if (req->length < 8 || req->length > (4 + FLASH_DATA_CHUNK_SIZE))
    {
        send_nak(STATUS_INVALID_LEN);
        return;
    }

    /* Extract offset (little-endian) */
    uint32_t offset = (uint32_t)req->payload[0]
                    | ((uint32_t)req->payload[1] << 8)
                    | ((uint32_t)req->payload[2] << 16)
                    | ((uint32_t)req->payload[3] << 24);

    uint16_t data_len = req->length - 4;   /* subtract the 4-byte offset */

    // NEW - allow last chunk to be padded beyond total_size
    // but only write up to s_total_size bytes
    if (offset >= s_total_size)
    {
        send_nak(STATUS_OVERFLOW);
        return;
    }

    // Clamp data_len to not exceed total firmware size
    if (offset + data_len > s_total_size)
    {
        data_len = (uint16_t)(s_total_size - offset);
        // Re-align down to word boundary (must be multiple of 4)
        data_len = data_len & ~0x3;
        if (data_len == 0)
        {
            send_ack_u32(offset);   // nothing left to write, just ack
            return;
        }
    }

    /* Data must be word-aligned (multiple of 4) for flash writing */
    if (data_len % 4 != 0)
    {
        send_nak(STATUS_INVALID_LEN);
        return;
    }

    /* Write data word by word to flash */
    const uint8_t *data = &req->payload[4];
    uint32_t flash_addr = APP_ADDRESS + offset;

    for (uint16_t i = 0; i < data_len; i += 4)
    {
        /* Reconstruct 32-bit word from bytes (little-endian) */
        uint32_t word = (uint32_t)data[i]
                      | ((uint32_t)data[i + 1] << 8)
                      | ((uint32_t)data[i + 2] << 16)
                      | ((uint32_t)data[i + 3] << 24);

        if (flash_program_word(flash_addr + i, word) != FLASH_OK)
        {
            send_nak(STATUS_FLASH_ERROR);
            return;
        }
    }

    s_bytes_written += data_len;

    /* Echo offset back so PC can verify the right chunk was written */
    send_ack_u32(offset);
}

/**
 * CMD_FLASH_END (0x04)
 * Payload in  : none
 * Payload out : total bytes written (4 bytes)
 */
static void handle_flash_end(const UartRequest_t *req)
{
    if (s_state != BL_STATE_RECEIVING)
    {
        send_nak(STATUS_NOT_READY);
        return;
    }

    if (req->length != 0)
    {
        send_nak(STATUS_INVALID_LEN);
        return;
    }

    s_state = BL_STATE_DONE;

    /* Send total bytes written back to PC */
    send_ack_u32(s_bytes_written);
}

/**
 * CMD_FLASH_VERIFY (0x05)
 * Payload in  : none
 * Payload out : computed CRC32 (4 bytes)
 *
 * Computes CRC32 over the entire flashed firmware region
 * and compares it with the CRC sent in CMD_FLASH_START
 */
static void handle_flash_verify(const UartRequest_t *req)
{
    if (s_state != BL_STATE_DONE)
    {
        send_nak(STATUS_NOT_READY);
        return;
    }

    if (req->length != 0)
    {
        send_nak(STATUS_INVALID_LEN);
        return;
    }

    /* Compute CRC32 over the entire flashed firmware in flash */
    uint32_t computed = CRC32_CalculateFlash(APP_ADDRESS, s_total_size);

    if (computed != s_fw_crc32)
    {
        /* Send back the computed CRC so PC can debug the mismatch */
        send_response(STATUS_VERIFY_ERROR, (uint8_t *)&computed, 4);
        return;
    }

    s_state = BL_STATE_VERIFIED;

    /* Send computed CRC back as confirmation */
    send_response(STATUS_ACK, (uint8_t *)&computed, 4);
}

/**
 * CMD_GET_STATUS (0x07)
 * Payload in  : none
 * Payload out : state(1) + bytes_written(4) = 5 bytes
 */
static void handle_get_status(const UartRequest_t *req)
{
    (void)req;

    uint8_t payload[5];
    payload[0] = (uint8_t)s_state;
    payload[1] = (uint8_t)(s_bytes_written & 0xFFU);
    payload[2] = (uint8_t)((s_bytes_written >> 8)  & 0xFFU);
    payload[3] = (uint8_t)((s_bytes_written >> 16) & 0xFFU);
    payload[4] = (uint8_t)((s_bytes_written >> 24) & 0xFFU);

    send_response(STATUS_ACK, payload, 5);
}

/**
 * CMD_JUMP_TO_APP (0x06)
 * Payload in  : none
 * Payload out : ACK (then immediately jumps)
 * Only allowed after successful verify
 */
static void handle_jump_to_app(const UartRequest_t *req)
{
    if (s_state != BL_STATE_VERIFIED)
    {
        send_nak(STATUS_NOT_READY);
        return;
    }

    if (req->length != 0)
    {
        send_nak(STATUS_INVALID_LEN);
        return;
    }

    send_ack();

    /* Small delay so ACK bytes finish transmitting before we kill UART */
    HAL_Delay(10);
    if (IsValidApp())
        {
            //system_out("Valid app found – jumping...\r\n", 29);

            /* Small delay so the UART message finishes transmitting */
            HAL_Delay(10);

            JumpToApplication();

            /* Should never reach here */
            //system_out("ERROR: Jump failed!\r\n", 21);
        }
	else
		{
			//system_out("No valid app found – halting\r\n", 29);
		}


}

/* ------------------------------------------------------------------ */
/*  Command Dispatcher                                                  */
/* ------------------------------------------------------------------ */
static void dispatch(const UartRequest_t *req)
{
    switch (req->cmd)
    {
        case CMD_HANDSHAKE:     handle_handshake(req);    break;
        case CMD_ERASE_FLASH:   handle_erase_flash(req);  break;
        case CMD_FLASH_START:   handle_flash_start(req);  break;
        case CMD_FLASH_DATA:    handle_flash_data(req);   break;
        case CMD_FLASH_END:     handle_flash_end(req);    break;
        case CMD_FLASH_VERIFY:  handle_flash_verify(req); break;
        case CMD_GET_STATUS:    handle_get_status(req);   break;
        case CMD_JUMP_TO_APP:   handle_jump_to_app(req);  break;
        default:
            send_nak(STATUS_INVALID_CMD);
            break;
    }
}

/* ------------------------------------------------------------------ */
/*  Public API                                                          */
/* ------------------------------------------------------------------ */
void UBL_Init(UART_HandleTypeDef *huart)
{
    s_huart         = huart;
    s_state         = BL_STATE_IDLE;
    s_total_size    = 0;
    s_fw_crc32      = 0;
    s_bytes_written = 0;
}

void UBL_Run(void)
{
    UartRequest_t req;
    while (1)
    {
        /* Block until a valid packet arrives */
        if (receive_packet(&req))
        {
            dispatch(&req);
        }
        /* On bad packet, receive_packet already sent a NAK */
        /* Just loop and wait for the next packet           */
    }
}
