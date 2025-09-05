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
#include "main.h"
#include <string.h>   // HAL_UART_Transmit에서 사용하는 strlen용
#include <stdio.h>

/* USER CODE BEGIN Includes_RTOSTasks */
#include "dwt.h"
#include "decim16.h"
#include "ringf32.h"
#include "bench.h"
#include "usb_host.h"
#include "usbh_audio.h"

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"
/* USER CODE END Includes_RTOSTasks */

/* USER CODE BEGIN PV */
extern volatile ApplicationTypeDef Appli_state;
extern char USBHPath[4];
extern USBH_HandleTypeDef hUsbHostFS;
extern volatile uint8_t g_usb_dbg_enable;

SemaphoreHandle_t xBinarySemaphore;
UART_HandleTypeDef huart2;

/* 태스크 핸들 (다른 파일에서 extern 가능) */
TaskHandle_t g_inferTaskHandle = NULL;
TaskHandle_t g_ctrlTaskHandle  = NULL;
/* USER CODE END PV */

// 진동 데이터 센싱 관련 상수 정의
#define SAMPLES_TO_SAVE 1024
#define CHANNELS 2
#define BYTES_PER_SAMPLE 3
#define FRAME_SIZE (CHANNELS * BYTES_PER_SAMPLE)
#define SCALE_FACTOR (0.10197f / 32550.0f)
#define DOWNSAMPLE_FACTOR 3

// 함수 선언
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART2_UART_Init(void);
void MX_USB_HOST_Process(void);
int32_t convert24bitToInt32(uint8_t *p);


// --- 추가: 더미 태스크 프로토타입 ---
void StartInferTask(void *pvParameters);
void StartControlTask(void *pvParameters);

/**
  * @brief  터미널에 문자열을 출력하는 함수
  */
void vPrintString(const char *str) {
//	vTaskSuspendScheduler();
    HAL_UART_Transmit(&huart2, (uint8_t*)str, strlen(str), HAL_MAX_DELAY);
//    xTaskResumeScheduler();
}

/**
  * @brief  USB init 태스크. 주기 10ms
  */
void vUSBInitTask(void *pvParameters)
{
    vPrintString("[USB] Init task start\r\n");

    if (MX_USB_HOST_Init, 1) {} // 그냥 구분선용 주석

    MX_USB_HOST_Init();

    for (;;)
    {
        MX_USB_HOST_Process();  // 반드시 주기적으로 호출
        vTaskDelay(pdMS_TO_TICKS(1));
    }
}


void vApplicationMallocFailedHook(void) {
    while(1);
}

void vApplicationIdleHook(void) {
    // Optional: Idle task hook
}

void vApplicationTickHook(void) {
    // Optional: Tick hook
}

void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName) {
    while(1);
}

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
        HAL_UART_Transmit(&huart2, (uint8_t *)str, strlen(str), HAL_MAX_DELAY);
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

