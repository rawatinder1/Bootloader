/*
 * flash_driver.h
 *
 *  Created on: Mar 6, 2026
 *      Author: rawatinder.singh
 */

#ifndef INC_FLASH_DRIVER_H_
#define INC_FLASH_DRIVER_H_
#include <stdint.h>

typedef enum {
	FLASH_OK               = 0x00,  /* Operation succeeded              */
	FLASH_ERR_TIMEOUT      = 0x01,  /* Flash busy timeout               */
	FLASH_ERR_WRITE_PROT   = 0x02,  /* Sector is write protected        */
	FLASH_ERR_PROGRAM      = 0x03,  /* Programming sequence/ECC error   */
	FLASH_ERR_ALIGNMENT    = 0x04,  /* Address not 4-byte aligned       */
	FLASH_ERR_INVALID_SEC  = 0x05,  /* Sector number out of range       */
	FLASH_ERR_INVALID_ADDR = 0x06,  /* Address outside flash range      */
	FLASH_ERR_LOCKED       = 0x07,  /* Flash still locked               */
	FLASH_ERR_VERIFY       = 0x08,  /* Read-back verify failed          */

} Flash_StatusTypeDef;

#define FLASH_SECTOR_0      0U
#define FLASH_SECTOR_1      1U
#define FLASH_SECTOR_2      2U
#define FLASH_SECTOR_3      3U
#define FLASH_SECTOR_4      4U
#define FLASH_SECTOR_5      5U
#define FLASH_SECTOR_6      6U
#define FLASH_SECTOR_7      7U
#define FLASH_SECTOR_MAX    7U

#define FLASH_BASE_ADDR     0x08000000UL
#define FLASH_END_ADDR      0x0807FFFFUL
#define FLASH_TIMEOUT_MS  	5000
// Flash voltages
#define flash_vrange1   0U   /* 1.8V – 2.1V  → byte  (8-bit)  */
#define flash_vrange2   1U   /* 2.1V – 2.7V  → half (16-bit)  */
#define flash_vrange3   2U   /* 2.7V – 3.6V  → word (32-bit)   */
#define flash_vrange4   3U   /* 2.7V – 3.6V + ext Vpp → x64  */ // wont need this for now.

// PUBLIC APIs
Flash_StatusTypeDef flash_unlock(void);
Flash_StatusTypeDef flash_lock(void);
Flash_StatusTypeDef flash_wait(uint32_t timeout_ms);
Flash_StatusTypeDef flash_erase_sector(uint8_t sector, uint8_t voltage_range);
Flash_StatusTypeDef flash_program_word(uint32_t address, uint32_t data);
Flash_StatusTypeDef flash_get_sector(uint32_t address, uint8_t *sector);

#endif /* INC_FLASH_DRIVER_H_ */
