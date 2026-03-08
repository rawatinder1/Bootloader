/*
 * flash_driver.c
 *
 *  Created on: Mar 6, 2026
 *      Author: rawatinder.singh
 */

#include "flash_driver.h"

#include "main.h"

/* FLASH_SR bits */
#define FLASH_SR_BSY_BIT        (1UL << 16)  /* Busy                        */
#define FLASH_SR_RDERR_BIT      (1UL << 8)   /* Read error (proprietary)    */
#define FLASH_SR_PGSERR_BIT     (1UL << 7)   /* Programming sequence error  */
#define FLASH_SR_PGPERR_BIT     (1UL << 6)   /* Programming parallelism err */
#define FLASH_SR_PGAERR_BIT     (1UL << 5)   /* Programming alignment error */
#define FLASH_SR_WRPERR_BIT     (1UL << 4)   /* Write protection error      */
#define FLASH_SR_OPERR_BIT      (1UL << 1)   /* Operation error             */
#define FLASH_SR_EOP_BIT        (1UL << 0)   /* End of operation            */

/* FLASH unlock keys */
#define flashkey1              0x45670123UL
#define flashkey2              0xCDEF89ABUL

/* FLASH_CR bits */
#define FLASH_CR_LOCK_BIT       (1UL << 31)  /* Lock bit                    */
#define FLASH_CR_ERRIE_BIT      (1UL << 25)  /* Error interrupt enable      */
#define FLASH_CR_EOPIE_BIT      (1UL << 24)  /* End-of-op interrupt enable  */
#define FLASH_CR_STRT_BIT       (1UL << 16)  /* Start erase                 */
#define FLASH_CR_PSIZE_POS      (8U)         /* PSIZE field bit position    */
#define FLASH_CR_PSIZE_MASK     (3UL << 8)   /* PSIZE field mask            */
#define FLASH_CR_SNB_POS        (3U)         /* Sector number bit position  */
#define FLASH_CR_SNB_MASK       (0xFUL << 3) /* Sector number mask          */
#define FLASH_CR_MER_BIT        (1UL << 2)   /* Mass erase                  */
#define FLASH_CR_SER_BIT        (1UL << 1)   /* Sector erase                */
#define FLASH_CR_PG_BIT         (1UL << 0)   /* Programming                 */

#define FLASH_SR_ALL_ERRORS     ( FLASH_SR_RDERR_BIT   | \
                                  FLASH_SR_PGSERR_BIT  | \
                                  FLASH_SR_PGPERR_BIT  | \
                                  FLASH_SR_PGAERR_BIT  | \
                                  FLASH_SR_WRPERR_BIT  | \
                                  FLASH_SR_OPERR_BIT   )


typedef struct
{
    uint32_t start;
    uint32_t end;
} FlashSectorInfo_t;

static const FlashSectorInfo_t sector_map[8] =
{
    { 0x08000000UL, 0x08003FFFUL },  /* Sector 0  16 KB */
    { 0x08004000UL, 0x08007FFFUL },  /* Sector 1  16 KB */
    { 0x08008000UL, 0x0800BFFFUL },  /* Sector 2  16 KB */
    { 0x0800C000UL, 0x0800FFFFUL },  /* Sector 3  16 KB */
    { 0x08010000UL, 0x0801FFFFUL },  /* Sector 4  64 KB */
    { 0x08020000UL, 0x0803FFFFUL },  /* Sector 5 128 KB */
    { 0x08040000UL, 0x0805FFFFUL },  /* Sector 6 128 KB */
    { 0x08060000UL, 0x0807FFFFUL },  /* Sector 7 128 KB */
};


/*
 * @brief - the flash_wait function is used for polling the cpu pols the busy flag until it is set to 0 or the flash controller is no longer busy.
 * @param - takes a timeout value in ms type -> uint32_t. Purpose of this is not give some time for flash operation to complete like sector erase which is a long lasting operation can take upto 4 seconds.
 * @retval - return the status either timeout if the operation takes longer than the specified timeout or FLASH_OK which is sent when the flash operation completed in time.(timeout is necessary to prevent  infinite looping.
 * @info - To clear the status bits you write 1 to the specific bit to clear that's how the hardware interprets it. W1c (write 1 to clear).
 * */

