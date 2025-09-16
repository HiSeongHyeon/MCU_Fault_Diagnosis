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

#include "main.h"

/* USER CODE BEGIN Includes */
#include <string.h>
#include <stdio.h>
/* USER CODE END Includes */

#include "usb_host.h"
#include "usbh_audio.h"

/* USER CODE BEGIN RTOS_Includes */
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"
/* USER CODE END RTOS_Includes */

/* USER CODE BEGIN Private_Defines */
/* 진동 데이터 센싱 관련 상수 정의 */
#define SAMPLES_TO_SAVE    2048
#define CHANNELS           2
#define BYTES_PER_SAMPLE   3
#define FRAME_SIZE         (CHANNELS * BYTES_PER_SAMPLE)
#define SCALE_FACTOR       (0.10197f / (32550.0f * 1.02575f))
#define DOWNSAMPLE_FACTOR  3
/* USER CODE END Private_Defines */

/* USER CODE BEGIN Private_Macros */
/* USER CODE END Private_Macros */

/* USER CODE BEGIN PV */
/* 전역/외부 심볼 */
extern ApplicationTypeDef Appli_state;
extern char USBHPath[4];
extern USBH_HandleTypeDef hUsbHostFS;

SemaphoreHandle_t xBinarySemaphore;
UART_HandleTypeDef huart2;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART2_UART_Init(void);
/* USER CODE BEGIN PFP */
/* Cube가 I2C를 생성했다면 i2c.h가 생기며 MX_I2C1_Init도 생성됩니다.
   나중에 LCD를 쓸 때 main에서 MX_I2C1_Init()을 호출할 계획이면
   i2c.h를 include하고 아래 프로토타입을 추가하세요. (지금은 호출하지 않음)
   // #include "i2c.h"
   // static void MX_I2C1_Init(void);
*/

void MX_USB_HOST_Process(void);
int32_t convert24bitToInt32(uint8_t *p);

/* 프린트/태스크/헬퍼 함수 프로토타입 */
void vPrintString(const char *str);
void vTask1Function(void *pvParameters);
void vTask2Function(void *pvParameters);
void vUSBInitTask(void *pvParameters);
void vUSBReadTask(void *pvParameters);
static void vHandlerTask(void *pvParameters);
void DumpHexUART(uint8_t *buf, uint16_t len);
/* USER CODE END PFP */

/* USER CODE BEGIN 0 */
/* USER 영역(전역 함수 구현 전 준비 공간) */
/* USER CODE END 0 */

/* USER CODE BEGIN App_Hooks */
void vApplicationMallocFailedHook(void) { while(1); }
void vApplicationIdleHook(void) { /* Optional */ }
void vApplicationTickHook(void) { /* Optional */ }
void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName) { (void)xTask; (void)pcTaskName; while(1); }

void vApplicationGetIdleTaskMemory( StaticTask_t **ppxIdleTaskTCBBuffer,
                                   StackType_t **ppxIdleTaskStackBuffer,
                                   uint32_t *pulIdleTaskStackSize ) {
  static StaticTask_t xIdleTaskTCB;
  static StackType_t uxIdleTaskStack[ configMINIMAL_STACK_SIZE ];
  *ppxIdleTaskTCBBuffer = &xIdleTaskTCB;
  *ppxIdleTaskStackBuffer = uxIdleTaskStack;
  *pulIdleTaskStackSize = configMINIMAL_STACK_SIZE;
}

