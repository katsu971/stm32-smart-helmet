/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2025 STMicroelectronics.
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

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* ---- Pin map (see README) ------------------------------------------------ */
#define LED_PORT            GPIOB
#define LED_PIN             GPIO_PIN_4   /* headlamp LED (via 330R)           */
#define BUZZER_PORT         GPIOB
#define BUZZER_PIN          GPIO_PIN_1   /* active buzzer                     */
#define VIB_PORT            GPIOA
#define VIB_PIN             GPIO_PIN_1   /* vibration sensor DO               */

/* ---- Tunables ------------------------------------------------------------ */
/* "Darkness" in ADC counts (12-bit, 0..4095). The lamp turns ON when darkness
 * exceeds ON and OFF again only when it falls below OFF; the gap is hysteresis
 * so the lamp doesn't flicker around the threshold. ON = 800 is the original
 * firmware's single threshold.                                                */
#define LDR_DARK_ON_COUNTS   800U
#define LDR_DARK_OFF_COUNTS  700U

/* Divider orientation. 1: the ADC reading RISES as it gets darker (the
 * original firmware's behaviour). 0: it FALLS as it gets darker. Verify on
 * the bench: cover the LDR and watch "LDR:" over Bluetooth, then set this to
 * match. With 0, the thresholds are mirrored around full scale for you.       */
#define LDR_DARK_IS_HIGH     1

#define BUZZER_ON_MS         2000U   /* alarm length, re-armed by new impacts  */
#define REPORT_PERIOD_MS     500U    /* periodic Bluetooth report              */
#define LDR_FILTER_SHIFT     2       /* low-pass: y += (x - y) / 2^shift       */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
ADC_HandleTypeDef hadc1;

UART_HandleTypeDef huart1;

/* USER CODE BEGIN PV */
static uint32_t ldr_raw      = 0;   /* last raw ADC sample                  */
static uint32_t ldr_filtered = 0;   /* low-passed value used for decisions  */
static uint8_t  lamp_on      = 0;
static uint8_t  buzzer_on    = 0;
static uint32_t buzzer_off_at = 0;  /* HAL tick when the alarm should stop  */
static uint32_t impact_count = 0;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_ADC1_Init(void);
static void MX_USART1_UART_Init(void);
/* USER CODE BEGIN PFP */
static void ldr_update(void);
static void lamp_update(void);
static uint8_t vibration_update(uint32_t now);
static void bt_report(uint8_t vib_now);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

/* Read the latest ADC sample (continuous mode) and low-pass it. */
static void ldr_update(void)
{
  if (HAL_ADC_PollForConversion(&hadc1, 2) == HAL_OK)
  {
    ldr_raw = HAL_ADC_GetValue(&hadc1);
    if (ldr_filtered == 0U)
    {
      ldr_filtered = ldr_raw;                       /* seed on first sample */
    }
    else
    {
      ldr_filtered = (uint32_t)((int32_t)ldr_filtered +
                     (((int32_t)ldr_raw - (int32_t)ldr_filtered) >> LDR_FILTER_SHIFT));
    }
  }
}

/* Headlamp with hysteresis. Works on a "darkness" value so either divider
 * orientation uses the same logic. */
