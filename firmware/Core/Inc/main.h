/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.h
  * @brief          : Header for main.c file.
  *                   This file contains the common defines of the application.
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32f4xx_hal.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Exported types ------------------------------------------------------------*/
/* USER CODE BEGIN ET */

/* USER CODE END ET */

/* Exported constants --------------------------------------------------------*/
/* USER CODE BEGIN EC */

/* USER CODE END EC */

/* Exported macro ------------------------------------------------------------*/
/* USER CODE BEGIN EM */

/* USER CODE END EM */

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);

/* USER CODE BEGIN EFP */

/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/
#define T_IRQ_Pin GPIO_PIN_0
#define T_IRQ_GPIO_Port GPIOA
#define T_IRQ_EXTI_IRQn EXTI0_IRQn
#define T_DO_Pin GPIO_PIN_1
#define T_DO_GPIO_Port GPIOA
#define T_CS_Pin GPIO_PIN_2
#define T_CS_GPIO_Port GPIOA
#define ROW5_Pin GPIO_PIN_3
#define ROW5_GPIO_Port GPIOA
#define ROW4_Pin GPIO_PIN_4
#define ROW4_GPIO_Port GPIOA
#define TFT_SCK_Pin GPIO_PIN_5
#define TFT_SCK_GPIO_Port GPIOA
#define COL1_Pin GPIO_PIN_6
#define COL1_GPIO_Port GPIOA
#define COL3_Pin GPIO_PIN_7
#define COL3_GPIO_Port GPIOA
#define COL2_Pin GPIO_PIN_0
#define COL2_GPIO_Port GPIOB
#define TFT_CS_Pin GPIO_PIN_1
#define TFT_CS_GPIO_Port GPIOB
#define ROW2_Pin GPIO_PIN_12
#define ROW2_GPIO_Port GPIOB
#define RGB_3V3_Pin GPIO_PIN_13
#define RGB_3V3_GPIO_Port GPIOB
#define ROW1_Pin GPIO_PIN_14
#define ROW1_GPIO_Port GPIOB
#define COL4_Pin GPIO_PIN_15
#define COL4_GPIO_Port GPIOB
#define ROW3_Pin GPIO_PIN_8
#define ROW3_GPIO_Port GPIOA
#define TFT_SDO_Pin GPIO_PIN_4
#define TFT_SDO_GPIO_Port GPIOB
#define TFT_SDI_Pin GPIO_PIN_5
#define TFT_SDI_GPIO_Port GPIOB
#define TFT_DC_Pin GPIO_PIN_8
#define TFT_DC_GPIO_Port GPIOB
#define TFT_RESET_Pin GPIO_PIN_9
#define TFT_RESET_GPIO_Port GPIOB

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