void vApplicationGetTimerTaskMemory( StaticTask_t **ppxTimerTaskTCBBuffer,
                                    StackType_t **ppxTimerTaskStackBuffer,
                                    uint32_t *pulTimerTaskStackSize ) {
  static StaticTask_t xTimerTaskTCB;
  static StackType_t uxTimerTaskStack[ configTIMER_TASK_STACK_DEPTH ];
  *ppxTimerTaskTCBBuffer = &xTimerTaskTCB;
  *ppxTimerTaskStackBuffer = uxTimerTaskStack;
  *pulTimerTaskStackSize = configTIMER_TASK_STACK_DEPTH;
}
/* USER CODE END App_Hooks */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{
  /* USER CODE BEGIN 1 */
  /* (필요 시 프리런 초기화 코드) */
  /* USER CODE END 1 */

  HAL_Init();
  SystemClock_Config();

  MX_GPIO_Init();
  MX_USART2_UART_Init();
  /* USER CODE BEGIN 2 */
  /* I2C를 Cube에서 추가했다면 여기서 MX_I2C1_Init() 호출을 추가해도 됩니다.
     (현재 동작 보존을 위해 기본값은 호출하지 않음)
     // MX_I2C1_Init();
  */

  /* 세마포어 생성 및 태스크 시작 */
  xBinarySemaphore = xSemaphoreCreateBinary();
  if (xBinarySemaphore != NULL) {
    xTaskCreate(vUSBInitTask, "USB Task",  512,  NULL, 1, NULL);
    xTaskCreate(vUSBReadTask, "USBRead",  1024,  NULL, 2, NULL);
    // 필요 시 다른 태스크:
    // xTaskCreate(vTask1Function, "Task1", 1000, (void*)"<Task 1>\r\n", 1, NULL);
    // xTaskCreate(vTask2Function, "Task2", 1000, (void*)"<Task 2>\r\n", 2, NULL);
    // xTaskCreate(vHandlerTask,   "Handler",1000, NULL, 3, NULL);
    vTaskStartScheduler();
  }
  /* USER CODE END 2 */

  /* USER CODE BEGIN 3 */
  while (1) {
    /* 스케줄러가 돌지 못할 경우를 위한 안전 루프 */
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  /* USER CODE BEGIN SysInit */
  /* 현재 구성 유지: HSI → PLL → SYSCLK=84MHz, PLLQ=7로 48MHz 확보 */
  /* USER CODE END SysInit */

  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE2);

  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = 16;
  RCC_OscInitStruct.PLL.PLLN = 336;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV4;
  RCC_OscInitStruct.PLL.PLLQ = 7;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK) { Error_Handler(); }

  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider  = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;
  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK) { Error_Handler(); }
}

/* USER CODE BEGIN 4 */
/* ===== 사용자 함수 구현부 ===== */

void vPrintString(const char *str) {
  HAL_UART_Transmit(&huart2, (uint8_t*)str, strlen(str), HAL_MAX_DELAY);
}

void vTask1Function(void *pvParameters){
  char *pcTaskName = (char *)pvParameters;
  const TickType_t xDelay250ms = pdMS_TO_TICKS(250);
  for(;;){
    vPrintString(pcTaskName);
    vTaskDelay(xDelay250ms);
  }
}

void vTask2Function(void *pvParameters){
  char *pcTaskName = (char *)pvParameters;
  const TickType_t xDelay250ms = pdMS_TO_TICKS(250);
  for(;;){
    vPrintString(pcTaskName);
    vTaskDelay(xDelay250ms);
  }
}

/**
  * @brief  받은 진동 데이터 터미널에 출력하는 함수 (디버깅용)
  */
void DumpHexUART(uint8_t *buf, uint16_t len)
{
    char str[80];
    for (uint16_t i = 0; i < len; i += 16)
    {
        int chunk_len = (len - i > 16) ? 16 : (len - i);
        int offset = sprintf(str, "%04X: ", i);
        for (int j = 0; j < chunk_len; j++)
        {
            offset += sprintf(&str[offset], "%02X ", buf[i + j]);
        }
        sprintf(&str[offset], "\r\n");
    }
}


int32_t convert24bitToInt32(uint8_t *p) {
  int32_t val = (int32_t)p[0] | ((int32_t)p[1] << 8) | ((int32_t)p[2] << 16);
  if (val & 0x00800000) { val |= 0xFF000000; }  // sign extend
  return val;
}

/**
  * @brief  USB init 태스크. 주기 10ms
  */
