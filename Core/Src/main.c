/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c (BOOTLOADER)
  * @brief          : Bootloader for STM32F411RE
  *                   Boots at 0x08000000, jumps to app at 0x08008000
  ******************************************************************************
  */
/* USER CODE END Header */

#include "main.h"

/* ------------------------------------------------------------------ */
/*  Defines                                                             */
/* ------------------------------------------------------------------ */
#define APP_ADDRESS     0x08008000UL   /* Application start address    */
#define RAM_START       0x20000000UL   /* Start of SRAM                */
#define RAM_END         0x20020000UL   /* End of SRAM (128 KB)         */

/* ------------------------------------------------------------------ */
/*  Types                                                               */
/* ------------------------------------------------------------------ */
typedef void (*app_entry_t)(void);

/* ------------------------------------------------------------------ */
/*  Private variables                                                   */
/* ------------------------------------------------------------------ */
UART_HandleTypeDef huart2;

/* ------------------------------------------------------------------ */
/*  Private function prototypes                                         */
/* ------------------------------------------------------------------ */
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART2_UART_Init(void);
static void system_out(const char *msg, uint16_t len);
static uint8_t IsValidApp(void);
static void JumpToApplication(void);

/* ------------------------------------------------------------------ */
/*  system_out – blocking UART print                                    */
/* ------------------------------------------------------------------ */
static void system_out(const char *msg, uint16_t len)
{
    HAL_UART_Transmit(&huart2, (const uint8_t *)msg, len, HAL_MAX_DELAY);
}


static uint8_t IsValidApp(void)
{
    uint32_t sp = *(volatile uint32_t *)APP_ADDRESS;

    if (sp >= RAM_START && sp <= RAM_END)
    {
        return 1;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/*  JumpToApplication                                                   */
/* ------------------------------------------------------------------ */
static void JumpToApplication(void)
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
/*  main                                                                */
/* ------------------------------------------------------------------ */
int main(void)
{
    HAL_Init();
    SystemClock_Config();
    MX_GPIO_Init();
    MX_USART2_UART_Init();

    system_out("Bootloader started\r\n", 20);

    if (IsValidApp())
    {
        system_out("Valid app found – jumping...\r\n", 29);

        /* Small delay so the UART message finishes transmitting */
        HAL_Delay(10);

        JumpToApplication();

        /* Should never reach here */
        system_out("ERROR: Jump failed!\r\n", 21);
    }
    else
    {
        system_out("No valid app found – halting\r\n", 29);
    }

    /* Stay here if no valid application */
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
/*  MX_USART2_UART_Init – PA2 TX / PA3 RX, 115200 8N1                  */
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
/*  MX_GPIO_Init – enable GPIOA clock (needed by USART2)               */
/* ------------------------------------------------------------------ */
static void MX_GPIO_Init(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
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