void vUSBReadTask(void *pvParameters)
{
    AUDIO_HandleTypeDef *audio_handle;
    uint8_t *buf;

    // 48kHz → 16kHz(3:1) 다운샘플러
    Decim16_Init();

    // 링버퍼(스케줄러 시작 전 Bench_InitBuffersAndRB() 호출 필수)
    ringf32_t *ring16k = bench_get_ring16k();
    configASSERT(ring16k && ring16k->buf);

    // READY까지 상태 메시지
    ApplicationTypeDef last = 0xFF;
    while (Appli_state != APPLICATION_READY) {
        if (Appli_state != last) {
            last = Appli_state;
            char s[64];
            int n = snprintf(s, sizeof(s),
                             "[WAIT] app=%d g=%d e=%d\r\n",
                             (int)last, (int)hUsbHostFS.gState, (int)hUsbHostFS.EnumState);
            HAL_UART_Transmit(&huart2, (uint8_t*)s, n, 100);
        }
        vTaskDelay(pdMS_TO_TICKS(200));
    }
    HAL_UART_Transmit(&huart2, (uint8_t*)"[WAIT] READY!\r\n", 15, 50);

    // ★ 측정 시작하므로 USB 주기 디버그([DBG]) 끔
    g_usb_dbg_enable = 0;

    // DWT 사이클 카운터
    static int dwt_inited = 0;
    if (!dwt_inited) { DWT_Init(); dwt_inited = 1; }
    const uint32_t fcpu = SystemCoreClock;

    // 프레임 정보 1회 출력(레지스터 확인용)
    audio_handle = (AUDIO_HandleTypeDef *)hUsbHostFS.pActiveClass->pData;
    if (audio_handle) {
        char s[96];
        int n = snprintf(s, sizeof(s),
            "[AUDIO] frame_len=%u pipe=%u supported=%d\r\n",
            (unsigned)audio_handle->microphone.frame_length,
            (unsigned)audio_handle->microphone.Pipe,
            (int)audio_handle->microphone.supported);
        HAL_UART_Transmit(&huart2, (uint8_t*)s, n, 50);
    }

    // ── 1) 다운샘플 1개 주기 (N=100) ───────────────────────────
    const int ONE_N = 100;
    int one_cnt = 0;
    uint32_t t_prev = 0, t1_min = 0xFFFFFFFF, t1_max = 0;
    uint64_t t1_sum = 0;
    int one_done = 0;

    // ── 2) 2048개 블록 수집 시간 ───────────────────────────────
    const int BLK_TARGET = 2048;
    const int BLK_N = 100;        // 100블록 통계
    int blk_cnt = 0;
    uint32_t t_blk0 = 0;

    int   blk_stat_cnt = 0;
    float blk_min_ms = 1e9f, blk_max_ms = 0.0f, blk_sum_ms = 0.0f;

    for (;;) {
        audio_handle = (AUDIO_HandleTypeDef *)hUsbHostFS.pActiveClass->pData;
        if (audio_handle && audio_handle->microphone.supported) {
            buf = audio_handle->microphone.buf;
            if (buf) {
                if (USBH_IsocReceiveData(&hUsbHostFS,
                                         buf,
                                         audio_handle->microphone.frame_length,
                                         audio_handle->microphone.Pipe) == USBH_OK) {

                    int frames = audio_handle->microphone.frame_length / FRAME_SIZE;

                    for (int i = 0; i < frames; i++) {
                        // 24-bit L 채널 → float(g)
                        int32_t s24 = convert24bitToInt32(&buf[i * FRAME_SIZE]);
                        float   xin = s24 * SCALE_FACTOR;

                        // 48k → 16k decimation (3:1)
                        float y16;
                        if (Decim16_Pushf(xin, &y16)) {
                            // 16k 샘플 하나가 "막 생성된 순간"
                            uint32_t now = DWT_Cyccnt();

                            // (1) 1개 주기 N=100
                            if (!one_done) {
                                if (one_cnt == 0) {
                                    t_prev = now; one_cnt = 1;
                                } else if (one_cnt <= ONE_N) {
                                    uint32_t dt = now - t_prev;
                                    t_prev = now;
                                    if (dt < t1_min) t1_min = dt;
                                    if (dt > t1_max) t1_max = dt;
                                    t1_sum += dt;
                                    one_cnt++;
                                    if (one_cnt == ONE_N + 1) {
                                        float avg_us = (float)(t1_sum / ONE_N) * 1e6f / (float)fcpu;
                                        float min_us = (float)t1_min * 1e6f / (float)fcpu;
                                        float max_us = (float)t1_max * 1e6f / (float)fcpu;
                                        char s[120];
                                        int n = snprintf(s, sizeof(s),
                                            "[MEAS] One-sample latency (N=%d): avg %.2f us, min %.2f, max %.2f\r\n",
                                            ONE_N, avg_us, min_us, max_us);
                                        HAL_UART_Transmit(&huart2, (uint8_t*)s, n, 50);
                                        one_done = 1;
                                    }
                                }
                            }

                            // (2) 2048개 블록 수집 시간
                            if (blk_cnt == 0) t_blk0 = now;   // 블록 시작
                            blk_cnt++;
                            if (blk_cnt == BLK_TARGET) {
                                uint32_t dt = now - t_blk0;               // '첫~마지막' 사이(간격 2047개)
                                const float Ts_ms = 1000.0f / 16000.0f;   // 1/16k = 0.0625 ms
                                float span_ms  = (float)dt * 1e3f / (float)fcpu;
                                float block_ms = span_ms + Ts_ms;         // '간격 2048개' 기준 보정

                                // 개별 블록 시간
                                char s2[96];
                                int n2 = snprintf(s2, sizeof(s2),
                                                  "[MEAS] 2048-block collect: %.3f ms\r\n", block_ms);
                                HAL_UART_Transmit(&huart2, (uint8_t*)s2, n2, 50);

                                // 100블록 통계
                                if (block_ms < blk_min_ms) blk_min_ms = block_ms;
                                if (block_ms > blk_max_ms) blk_max_ms = block_ms;
                                blk_sum_ms += block_ms;
                                blk_stat_cnt++;

                                if (blk_stat_cnt == BLK_N) {
                                    float avg_ms = blk_sum_ms / (float)BLK_N;
                                    char s3[128];
                                    int n3 = snprintf(s3, sizeof(s3),
                                        "[MEAS] 2048-block (N=%d): avg %.3f ms, min %.3f, max %.3f\r\n",
                                        BLK_N, avg_ms, blk_min_ms, blk_max_ms);
                                    HAL_UART_Transmit(&huart2, (uint8_t*)s3, n3, 50);

                                    // 필요하면 여기서 [DBG] 다시 켜기
                                    // g_usb_dbg_enable = 1;

                                    blk_stat_cnt = 0;
                                    blk_min_ms = 1e9f; blk_max_ms = 0.0f; blk_sum_ms = 0.0f;
                                }

                                blk_cnt = 0;     // 다음 블록
                            }

                            // 16k 샘플을 링버퍼에 적재
                            (void)ringf32_push_many(ring16k, &y16, 1);
                        }
                    }
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(1));  // USB host 1ms 프레임 맞춤
    }
}


/**
  * @brief  인터럽트 처리를 연기(defer)하여 수행하는 태스크
  */
static void vHandlerTask( void *pvParameters ){
	for (;;){
		xSemaphoreTake( xBinarySemaphore, portMAX_DELAY );
		vPrintString( "Handler task - Processing event.\r\n" );
	}
}


/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  HAL_Init();
  SystemClock_Config();
  MX_GPIO_Init();
  MX_USART2_UART_Init();

  /* USER CODE BEGIN 2 */
  xBinarySemaphore = xSemaphoreCreateBinary();

  if (xBinarySemaphore != NULL)
  {

	  /*
	   * 참고

		xTaskCreateStatic()을 쓰려면 StaticTask_t와 StackType_t 버퍼를 직접 선언해서 넘겨야 합니다. 간단히 쓰려면 지금처럼 xTaskCreate()로 동적 생성하세요.

		configTOTAL_HEAP_SIZE가 충분해야 동적 생성이 성공합니다(부족하면 malloc failed hook 진입).
	   *
	   */

	  Bench_InitBuffersAndRB();  // <<< 여기 추가 (스케줄러 시작 전)

	  // 태스크 생성
	  xTaskCreate(vUSBInitTask,     "USB_Init",  512,  NULL, 4, NULL);
	  xTaskCreate(vUSBReadTask,     "USBRead",  1024,  NULL, 3, NULL); // 4

//	  // 2048 블록 수집·지연 측정 태스크
//	  xTaskCreate(Start2048CollectTask, "2048Collect", 1024, NULL, 3, NULL);

	  // 더미 추론/제어 태스크
	  xTaskCreate(StartInferTask,   "Infer",  512, NULL, 2, &g_inferTaskHandle);
	  xTaskCreate(StartControlTask, "Ctrl",   512, NULL, 1, &g_ctrlTaskHandle);

	  vTaskStartScheduler();

  }

  /* USER CODE END 2 */
  while (1)
  {
  }

}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
  */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE2);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = 16;
  RCC_OscInitStruct.PLL.PLLN = 336;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV4;
  RCC_OscInitStruct.PLL.PLLQ = 7;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }

}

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
  huart2.Init.BaudRate = 115200;
  huart2.Init.WordLength = UART_WORDLENGTH_8B;
  huart2.Init.StopBits = UART_STOPBITS_1;
  huart2.Init.Parity = UART_PARITY_NONE;
  huart2.Init.Mode = UART_MODE_TX_RX;
  huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart2) != HAL_OK)
  {
    Error_Handler();
  }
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
  GPIO_InitStruct.Pin = B1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(B1_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pin : LD2_Pin */
  GPIO_InitStruct.Pin = LD2_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LD2_GPIO_Port, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */
  HAL_NVIC_SetPriority(EXTI15_10_IRQn, 5, 0);
  HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);
  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */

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
