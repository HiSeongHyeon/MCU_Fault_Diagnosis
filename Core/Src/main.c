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

USBH_HandleTypeDef hUsbHostFS;

// 진동 데이터 센싱 관련 상수 정의
#define SAMPLES_TO_SAVE 2048
#define CHANNELS 2
#define BYTES_PER_SAMPLE 3
#define FRAME_SIZE (CHANNELS * BYTES_PER_SAMPLE)
#define SCALE_FACTOR (0.10197f / 32550.0f*1.02574f) // 16kHz : 1.02574, 48kHz : 1.00000
#define DOWNSAMPLE_FACTOR 1

static float sample_buffer[SAMPLES_TO_SAVE];
int collected_samples = 0;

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
  * @brief  USB 가속도계로부터 데이터를 주기적으로 읽고, 처리하여 PC로 전송하는 FreeRTOS 태스크입니다.
  * @param  pvParameters: FreeRTOS 태스크 생성 시 전달되는 인자 (현재는 사용 안 함).
  * @retval None
  */
void vUSBReadTask(void *pvParameters)
{
    /* 오디오 장치 정보에 접근하기 위한 핸들 포인터 */
    AUDIO_HandleTypeDef *audio_handle;
    /* USB 라이브러리가 데이터를 저장할 수신(RX) 버퍼를 가리킬 포인터 */
    uint8_t *usb_rx_buf;

    /* --- 1. USB 장치가 완전히 준비될 때까지 대기하는 동기화 구간 --- */
    // Appli_state는 usb_host.c에서 장치 준비가 완료되면 APPLICATION_READY로 변경됩니다.
    while (Appli_state != APPLICATION_READY)
    {
        // "준비 중..." 메시지를 500ms 간격으로 출력합니다.
        vPrintString("Waiting for USB ready...\r\n");
        // 500ms 동안 이 태스크를 중지하여 다른 태스크(특히 vUSBInitTask)가 실행될 시간을 줍니다.
        vTaskDelay(pdMS_TO_TICKS(500));
    }
    // 대기 루프가 끝나면, 장치 준비가 완료되었음을 알립니다.
    vPrintString("USB Ready! Starting data acquisition...\r\n");

    /* --- 2. 데이터 수집/처리/전송을 위한 무한 루프 --- */
    for (;;)
    {
        // 현재 활성화된 USB 클래스(오디오)의 데이터 핸들을 가져옵니다.
        audio_handle = (AUDIO_HandleTypeDef *)hUsbHostFS.pActiveClass->pData;

        // 핸들이 유효하고 마이크 기능이 지원되는지 안전 확인을 합니다.
        if (audio_handle && audio_handle->microphone.supported)
        {
            // USB 라이브러리가 사용하는 실제 데이터 수신 메모리 버퍼의 주소를 가져옵니다.
            usb_rx_buf = audio_handle->microphone.buf;

            if (usb_rx_buf)
            {
                // USB로부터 실시간 스트리밍(Isochronous) 데이터 수신을 시도합니다.
                if (USBH_IsocReceiveData(&hUsbHostFS,                // USB 호스트 핸들
                                         usb_rx_buf,                 // 데이터를 저장할 버퍼
                                         audio_handle->microphone.frame_length, // 수신할 데이터의 길이 (1ms 분량)
                                         audio_handle->microphone.Pipe) == USBH_OK) // 데이터가 들어올 통로(파이프)
                {
                    // 수신된 데이터 패킷 안에 몇 개의 오디오 프레임(L/R 채널 샘플 쌍)이 있는지 계산합니다.
                    int frames_in_buf = audio_handle->microphone.frame_length / FRAME_SIZE;

                    // 수신된 모든 프레임을 하나씩 처리하기 위해 반복합니다.
                    for (int i = 0; i < frames_in_buf; i++)
                    {
                        // PC로 전송할 버퍼(sample_buffer)가 가득 차지 않았는지 확인합니다.
                        if (collected_samples < SAMPLES_TO_SAVE)
                        {
                            // 수신된 3바이트짜리 원본(raw) 데이터를 32비트 정수로 변환합니다.
                        	// int16_t raw_val = read_i16_le(&usb_rx_buf[i * FRAME_SIZE]);
                        	// int32_t raw_val_B = convert24bitToInt32(&usb_rx_buf[i * FRAME_SIZE + BYTES_PER_SAMPLE]); B만 읽을 거라면
                            int32_t raw_val = convert24bitToInt32(&usb_rx_buf[i * FRAME_SIZE]);

                            // 변환된 정수 값에 스케일 팩터를 곱해 실제 물리량(float)으로 변환한 후,
                            // 전송용 버퍼에 저장하고 샘플 카운터를 1 증가시킵니다.
                            sample_buffer[collected_samples++] = (float)raw_val * SCALE_FACTOR;
                        }
                    }
                }
            }
        }

        /* --- 3. 버퍼가 가득 차면 PC로 일괄 전송 --- */
        // 전송용 버퍼가 SAMPLES_TO_SAVE만큼 가득 찼는지 확인합니다.
        if (collected_samples >= SAMPLES_TO_SAVE)
        {
            // 가득 찬 버퍼의 데이터(2048개의 float 값)를 UART를 통해 PC로 일괄 전송합니다.
            HAL_UART_Transmit(&huart2, (uint8_t*)sample_buffer, SAMPLES_TO_SAVE * sizeof(float), HAL_MAX_DELAY);

            // 버퍼 카운터를 0으로 리셋하여 다음 데이터를 채울 준비를 합니다.
            collected_samples = 0;
        }

        // 데이터 수신 누락을 최소화하면서도 다른 태스크가 실행될 수 있도록 1ms 동안 잠시 대기(CPU 양보)합니다.
        vTaskDelay(pdMS_TO_TICKS(1));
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

  HAL_Init(); // STM32의 HAL(Hardware Abstraction Layer) 라이브러리를 초기화합니다. 플래시 메모리, 시스템 타이머(SysTick) 등 가장 기본적인 하드웨어 설정을 수행
  SystemClock_Config(); // 마이크로컨트롤러의 심장 박동인 시스템 클럭(Clock)을 설정

  MX_GPIO_Init(); // LED나 버튼 같이 범용 입/출력 핀(GPIO)의 기능을 설정
  MX_USART2_UART_Init(); // PC와 시리얼 통신(UART)을 하기 위해 통신 포트를 초기화

  xBinarySemaphore = xSemaphoreCreateBinary(); // 인터럽트와 태스크 간의 동기화를 위해 사용할 바이너리 세마포어를 생성

  if( xBinarySemaphore != NULL )
  {
//	  xTaskCreate(vTask1Function, "Task 1", 1000, (void*)pcTextForTask1, 1, NULL);
//	  xTaskCreate(vTask2Function, "Task 2", 1000, (void*)pcTextForTask2, 2, NULL);
//	  xTaskCreate(vHandlerTask, "Handler", 1000, NULL, 3, NULL);
	  xTaskCreate(vUSBInitTask, "USB Task", 512, NULL, 1, NULL);
	  xTaskCreate(vUSBReadTask, "USBRead", 1024, NULL, 2, NULL);

	  // 이 함수를 호출하면 FreeRTOS 커널이 시스템의 제어권을 가져가고, 등록된 태스크들을 우선순위에 따라 스케줄링하기 시작
	  // 이 함수는 정상적인 경우 절대 반환되지 않으므로, 그 아래에 있는 while(1) 루프는 실행될 일이 없습니다.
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
  huart2.Init.BaudRate = 921600;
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
