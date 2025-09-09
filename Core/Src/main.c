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

#include "usb_host.h"
#include "usbh_audio.h"

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"

#include "usbh_audio.h"

// 전역변수 정의
extern ApplicationTypeDef Appli_state;
extern char USBHPath[4];
SemaphoreHandle_t xBinarySemaphore;
UART_HandleTypeDef huart2;
extern USBH_HandleTypeDef hUsbHostFS;

static const char *pcTextForTask1 = "<Task 1> is running\r\n";
static const char *pcTextForTask2 = "<Task 2> is running\r\n";


USBH_HandleTypeDef hUsbHostFS;

// 진동 데이터 센싱 관련 상수 정의
#define SAMPLES_TO_SAVE 1024
#define CHANNELS 2
#define BYTES_PER_SAMPLE 2 // 1-> 3으로 변경!
#define FRAME_SIZE (CHANNELS * BYTES_PER_SAMPLE)
#define SCALE_FACTOR (0.10197f / 32550.0f*1.02574f) // 16kHz : 1.02574, 48kHz : 1.00000
#define DOWNSAMPLE_FACTOR 1

// 함수 선언
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART2_UART_Init(void);
void MX_USB_HOST_Process(void);
int32_t convert24bitToInt32(uint8_t *p);

// 지움: int32_t convert24bitToInt32(...)

static inline int16_t read_i16_le(const uint8_t *p) {
    return (int16_t)(p[0] | (p[1] << 8));
}


/*
 * AudioStreaming AltSetting 확인!
 */
static void AUDIO_DumpAltSettings(void) {
    AUDIO_HandleTypeDef *haudio = (AUDIO_HandleTypeDef*)hUsbHostFS.pActiveClass->pData;
    if (!haudio) return;

    char msg[128];

    // stream_in[]: 각 AudioStreaming IN의 (interface, AltSettings, EpSize 등) 보유
    // class_desc.as_desc[]: 각 스트림에 대한 Class-Specific AS/Format 디스크립터
    for (int i = 0; i < AUDIO_MAX_AUDIO_STD_INTERFACE; i++) {
        if (!haudio->stream_in[i].valid) continue;

        uint8_t  ifnum = haudio->stream_in[i].interface;
        uint8_t  alt   = haudio->stream_in[i].AltSettings;
        uint16_t mps   = haudio->stream_in[i].EpSize;
        uint16_t poll  = haudio->stream_in[i].Poll;

        // 포맷 디스크립터
        AUDIO_ASFormatTypeDescTypeDef *fmt = NULL;
        if (haudio->class_desc.as_desc[i].FormatTypeDesc) {
            fmt = haudio->class_desc.as_desc[i].FormatTypeDesc;
        }

        int n = snprintf(msg, sizeof(msg),
                         "[AS%02d] IF=%u Alt=%u EpSize=%u Poll=%u %s\r\n",
                         i, ifnum, alt, mps, poll, (fmt ? "" : "(no fmt)"));
        HAL_UART_Transmit(&huart2, (uint8_t*)msg, n, HAL_MAX_DELAY);

        if (fmt) {
            n = snprintf(msg, sizeof(msg),
                         "  FMT: ch=%u subframe=%uB bits=%u SamFreqType=%u\r\n",
                         fmt->bNrChannels, fmt->bSubframeSize, fmt->bBitResolution, fmt->bSamFreqType);
            HAL_UART_Transmit(&huart2, (uint8_t*)msg, n, HAL_MAX_DELAY);

            // bSamFreqType>0 이면 이산 샘플레이트 목록(tSamFreq[])이 들어있음(3바이트 LE)
            uint8_t nf = fmt->bSamFreqType;
            for (int k = 0; k < nf && k < AUDIO_MAX_SAMFREQ_NBR; k++) {
                uint32_t fs = (uint32_t)fmt->tSamFreq[k][0]
                            | ((uint32_t)fmt->tSamFreq[k][1] << 8)
                            | ((uint32_t)fmt->tSamFreq[k][2] << 16);
                n = snprintf(msg, sizeof(msg), "    Fs[%d]=%lu Hz\r\n", k, (unsigned long)fs);
                HAL_UART_Transmit(&huart2, (uint8_t*)msg, n, HAL_MAX_DELAY);
            }
        }
    }
}