static void lamp_update(void)
{
#if LDR_DARK_IS_HIGH
  uint32_t darkness = ldr_filtered;
#else
  uint32_t darkness = 4095U - ldr_filtered;
#endif

  if (!lamp_on && darkness > LDR_DARK_ON_COUNTS)
  {
    lamp_on = 1;
  }
  else if (lamp_on && darkness < LDR_DARK_OFF_COUNTS)
  {
    lamp_on = 0;
  }
  HAL_GPIO_WritePin(LED_PORT, LED_PIN, lamp_on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}
/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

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
  MX_ADC1_Init();
  MX_USART1_UART_Init();
  /* USER CODE BEGIN 2 */
  HAL_ADC_Start(&hadc1);            /* continuous conversion, polled below */
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    static uint32_t last_report = 0;
    uint32_t now = HAL_GetTick();

    ldr_update();                       /* sample + filter the LDR          */
    lamp_update();                      /* headlamp with hysteresis         */
    uint8_t vib = vibration_update(now);/* poll sensor, run buzzer timer    */

    /* Periodic Bluetooth report; vibration_update() also forces an early
     * report by returning 2 on a *new* impact. */
    if (vib == 2U || (now - last_report) >= REPORT_PERIOD_MS)
    {
      bt_report(vib != 0U);
      last_report = now;
    }
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
  RCC_PeriphCLKInitTypeDef PeriphClkInit = {0};

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL4;
  RCC_OscInitStruct.PLL.PREDIV = RCC_PREDIV_DIV1;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_0) != HAL_OK)
  {
    Error_Handler();
  }
  PeriphClkInit.PeriphClockSelection = RCC_PERIPHCLK_USART1|RCC_PERIPHCLK_ADC12;
  PeriphClkInit.Usart1ClockSelection = RCC_USART1CLKSOURCE_PCLK2;
  PeriphClkInit.Adc12ClockSelection = RCC_ADC12PLLCLK_DIV1;
  if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInit) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief ADC1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_ADC1_Init(void)
{

  /* USER CODE BEGIN ADC1_Init 0 */

  /* USER CODE END ADC1_Init 0 */

  ADC_MultiModeTypeDef multimode = {0};
  ADC_ChannelConfTypeDef sConfig = {0};

  /* USER CODE BEGIN ADC1_Init 1 */

  /* USER CODE END ADC1_Init 1 */

  /** Common config
  */
  hadc1.Instance = ADC1;
  hadc1.Init.ClockPrescaler = ADC_CLOCK_ASYNC_DIV1;
  hadc1.Init.Resolution = ADC_RESOLUTION_12B;
  hadc1.Init.ScanConvMode = ADC_SCAN_DISABLE;
  hadc1.Init.ContinuousConvMode = ENABLE;
  hadc1.Init.DiscontinuousConvMode = DISABLE;
  hadc1.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
  hadc1.Init.ExternalTrigConv = ADC_SOFTWARE_START;
  hadc1.Init.DataAlign = ADC_DATAALIGN_RIGHT;
  hadc1.Init.NbrOfConversion = 1;
  hadc1.Init.DMAContinuousRequests = DISABLE;
  hadc1.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
  hadc1.Init.LowPowerAutoWait = DISABLE;
  hadc1.Init.Overrun = ADC_OVR_DATA_OVERWRITTEN;
  if (HAL_ADC_Init(&hadc1) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure the ADC multi-mode
  */
  multimode.Mode = ADC_MODE_INDEPENDENT;
  if (HAL_ADCEx_MultiModeConfigChannel(&hadc1, &multimode) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Regular Channel
  */
  sConfig.Channel = ADC_CHANNEL_1;
  sConfig.Rank = ADC_REGULAR_RANK_1;
  sConfig.SingleDiff = ADC_SINGLE_ENDED;
  sConfig.SamplingTime = ADC_SAMPLETIME_19CYCLES_5;
  sConfig.OffsetNumber = ADC_OFFSET_NONE;
  sConfig.Offset = 0;
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN ADC1_Init 2 */

  /* USER CODE END ADC1_Init 2 */

}

/**
  * @brief USART1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART1_UART_Init(void)
{

  /* USER CODE BEGIN USART1_Init 0 */

  /* USER CODE END USART1_Init 0 */

  /* USER CODE BEGIN USART1_Init 1 */

  /* USER CODE END USART1_Init 1 */
  huart1.Instance = USART1;
  huart1.Init.BaudRate = 9600;
  huart1.Init.WordLength = UART_WORDLENGTH_8B;
  huart1.Init.StopBits = UART_STOPBITS_1;
  huart1.Init.Parity = UART_PARITY_NONE;
  huart1.Init.Mode = UART_MODE_TX_RX;
  huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart1.Init.OverSampling = UART_OVERSAMPLING_16;
  huart1.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
  huart1.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
  if (HAL_UART_Init(&huart1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART1_Init 2 */

  /* USER CODE END USART1_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOB, GPIO_PIN_1|GPIO_PIN_4, GPIO_PIN_RESET);

  /*Configure GPIO pin : PA1 */
  GPIO_InitStruct.Pin = GPIO_PIN_1;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pins : PB1 PB4 */
  GPIO_InitStruct.Pin = GPIO_PIN_1|GPIO_PIN_4;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */

/* Polls the vibration sensor every pass (no blocking delays anywhere in the
 * main loop, so a pulse is only missed while a UART report is in flight) and
 * runs the buzzer timer without HAL_Delay().
 * Returns 0: no vibration, 1: vibration seen during an alarm already running,
 * 2: a new impact just started an alarm. */
static uint8_t vibration_update(uint32_t now)
{
  uint8_t result = 0U;

  if (HAL_GPIO_ReadPin(VIB_PORT, VIB_PIN) == GPIO_PIN_SET)   /* DO HIGH = shock */
  {
    result = buzzer_on ? 1U : 2U;
    if (!buzzer_on)
    {
      impact_count++;
      buzzer_on = 1U;
      HAL_GPIO_WritePin(BUZZER_PORT, BUZZER_PIN, GPIO_PIN_SET);
    }
    buzzer_off_at = now + BUZZER_ON_MS;                      /* (re)arm timer */
  }
  else if (buzzer_on && (int32_t)(now - buzzer_off_at) >= 0) /* tick-wrap safe */
  {
    buzzer_on = 0U;
    HAL_GPIO_WritePin(BUZZER_PORT, BUZZER_PIN, GPIO_PIN_RESET);
  }
  return result;
}

/* One line over the HC-05 (USART1, 9600 8N1), e.g.
 *   LDR: 1234 | LED: 1 | Vibration: 0 | Impacts: 3\r\n                      */
static void bt_report(uint8_t vib_now)
{
  char msg[80];
  int len = snprintf(msg, sizeof msg,
                     "LDR: %lu | LED: %u | Vibration: %u | Impacts: %lu\r\n",
                     (unsigned long)ldr_filtered, (unsigned)lamp_on,
                     (unsigned)vib_now, (unsigned long)impact_count);
  if (len > 0)
  {
    HAL_UART_Transmit(&huart1, (uint8_t *)msg,
                      (uint16_t)((len < (int)sizeof msg) ? len : (int)sizeof msg - 1), 100);
  }
}

/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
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