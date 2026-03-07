/**
 * @file    uart_bootloader.h
 * @brief   UART Bootloader Layer
 *          Receives packets, validates CRC, dispatches to command handlers
 */

#ifndef UART_BOOTLOADER_H
#define UART_BOOTLOADER_H

#include "main.h"
#include "uart_protocol.h"
#include "flash_driver.h"
#include "crc32.h"

/* ------------------------------------------------------------------ */
/*  Bootloader State Machine                                            */
/* ------------------------------------------------------------------ */
typedef enum
{
    BL_STATE_IDLE       = 0,    /* waiting for handshake            */
    BL_STATE_READY      = 1,    /* This state is entered after handshake cmd is received it is now awaiting for flash start cmd   */
    BL_STATE_RECEIVING  = 2,    /* flash_start received, receiving data */
    BL_STATE_DONE       = 3,    /* flash_end received (firmware received but not verified yet              */
    BL_STATE_VERIFIED   = 4,    /* firmware CRC verified            */
} BL_State_t;

/* ------------------------------------------------------------------ */
/*  Public API                                                          */
/* ------------------------------------------------------------------ */

/**
 * @brief  Initialize the UART bootloader layer
 * @param  huart  pointer to HAL UART handle
 */
void JumpToApplication(void);

void UBL_Init(UART_HandleTypeDef *huart);

/**
 * @brief  Main bootloader run loop
 *         Call this after UBL_Init — it blocks and processes commands
 *         until CMD_JUMP_TO_APP is received
 */
void UBL_Run(void);

#endif /* UART_BOOTLOADER_H */