Flash_StatusTypeDef flash_wait(uint32_t timeout_ms)
{
    uint32_t tickstart = HAL_GetTick();

    /* Wait while BSY flag is set */
    while ((FLASH->SR & FLASH_SR_BSY_BIT) != 0UL)
    {
        if ((HAL_GetTick() - tickstart) >= timeout_ms)
        {
            return FLASH_ERR_TIMEOUT;
        }
    }

    /* Check error flags — write 1 to clear each set bit */
    if ((FLASH->SR & FLASH_SR_ALL_ERRORS) != 0UL)
    {
        Flash_StatusTypeDef err = FLASH_ERR_PROGRAM;

        if ((FLASH->SR & FLASH_SR_WRPERR_BIT) != 0UL)
        {
            err = FLASH_ERR_WRITE_PROT;
        }
        else if ((FLASH->SR & FLASH_SR_PGAERR_BIT) != 0UL)
        {
            err = FLASH_ERR_ALIGNMENT;
        }

        /* Clear all error flags by writing 1 (w1c) */
        FLASH->SR = FLASH_SR_ALL_ERRORS;

        return err;
    }

    /* Clear End-Of-Operation flag */
    if ((FLASH->SR & FLASH_SR_EOP_BIT) != 0UL)
    {
        FLASH->SR = FLASH_SR_EOP_BIT;
    }

    return FLASH_OK;
}
/*
 * @brief - flash_unlock() is used to unlock the flash so write/ read operation can be done on it.
 * it requires two magic values that must be inserted into the keyr register in the same sequence for the hardware to unlock the flash.
 */
Flash_StatusTypeDef flash_unlock(void)
{
    Flash_StatusTypeDef status;

    /* Wait for any ongoing operation to finish first */
    status = flash_wait(FLASH_TIMEOUT_MS);
    if (status != FLASH_OK)
    {
        return status;
    }

    /* Already unlocked — nothing to do */
    if ((FLASH->CR & FLASH_CR_LOCK_BIT) == 0UL)
    {
        return FLASH_OK;
    }

    /* Write unlock sequence — order and values are hardware-mandated */
    FLASH->KEYR = flashkey1;
    FLASH->KEYR = flashkey2;

    /* Verify unlock succeeded */
    if ((FLASH->CR & FLASH_CR_LOCK_BIT) != 0UL)
    {
        /* Still locked — wrong key sequence or hardware issue */
        return FLASH_ERR_LOCKED;
    }

    return FLASH_OK;
}



Flash_StatusTypeDef flash_lock(void)
{
    /* Set LOCK bit — hardware prevents clearing it without key sequence */
	// 31st bit is for flash lock.
    FLASH->CR |= FLASH_CR_LOCK_BIT;

    return FLASH_OK;
}


/* ================================================================== */
/*  flash_erase_sector                                                  */
/* ================================================================== */
/**
 * Erases a single flash sector (all bytes become 0xFF).
 *
 * Why erase before program?
 *   Flash memory can only be programmed from 1 → 0 at the bit level.
 *   Erase resets all bits back to 1 (0xFF). You cannot write a 0
 *   bit back to 1 without erasing the entire sector first.
 *
 * PSIZE (programming parallelism):
 *   Controls how many bytes are processed per programming cycle.
 *   Must match your supply voltage:
 *     RANGE_1 (1.8V)  → PSIZE=00 → byte  access (slowest)
 *     RANGE_2 (2.1V)  → PSIZE=01 → half-word
 *     RANGE_3 (3.3V)  → PSIZE=10 → word  (32-bit, fastest safe option)
 *   Using too wide a PSIZE for your voltage causes data corruption.
 *
 * SNB (Sector Number Bits):
 *   Bits [6:3] of FLASH_CR select which sector to erase.
 */


Flash_StatusTypeDef flash_erase_sector(uint8_t sector, uint8_t voltage_range)
{
    Flash_StatusTypeDef status;

    /* --- Input validation ----------------------------------------- */
    if (sector > FLASH_SECTOR_MAX)
    {
        return FLASH_ERR_INVALID_SEC;
    }

    if (voltage_range > FLASH_VOLTAGE_RANGE_4)
    {
        return FLASH_ERR_INVALID_SEC;   /* reuse closest error code     */
    }
    flash_unlock();
    /* --- Check flash is unlocked ----------------------------------- */
    if ((FLASH->CR & FLASH_CR_LOCK_BIT) != 0UL)
    {
        return FLASH_ERR_LOCKED;
    }

    /* --- Wait for flash to be idle --------------------------------- */
    status = flash_wait(FLASH_TIMEOUT_MS);
    if (status != FLASH_OK)
    {
        return status;
    }

    /* --- Clear any previous error flags ---------------------------- */
    FLASH->SR = FLASH_SR_ALL_ERRORS;

    /* --- Configure FLASH_CR for sector erase ----------------------- */
    uint32_t cr = FLASH->CR;

    /* Clear PSIZE, SNB, MER, PG fields before setting new values */
    cr &= ~(FLASH_CR_PSIZE_MASK | FLASH_CR_SNB_MASK |
            FLASH_CR_MER_BIT    | FLASH_CR_PG_BIT);

    /* Set PSIZE */
    cr |= ((uint32_t)voltage_range << FLASH_CR_PSIZE_POS);

    /* Set sector number */
    cr |= ((uint32_t)sector << FLASH_CR_SNB_POS);

    /* Set SER (Sector Erase) bit */
    cr |= FLASH_CR_SER_BIT;

    FLASH->CR = cr;

    /* --- Start erase by setting STRT bit --------------------------- */
    /* Must be a separate write after the CR configuration             */
    FLASH->CR |= FLASH_CR_STRT_BIT;

    /* --- Wait for erase to complete -------------------------------- */
    /* Sector erase can take up to ~4 seconds on STM32F411            */
    status = flash_wait(FLASH_TIMEOUT_MS);

    /* --- Always clear SER and STRT bits after operation ------------ */
    FLASH->CR &= ~(FLASH_CR_SER_BIT | FLASH_CR_STRT_BIT |
                   FLASH_CR_SNB_MASK | FLASH_CR_PSIZE_MASK);

    flash_lock();
    return status;
}