void vUSBInitTask(void *pvParameters)
{
  MX_USB_HOST_Init();
    for (;;)
    {
        MX_USB_HOST_Process();
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

/**
  * @brief  USB 가속도계로부터 데이터를 읽고 출력하는 태스크. 주기 10ms
  */
void vUSBReadTask(void *pvParameters)
{
    AUDIO_HandleTypeDef *audio_handle;
    uint8_t *buf;
    char msg[64];

    static int32_t sample_buffer[SAMPLES_TO_SAVE];
    int collected_samples = 0;

    while (Appli_state != APPLICATION_READY) // APPLICATION_READY 상태가 될때까지 대기
    {
        vPrintString("Waiting for USB ready...\r\n");
        vTaskDelay(pdMS_TO_TICKS(500));
    }

    for (;;) {
        audio_handle = (AUDIO_HandleTypeDef *)hUsbHostFS.pActiveClass->pData;

        if (audio_handle && audio_handle->microphone.supported) {
            buf = audio_handle->microphone.buf;

            if (buf) {
                // 데이터 수신
                USBH_StatusTypeDef status = USBH_IsocReceiveData(&hUsbHostFS,
                                                                  buf,
                                                                  audio_handle->microphone.frame_length,
                                                                  audio_handle->microphone.Pipe);
                if (status == USBH_OK) {
                    int frames_in_buf = audio_handle->microphone.frame_length / FRAME_SIZE;

                    for (int i = 0; i < frames_in_buf; i += DOWNSAMPLE_FACTOR)
                    {
                        if (collected_samples < SAMPLES_TO_SAVE)
                        {
                            int32_t sample_val = convert24bitToInt32(&buf[i * FRAME_SIZE]);
                            sample_buffer[collected_samples++] = sample_val; // sample_val * SCALE_FACTOR;
                        }

                        if (collected_samples >= SAMPLES_TO_SAVE) {
                            for (int i = 0; i < SAMPLES_TO_SAVE; i++) {
                            	float sample_val = (float)sample_buffer[i] * SCALE_FACTOR;
                                uint8_t packet[6]; // 헤더 2 + int32 4
                                packet[0] = 0xAA;
                                packet[1] = 0x55;
                                memcpy(&packet[2], &sample_val, sizeof(float));
                                HAL_UART_Transmit(&huart2, packet, sizeof(packet), HAL_MAX_DELAY);
                            }
                            collected_samples = 0;
                        }
                    }
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}

static void vHandlerTask(void *pvParameters){
  (void)pvParameters;
  for(;;){
    xSemaphoreTake(xBinarySemaphore, portMAX_DELAY);
    vPrintString("Handler task - Processing event.\r\n");
  }
}

/**
  * @brief  24bit 수를 32bit 정수로 변환하는 함수
  */
int32_t convert24bitToInt32(uint8_t *p) {
    int32_t val = p[0] | (p[1] << 8) | (p[2] << 16);
    if (val & 0x800000) { // 부호 확장
        val |= 0xFF000000;
    }
    return val;
}
/* USER CODE END 4 */

/**
  * @brief USART2 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART2_UART_Init(void)
{
  /* USER CODE BEGIN USART2_Init 0 */
  /* USER CODE END USART2_Init 0 */

  /* USER CODE BEGIN USART2_Init 1 */
  /* USER CODE END USART2_Init 1 */
  huart2.Instance = USART2;
  huart2.Init.BaudRate   = 921600;
  huart2.Init.WordLength = UART_WORDLENGTH_8B;
  huart2.Init.StopBits   = UART_STOPBITS_1;
  huart2.Init.Parity     = UART_PARITY_NONE;
  huart2.Init.Mode       = UART_MODE_TX_RX;
  huart2.Init.HwFlowCtl  = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart2) != HAL_OK) { Error_Handler(); }
  /* USER CODE BEGIN USART2_Init 2 */
  /* USER CODE END USART2_Init 2 */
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
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(LD2_GPIO_Port, LD2_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin : B1_Pin */
  GPIO_InitStruct.Pin  = B1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(B1_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : LD2_Pin */
  GPIO_InitStruct.Pin   = LD2_Pin;
  GPIO_InitStruct.Mode  = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull  = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LD2_GPIO_Port, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */
  HAL_NVIC_SetPriority(EXTI15_10_IRQn, 5, 0);
  HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);
  /* USER CODE END MX_GPIO_Init_2 */
}

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  __disable_irq();
  while (1) { }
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