static void AUDIO_LogCurrentMic(void) {
    AUDIO_HandleTypeDef *haudio = (AUDIO_HandleTypeDef*)hUsbHostFS.pActiveClass->pData;
    if (!haudio) return;
    char msg[160];
    int n = snprintf(msg, sizeof(msg),
        "Mic: IF=%u Alt=%u Ep=0x%02X EpSize=%u Freq=%lu Hz frame_len=%u\r\n",
        haudio->microphone.interface,
        haudio->microphone.AltSettings,
        haudio->microphone.Ep,
        haudio->microphone.EpSize,
        (unsigned long)haudio->microphone.frequency,
        haudio->microphone.frame_length);
    HAL_UART_Transmit(&huart2, (uint8_t*)msg, n, HAL_MAX_DELAY);
}



/**
  * @brief  터미널에 문자열을 출력하는 함수
  */
void vPrintString(const char *str) {
//	vTaskSuspendScheduler();
    HAL_UART_Transmit(&huart2, (uint8_t*)str, strlen(str), HAL_MAX_DELAY);
//    xTaskResumeScheduler();
}


/**
  * @brief  태스크 1. 주기 250ms
  */
void vTask1Function(void *pvParameters){
	char *pcTaskName;
	const TickType_t xDelay250ms = pdMS_TO_TICKS(250);
	pcTaskName = (char *)pvParameters;

	for(;;){
		vPrintString(pcTaskName);
		vTaskDelay(xDelay250ms);
	}
}


/**
  * @brief  태스크 2. 주기 250ms
  */
void vTask2Function(void *pvParameters){
	char *pcTaskName;
	const TickType_t xDelay250ms = pdMS_TO_TICKS(250);
	pcTaskName = (char *)pvParameters;
	for(;;){
		vPrintString(pcTaskName);
		vTaskDelay(xDelay250ms);
	}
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
                    // UART 출력 (16진수 덤프)
//                    DumpHexUART(buf, audio_handle->microphone.frame_length);

                	// &buf[i * FRAME_SIZE]는 프레임의 시작 = L(A) 채널 위치, 현재는 R(B) 채널은 사용하지 않음.
                	// R 채널을 읽으려면 &buf[i * FRAME_SIZE + BYTES_PER_SAMPLE]를 추가로 읽어야 합니다.
                	int frames_in_buf = audio_handle->microphone.frame_length / FRAME_SIZE;
                	for (int i = 0; i < frames_in_buf; i += DOWNSAMPLE_FACTOR) {
                	    if (collected_samples < SAMPLES_TO_SAVE) {
                	        /* ★ L 채널(채널 A)만 저장. 16-bit로 읽도록 수정 */
                	        // int32_t sL = convert24bitToInt32(&buf[i * FRAME_SIZE]); // 기존 24-bit 코드
                	        int16_t sL = read_i16_le(&buf[i * FRAME_SIZE]);          // 수정된 16-bit 코드
                	        sample_buffer[collected_samples++] = (int32_t)sL;       // 버퍼가 int32_t 타입이므로 캐스팅
                	    }
                	}

                }
            }
        }
        if (collected_samples >= SAMPLES_TO_SAVE) {
//            for (int i = 0; i < SAMPLES_TO_SAVE; i++) {
//                // 10진수 문자열로 UART 전송
//            	float scaled_val = sample_buffer[i] * SCALE_FACTOR;
//            	HAL_UART_Transmit(&huart2, (uint8_t*)&scaled_val, sizeof(float), HAL_MAX_DELAY);
//            	int len = snprintf(msg, sizeof(msg), "%.6f\r\n", scaled_val);
//                HAL_UART_Transmit(&huart2, (uint8_t*)msg, len, HAL_MAX_DELAY);
//            }
            collected_samples = 0;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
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

  xBinarySemaphore = xSemaphoreCreateBinary();

  if( xBinarySemaphore != NULL )
  {
//	  xTaskCreate(vTask1Function, "Task 1", 1000, (void*)pcTextForTask1, 1, NULL);
//	  xTaskCreate(vTask2Function, "Task 2", 1000, (void*)pcTextForTask2, 2, NULL);
//	  xTaskCreate(vHandlerTask, "Handler", 1000, NULL, 3, NULL);
	  xTaskCreate(vUSBInitTask, "USB Task", 512, NULL, 1, NULL);
	  xTaskCreate(vUSBReadTask, "USBRead", 1024, NULL, 2, NULL);
	  vTaskStartScheduler();
  }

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
