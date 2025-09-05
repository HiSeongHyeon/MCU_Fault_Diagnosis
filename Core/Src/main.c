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
#include "ringf32.h"
#include "bench.h"
#include "usb_host.h"
#include "usbh_audio.h"

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"

#include "usbh_core.h"   // USBH_SpeedTypeDef, USBH_SPEED_* 정의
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

/*
 * 출력 로그!
 */

// 16kHz 수집 진행 로그: 1이면 누적 샘플 수를 간헐적으로 출력, 0이면 완전 무음
#ifndef MIC_PROGRESS_LOG
#define MIC_PROGRESS_LOG 1
#endif

// 몇 개 16k 샘플마다 한 줄 출력할지(16,000이면 약 1초마다)
#ifndef MIC_PROGRESS_EVERY_SAMPLES
#define MIC_PROGRESS_EVERY_SAMPLES 16000
#endif


// 진동 데이터 센싱 관련 상수 정의
#define SAMPLES_TO_SAVE 1024
#define CHANNELS 2
#define BYTES_PER_SAMPLE 3
#define FRAME_SIZE (CHANNELS * BYTES_PER_SAMPLE)
#define SCALE_FACTOR (0.10197f / 32550.0f)

/* === Inference window & queue === */
#define INFER_WINDOW     2048
#define INFER_Q_LEN      4

typedef struct {
    float *p;       // 포인터만 전달해서 복사비용 제거
    uint32_t len;   // 항상 2048이지만 안전하게
    uint32_t seq;   // 선택: 시퀀스 번호
} infer_msg_t;

QueueHandle_t g_inferQ = NULL;

/* 2-way ping-pong 버퍼 */
static float *g_winA = NULL;
static float *g_winB = NULL;

/* 태스크 프로토타입 */
void StartSensingTask(void *pvParameters);
void StartInferenceTask(void *pvParameters);



// 함수 선언
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART2_UART_Init(void);
void MX_USB_HOST_Process(void);
int32_t convert24bitToInt32(uint8_t *p);


// --- 추가: 더미 태스크 프로토타입 ---
void StartInferTask(void *pvParameters);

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

    // 링버퍼 준비(스케줄러 시작 전 Bench_InitBuffersAndRB() 호출됨)
    ringf32_t *ring16k = bench_get_ring16k();
    configASSERT(ring16k && ring16k->buf);

    // READY 대기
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

    // USB 주기 디버그 끔
    g_usb_dbg_enable = 0;

    // 프레임/포맷 1회 요약 출력
    audio_handle = (AUDIO_HandleTypeDef *)hUsbHostFS.pActiveClass->pData;
    if (audio_handle) {
        // 동적으로 채널/해상도/컨테이너(서브프레임) 크기 읽기
        AUDIO_ASFormatTypeDescTypeDef *fmt =
            audio_handle->class_desc.as_desc[audio_handle->microphone.asociated_as].FormatTypeDesc;

        uint8_t ch     = fmt ? fmt->bNrChannels    : CHANNELS;
        uint8_t bits   = fmt ? fmt->bBitResolution : 24;
        uint8_t cbytes = (fmt && fmt->bSubframeSize) ? fmt->bSubframeSize
                                                     : (uint8_t)((bits + 7U) / 8U);

        // 스택이 기록해 둔 속도를 직접 읽는 쪽이 안전함
        USBH_SpeedTypeDef spd = hUsbHostFS.device.speed;
        uint32_t frames_per_sec = (spd == USBH_SPEED_HIGH) ? 8000U : 1000U; // FS/LS=1000

        // (선택) 로그에 쓰고 싶다면 유지
        const char *spdstr = (spd == USBH_SPEED_HIGH) ? "HS" :
                             (spd == USBH_SPEED_FULL) ? "FS" : "LS";


        uint32_t sr_est = (audio_handle->microphone.frame_length * frames_per_sec) / (cbytes * ch);


        char s[140];
        int n = snprintf(s, sizeof(s),
            "[AUDIO] stream≈%lu Hz, ch=%u, bits=%u, subframe=%uB, frame_len=%u, pipe=%u\r\n",
            (unsigned long)sr_est, ch, bits, cbytes,
            (unsigned)audio_handle->microphone.frame_length,
            (unsigned)audio_handle->microphone.Pipe);
        HAL_UART_Transmit(&huart2, (uint8_t*)s, n, 50);
    }

    for (;;) {
        audio_handle = (AUDIO_HandleTypeDef *)hUsbHostFS.pActiveClass->pData;
        if (audio_handle && audio_handle->microphone.supported) {
            buf = audio_handle->microphone.buf;
            if (buf) {
                if (USBH_IsocReceiveData(&hUsbHostFS,
                                         buf,
                                         audio_handle->microphone.frame_length,
                                         audio_handle->microphone.Pipe) == USBH_OK) {

                	// 동적 프레임 크기/파싱 분기 (컨테이너 우선)
                	AUDIO_ASFormatTypeDescTypeDef *fmt =
                	    audio_handle->class_desc.as_desc[audio_handle->microphone.asociated_as].FormatTypeDesc;

                	uint8_t ch     = fmt ? fmt->bNrChannels    : CHANNELS;
                	uint8_t bits   = fmt ? fmt->bBitResolution : 24;
                	uint8_t cbytes = (fmt && fmt->bSubframeSize) ? fmt->bSubframeSize
                	                                             : (uint8_t)((bits + 7U) / 8U);  // fallback


                	int frame_size_bytes = ch * cbytes;
                	int frames = audio_handle->microphone.frame_length / frame_size_bytes;

                	for (int i = 0; i < frames; i++) {
                	    uint8_t *p = &buf[i * frame_size_bytes];   // L 채널 시작

                	    float xin;
                	    if (cbytes == 3) {
                	        int32_t s24 = convert24bitToInt32(p);  // L: 24-bit(LE, 3B)
                	        xin = (float)s24 * SCALE_FACTOR;       // 24-bit 기준 스케일
                	    } else if (cbytes == 2) {
                	        int16_t s16 = (int16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8)); // L: 16-bit LE
                	        #ifndef SCALE_FACTOR_16
                	        #define SCALE_FACTOR_16 (0.10197f / 32768.0f)
                	        #endif
                	        xin = (float)s16 * SCALE_FACTOR_16;
                	    } else if (cbytes == 4) {
                	        int32_t s32 = (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) |
                	                                ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24)); // L: 32-bit
                	        #ifndef SCALE_FACTOR_32
                	        #define SCALE_FACTOR_32 (0.10197f / 2147483648.0f)
                	        #endif
                	        xin = (float)s32 * SCALE_FACTOR_32;
                	    } else {
                	        // 미지원/이상치: 스킵(원하면 1회 경고 로그 추가)
                	        continue;
                	    }

                	    (void)ringf32_push_many(ring16k, &xin, 1);
                	}

                    }
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(1));  // USB host 1ms 프레임 맞춤
}