/* ================================================================== */
/*  flash_program_word                                                  */
/* ================================================================== */
/**
 * Programs a single 32-bit word to a flash address.
 *
 * Requirements:
 *   1. Target sector must be erased first (all 0xFF)
 *   2. Address must be 4-byte aligned
 *   3. Flash must be unlocked
 *   4. PSIZE must be set to WORD (10b) for 32-bit programming
 *
 * Why verify alignment?
 *   The STM32F4 flash controller requires the address to be aligned
 *   to the PSIZE width. Misaligned writes cause PGAERR and no data
 *   is written. Catching this in software gives a clear error.
 *
 * Why read back and verify?
 *   Flash programming can silently fail due to ECC errors,
 *   insufficient erase, or marginal cell conditions. A verify step
 *   catches these before the data is relied upon (e.g. in a
 *   firmware update scenario).
 */
Flash_StatusTypeDef flash_program_word(uint32_t address, uint32_t data)
{
    Flash_StatusTypeDef status;

    /* --- Input validation ----------------------------------------- */

    /* Address must be within flash */
    if (address < FLASH_BASE_ADDR || address > (FLASH_END_ADDR - 3UL))
    {
        return FLASH_ERR_INVALID_ADDR;
    }

    /* Address must be 4-byte aligned for 32-bit programming */
    if ((address & 0x03UL) != 0UL)
    {
        return FLASH_ERR_ALIGNMENT;
    }
    flash_unlock();
    /* --- Check flash is unlocked ----------------------------------- */
    if ((FLASH->CR & FLASH_CR_LOCK_BIT) != 0UL)
    {
        return FLASH_ERR_LOCKED;
    }

    /* --- Wait for flash to be idle --------------------------------- */
    status = flash_wait(FLASH_TIMEOUT_MS);
    if (status != FLASH_OK)
    {
        return status;
    }

    FLASH->SR = FLASH_SR_ALL_ERRORS;

    //  Configure FLASH_CR for 32-bit word programming
    uint32_t cr = FLASH->CR;

    /* Clear SER, MER, PSIZE fields */
    cr &= ~(FLASH_CR_SER_BIT | FLASH_CR_MER_BIT | FLASH_CR_PSIZE_MASK);

    /* PSIZE = 10b → 32-bit parallelism (VDD 2.7–3.6V) */
    cr |= (FLASH_VOLTAGE_RANGE_3 << FLASH_CR_PSIZE_POS);

    /* Set PG (programming) bit */
    cr |= FLASH_CR_PG_BIT;

    FLASH->CR = cr;

    /* --- Write data to flash --------------------------------------- */
    /* A data memory barrier ensures the CR write completes first     */
    __DSB();

    *(__IO uint32_t *)address = data;

    /* Another barrier to ensure the write is issued to the bus      */
    __DSB();

    /* --- Wait for programming to complete -------------------------- */
    status = flash_wait(FLASH_TIMEOUT_MS);

    /* --- Always clear PG bit after operation ----------------------- */
    FLASH->CR &= ~FLASH_CR_PG_BIT;

    if (status != FLASH_OK)
    {
        return status;
    }

    /* --- Read-back verify ------------------------------------------ */
    if (*(volatile uint32_t *)address != data)
    {
        return FLASH_ERR_VERIFY;
    }
    flash_lock();
    return FLASH_OK;
}

/* ================================================================== */
/*  flash_get_sector                                                    */
/* ================================================================== */
/**
 * Resolves a flash address to its sector number.
 * Useful when you have an address and need to know which sector
 * to erase before programming.
 */
Flash_StatusTypeDef flash_get_sector(uint32_t address, uint8_t *sector)
{
    if (sector == NULL)
    {
        return FLASH_ERR_INVALID_ADDR;
    }

    for (uint8_t i = 0U; i <= FLASH_SECTOR_MAX; i++)
    {
        if (address >= sector_map[i].start && address <= sector_map[i].end)
        {
            *sector = i;
            return FLASH_OK;
        }
    }

    return FLASH_ERR_INVALID_ADDR;
}


