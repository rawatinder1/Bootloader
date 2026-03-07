/**
 * @file    crc32.h
 * @brief   Software CRC32 (IEEE 802.3)
 *          Polynomial : 0x04C11DB7 (reflected)
 *          Init       : 0xFFFFFFFF
 *          Final XOR  : 0xFFFFFFFF
 *          This matches standard CRC32 used in Ethernet, ZIP, PNG etc.
 */

#ifndef CRC32_H
#define CRC32_H

#include <stdint.h>
#include <stddef.h>

/**
 * @brief  Compute CRC32 over a buffer
 * @param  data   pointer to data
 * @param  length number of bytes
 * @return CRC32 value
 */
uint32_t CRC32_Calculate(const uint8_t *data, uint32_t length);

/**
 * @brief  Compute CRC32 over a flash region
 *         Useful for verifying the full firmware after flashing
 * @param  start_address  flash address to start reading from
 * @param  length         number of bytes to read
 * @return CRC32 value
 */
uint32_t CRC32_CalculateFlash(uint32_t start_address, uint32_t length);

#endif /* CRC32_H */
