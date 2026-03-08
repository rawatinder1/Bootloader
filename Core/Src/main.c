/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c (BOOTLOADER)
  * @brief          : Bootloader for STM32F411RE
  *                   Boots at 0x08000000, jumps to app at 0x08008000
  *
  *  UART roles:
  *    USART1  PA9(TX)  PA10(RX)  AF7  →  firmware update (USB-to-TTL adapter)
  *    USART2  PA2(TX)  PA3(RX)   AF7  →  debug logs      (ST-LINK virtual COM)
  ******************************************************************************
  */
/* USER CODE END Header */

#include "main.h"
#include "bootloader.h"

/* ------------------------------------------------------------------ */
/*  Private variables                                                   */
/* ------------------------------------------------------------------ */
UART_HandleTypeDef huart1;   /* firmware update — USB-to-TTL PA9/PA10 */
UART_HandleTypeDef huart2;   /* debug logs      — ST-LINK    PA2/PA3  */

/* ------------------------------------------------------------------ */
/*  Private function prototypes                                         */
/* ------------------------------------------------------------------ */
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART1_UART_Init(void);
static void MX_USART2_UART_Init(void);

/* ------------------------------------------------------------------ */
/*  system_out – blocking UART print over USART2 (logs)                */
/* ------------------------------------------------------------------ */
void system_out(const char *msg, uint16_t len)
{
    HAL_UART_Transmit(&huart2, (const uint8_t *)msg, len, HAL_MAX_DELAY);
}

char msg1[] = "initializing bootloader....\r\n";
char msg2[] = "bootloader initialized!\r\n";
char msg3[] = "bootloader starting.....\r\n";

/* ------------------------------------------------------------------ */
/*  main                                                                */
/* ------------------------------------------------------------------ */
int main(void)
{
    HAL_Init();
    SystemClock_Config();
    MX_GPIO_Init();
    MX_USART1_UART_Init();   /* firmware update port — must init before UBL_Init */
    MX_USART2_UART_Init();   /* debug log port                                   */

    system_out(msg1, sizeof(msg1) - 1);

    UBL_Init(&huart1);       /* pass USART1 to bootloader layer */

    system_out(msg2, sizeof(msg2) - 1);

    //JumpToApplication();
    UBL_Run();               /* blocks until CMD_JUMP_TO_APP received */

    /* Should never reach here */
    while (1)
    {
        HAL_Delay(500);
    }
}

/* ------------------------------------------------------------------ */
/*  SystemClock_Config – HSI, no PLL, 16 MHz                           */
/* ------------------------------------------------------------------ */
void SystemClock_Config(void)
{
    RCC_OscInitTypeDef RCC_OscInitStruct = {0};
    RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

    RCC_OscInitStruct.OscillatorType      = RCC_OSCILLATORTYPE_HSI;
    RCC_OscInitStruct.HSIState            = RCC_HSI_ON;
    RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
    RCC_OscInitStruct.PLL.PLLState        = RCC_PLL_NONE;

    if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
    {
        Error_Handler();
    }

    RCC_ClkInitStruct.ClockType      = RCC_CLOCKTYPE_HCLK  | RCC_CLOCKTYPE_SYSCLK
                                     | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    RCC_ClkInitStruct.SYSCLKSource   = RCC_SYSCLKSOURCE_HSI;
    RCC_ClkInitStruct.AHBCLKDivider  = RCC_SYSCLK_DIV1;
    RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
    RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

    if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_0) != HAL_OK)
    {
        Error_Handler();
    }
}

/* ------------------------------------------------------------------ */
/*  MX_USART1_UART_Init – PA9 TX / PA10 RX, 115200 8N1                 */
/*  Firmware update channel — connect USB-to-TTL adapter here          */
/* ------------------------------------------------------------------ */
static void MX_USART1_UART_Init(void)
{
	__HAL_RCC_USART1_CLK_ENABLE();
    huart1.Instance          = USART1;
    huart1.Init.BaudRate     = 115200;
    huart1.Init.WordLength   = UART_WORDLENGTH_8B;
    huart1.Init.StopBits     = UART_STOPBITS_1;
    huart1.Init.Parity       = UART_PARITY_NONE;
    huart1.Init.Mode         = UART_MODE_TX_RX;
    huart1.Init.HwFlowCtl    = UART_HWCONTROL_NONE;
    huart1.Init.OverSampling = UART_OVERSAMPLING_16;

    if (HAL_UART_Init(&huart1) != HAL_OK)
    {
        Error_Handler();
    }
}

/* ------------------------------------------------------------------ */
/*  MX_USART2_UART_Init – PA2 TX / PA3 RX, 115200 8N1                  */
/*  Debug log channel — ST-LINK virtual COM port                       */
/* ------------------------------------------------------------------ */
static void MX_USART2_UART_Init(void)
{
    huart2.Instance          = USART2;
    huart2.Init.BaudRate     = 115200;
    huart2.Init.WordLength   = UART_WORDLENGTH_8B;
    huart2.Init.StopBits     = UART_STOPBITS_1;
    huart2.Init.Parity       = UART_PARITY_NONE;
    huart2.Init.Mode         = UART_MODE_TX_RX;
    huart2.Init.HwFlowCtl    = UART_HWCONTROL_NONE;
    huart2.Init.OverSampling = UART_OVERSAMPLING_16;

    if (HAL_UART_Init(&huart2) != HAL_OK)
    {
        Error_Handler();
    }
}

/* ------------------------------------------------------------------ */
/*  MX_GPIO_Init                                                        */
/*  PA2  USART2_TX  AF7  → ST-LINK (logs)                             */
/*  PA3  USART2_RX  AF7  → ST-LINK (logs)                             */
/*  PA9  USART1_TX  AF7  → USB-to-TTL (firmware update)               */
/*  PA10 USART1_RX  AF7  → USB-to-TTL (firmware update)               */
/* ------------------------------------------------------------------ */
static void MX_GPIO_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    __HAL_RCC_GPIOA_CLK_ENABLE();

    /* PA2 + PA3 → USART2 AF7 (debug logs) */
    GPIO_InitStruct.Pin       = GPIO_PIN_2 | GPIO_PIN_3;
    GPIO_InitStruct.Mode      = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull      = GPIO_NOPULL;
    GPIO_InitStruct.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF7_USART2;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    /* PA9 + PA10 → USART1 AF7 (firmware update) */
    GPIO_InitStruct.Pin       = GPIO_PIN_9 | GPIO_PIN_10;
    GPIO_InitStruct.Mode      = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull      = GPIO_NOPULL;
    GPIO_InitStruct.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF7_USART1;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
}

/* ------------------------------------------------------------------ */
/*  Error_Handler                                                       */
/* ------------------------------------------------------------------ */
void Error_Handler(void)
{
    __disable_irq();
    while (1) { }
}

#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line)
{
    (void)file;
    (void)line;
}
#endif /* USE_FULL_ASSERT */