// 기존 static void StartSensingTask(...) 본문 전부 교체
void StartSensingTask(void *pv)
{
    (void)pv;
    ringf32_t *ring16k = bench_get_ring16k();
    configASSERT(ring16k);

    // 핑퐁 창
    float *cur  = g_winA;
    float *next = g_winB;
    size_t filled = 0;
    uint32_t seq = 0;

    for (;;) {
        size_t need = INFER_WINDOW - filled;

        // ring에서 확보 가능한 만큼 가져오기
        size_t got = bench_pop_from_ring(&cur[filled], need);  // bench.c 제공 함수
        if (got == 0) { vTaskDelay(pdMS_TO_TICKS(1)); continue; }

        filled += got;

        if (filled == INFER_WINDOW) {
            // infer_msg_t로 보내기 (큐 타입과 반드시 일치)
            infer_msg_t msg = { .p = cur, .len = INFER_WINDOW, .seq = seq++ };
            xQueueSend(g_inferQ, &msg, portMAX_DELAY);

            // 핑퐁
            float *tmp = cur; cur = next; next = tmp;
            filled = 0;
        }
    }
}



// 기존 StartInferenceTask(...) 본문 전부 교체
void StartInferenceTask(void *pvParameters)
{
    (void)pvParameters;

    for (;;) {
        infer_msg_t msg;
        xQueueReceive(g_inferQ, &msg, portMAX_DELAY);

        // === 실제 추론/전처리 자리 ===
        volatile float acc = 0.f;
        for (uint32_t i = 0; i < msg.len; ++i) acc += msg.p[i] * 0.0001f;
        (void)acc;
        // ============================

        // (선택) 진행 로그
        // if ((msg.seq % 8) == 0) vPrintString("[Infer] processed ~1s of audio\r\n");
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

	  Bench_InitBuffersAndRB();

	  // 2048 샘플용 핑퐁 버퍼 동적할당
	  g_winA = (float*)pvPortMalloc(INFER_WINDOW * sizeof(float));
	  g_winB = (float*)pvPortMalloc(INFER_WINDOW * sizeof(float));
	  configASSERT(g_winA && g_winB);

	  /* 2048 창 포인터를 전달할 큐 생성 (요소= infer_msg_t) */
	  g_inferQ = xQueueCreate(INFER_Q_LEN, sizeof(infer_msg_t));
	  configASSERT(g_inferQ);

	  /* USB 호스트 & 리더는 동일 */
	  xTaskCreate(vUSBInitTask,     "USB_Init",  512,  NULL, 4, NULL);
	  xTaskCreate(vUSBReadTask,     "USBRead",  1024,  NULL, 3, NULL);

	  /* 새 센싱 & 인퍼런스 태스크 */
	  xTaskCreate(StartSensingTask,  "Sense",     768, NULL, 3, NULL);
	  xTaskCreate(StartInferenceTask,"Infer",    1024, NULL, 2, &g_inferTaskHandle);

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
