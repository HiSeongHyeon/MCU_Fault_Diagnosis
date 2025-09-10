/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file            : usb_host.c
  * @version         : v1.0_Cube
  * @brief           : This file implements the USB Host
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


#include <stdio.h>
#include "usb_host.h"
#include "usbh_core.h"
#include "usbh_audio.h"
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* USER CODE BEGIN PV */
/* Private variables ---------------------------------------------------------*/

/* USER CODE END PV */

/* USER CODE BEGIN PFP */
/* Private function prototypes -----------------------------------------------*/

/* USER CODE END PFP */

/* USB Host core handle declaration */
ApplicationTypeDef Appli_state = APPLICATION_IDLE;

/*
 * -- Insert your variables declaration here --
 */
/* USER CODE BEGIN 0 */
extern UART_HandleTypeDef huart2;
extern USBH_HandleTypeDef hUsbHostFS;

/* 활성(선택된) 마이크의 bSubframeSize/비트수/샘플레이트/프레임길이 출력 */
static void AUDIO_PrintActiveFmtAndConfirm16k(void)
{
    AUDIO_HandleTypeDef *haudio =
        (AUDIO_HandleTypeDef*)hUsbHostFS.pActiveClass->pData;
    if (!haudio) return;

    char msg[160];
    uint8_t ifnum = haudio->microphone.interface;
    uint8_t alt   = haudio->microphone.AltSettings;

    AUDIO_ASFormatTypeDescTypeDef *fmt = NULL;
    for (int i = 0; i < AUDIO_MAX_AUDIO_STD_INTERFACE; i++) {
        if (!haudio->stream_in[i].valid) continue;
        if (haudio->stream_in[i].interface == ifnum &&
            haudio->stream_in[i].AltSettings == alt) {
            fmt = haudio->class_desc.as_desc[i].FormatTypeDesc;
            break;
        }
    }

    if (fmt) {
        uint32_t fs     = haudio->microphone.frequency;
        uint16_t actual = haudio->microphone.frame_length;
        uint16_t expect = (uint16_t)(fmt->bNrChannels *
                                     fmt->bSubframeSize *
                                     (fs / 1000U));

        int n = snprintf(msg, sizeof(msg),
            "Active FMT: ch=%u, bSubframeSize=%uB, bits=%u\r\n",
            fmt->bNrChannels, fmt->bSubframeSize, fmt->bBitResolution);
        HAL_UART_Transmit(&huart2, (uint8_t*)msg, n, HAL_MAX_DELAY);

        n = snprintf(msg, sizeof(msg),
            "Streaming: %lu Hz (expect frame_len=%u) -> frame_len=%u, EpSize=%u, Alt=%u, IF=%u\r\n",
            (unsigned long)fs, expect, actual,
            haudio->microphone.EpSize, alt, ifnum);
        HAL_UART_Transmit(&huart2, (uint8_t*)msg, n, HAL_MAX_DELAY);

        if (fs != 16000U) {
            n = snprintf(msg, sizeof(msg),
                "[WARN] Not at 16000 Hz yet.\r\n");
            HAL_UART_Transmit(&huart2, (uint8_t*)msg, n, HAL_MAX_DELAY);
        }
    } else {
        int n = snprintf(msg, sizeof(msg),
            "Active FMT: (not found)\r\n");
        HAL_UART_Transmit(&huart2, (uint8_t*)msg, n, HAL_MAX_DELAY);
    }
}

// AS(오디오 스트리밍) 인터페이스/AltSetting/포맷/지원 Fs 덤프
static void AUDIO_DumpAltSettings(void)
{
    AUDIO_HandleTypeDef *haudio = (AUDIO_HandleTypeDef*)hUsbHostFS.pActiveClass->pData;
    if (!haudio) return;

    char msg[160];

    for (int i = 0; i < AUDIO_MAX_AUDIO_STD_INTERFACE; i++) {
        if (!haudio->stream_in[i].valid) continue;

        uint8_t  ifnum = haudio->stream_in[i].interface;
        uint8_t  alt   = haudio->stream_in[i].AltSettings;
        uint16_t mps   = haudio->stream_in[i].EpSize;
        uint16_t poll  = haudio->stream_in[i].Poll;

        int n = snprintf(msg, sizeof(msg),
                         "[AS%02d] IF=%u Alt=%u EpSize=%u Poll=%u\r\n",
                         i, ifnum, alt, mps, poll);
        HAL_UART_Transmit(&huart2, (uint8_t*)msg, n, HAL_MAX_DELAY);

        AUDIO_ASFormatTypeDescTypeDef *fmt = NULL;
        if (haudio->class_desc.as_desc[i].FormatTypeDesc) {
            fmt = haudio->class_desc.as_desc[i].FormatTypeDesc;

            n = snprintf(msg, sizeof(msg),
                         "  FMT: ch=%u subframe=%uB bits=%u SamFreqType=%u\r\n",
                         fmt->bNrChannels, fmt->bSubframeSize, fmt->bBitResolution, fmt->bSamFreqType);
            HAL_UART_Transmit(&huart2, (uint8_t*)msg, n, HAL_MAX_DELAY);

            uint8_t nf = fmt->bSamFreqType;
            for (int k = 0; k < nf && k < AUDIO_MAX_SAMFREQ_NBR; k++) {
                uint32_t fs = (uint32_t)fmt->tSamFreq[k][0]
                            | ((uint32_t)fmt->tSamFreq[k][1] << 8)
                            | ((uint32_t)fmt->tSamFreq[k][2] << 16);
                n = snprintf(msg, sizeof(msg), "    Fs[%d]=%lu Hz\r\n", k, (unsigned long)fs);
                HAL_UART_Transmit(&huart2, (uint8_t*)msg, n, HAL_MAX_DELAY);
            }
        } else {
            n = snprintf(msg, sizeof(msg), "  (no format descriptor)\r\n");
            HAL_UART_Transmit(&huart2, (uint8_t*)msg, n, HAL_MAX_DELAY);
        }
    }
}

// 현재 마이크 스트림(클래스가 잡은 IN 엔드포인트) 정보 로그
static void AUDIO_LogCurrentMic(void)
{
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
/* USER CODE END 0 */

/*
 * user callback declaration
 */
static void USBH_UserProcess(USBH_HandleTypeDef *phost, uint8_t id);

/*
 * -- Insert your external function declaration here --
 */
/* USER CODE BEGIN 1 */

/* USER CODE END 1 */

/**
  * Init USB host library, add supported class and start the library
  * @retval None
  */
USBH_StatusTypeDef status;

void MX_USB_HOST_Init(void)
{
  /* USER CODE BEGIN USB_HOST_Init_PreTreatment */

  /* USER CODE END USB_HOST_Init_PreTreatment */

  /* Init host Library, add supported class and start the library. */
  if (USBH_Init(&hUsbHostFS, USBH_UserProcess, HOST_FS) != USBH_OK)
  {
    Error_Handler();
  }
  if (USBH_RegisterClass(&hUsbHostFS, USBH_AUDIO_CLASS) != USBH_OK)
  {
    Error_Handler();
  }
  if (USBH_Start(&hUsbHostFS) != USBH_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USB_HOST_Init_PostTreatment */

  /* USER CODE END USB_HOST_Init_PostTreatment */
}

/*
 * Background task
 */
void MX_USB_HOST_Process(void)
{
  /* USB Host Background task */
  USBH_Process(&hUsbHostFS);

  static uint32_t last_debug = 0;
  static uint8_t last_state = 0;

  if(hUsbHostFS.gState != last_state || (HAL_GetTick() - last_debug > 2000))
  {
      const char *enum_str;

      switch(hUsbHostFS.EnumState)
      {
          case 0: enum_str = "ENUM_IDLE"; break;
          case 1: enum_str = "GET_FULL_DEV_DESC"; break;
          case 2: enum_str = "SET_ADDR"; break;
          case 3: enum_str = "GET_CFG_DESC"; break;
          case 4: enum_str = "GET_FULL_CFG_DESC"; break;
          case 5: enum_str = "GET_MFC_STR"; break;
          case 6: enum_str = "GET_PROD_STR"; break;
          case 7: enum_str = "GET_SERIAL_STR"; break;
          case 8: enum_str = "SET_CONFIG"; break;
          case 9: enum_str = "DEV_CONFIGURED"; break;
          default: enum_str = "UNKNOWN_ENUM"; break;
      }

      last_state = hUsbHostFS.gState;
      last_debug = HAL_GetTick();
  }
}

/*
 * STM32 USB Host 스택이 장치 연결/열거/클래스 초기화 단계마다 너한테 “이벤트”를 알려줄 때 호출돼. 각 case는 그 이벤트를 의미
 *
 *
 */

/* usb_host.c 파일 */

static void USBH_UserProcess(USBH_HandleTypeDef *phost, uint8_t id)
{
    char msg[300];

    switch(id) {
    	//케이블이 꽂혔을 때. 아직 열거 전이라 인터페이스/엔드포인트는 열리지 않았어.
        case HOST_USER_CONNECTION:
            Appli_state = APPLICATION_START;
            sprintf(msg, "USB: Connected - VID:0x%04X PID:0x%04X\r\n",
                   phost->device.DevDesc.idVendor, phost->device.DevDesc.idProduct);
            break;

        case HOST_USER_DISCONNECTION:
            Appli_state = APPLICATION_DISCONNECT;
            sprintf(msg, "USB: Disconnected (State:%d)\r\n",
                   phost->gState);
            break;

        // 클래스가 완전히 초기화되고 스트리밍용 엔드포인트가 열린 후.
        case HOST_USER_CLASS_ACTIVE:
              // 내부 재설정/파이프 재오픈 시간을 조금 줍니다.
              HAL_Delay(100);

              AUDIO_HandleTypeDef *ha =
                  (AUDIO_HandleTypeDef*)hUsbHostFS.pActiveClass->pData;

              if (ha && ha->microphone.supported) {
                ha->microphone.frequency = 16000U;

                /* ▼▼▼ [수정 1] 24비트(3바이트) 기준 기대 프레임 길이 계산 (2*3*16 = 96) ▼▼▼ */
                const uint16_t expect = (uint16_t)(2U * 3U * (16000U / 1000U));

                // Alt=2 (24비트 모드) & frame_len=96 이 될 때까지 최대 300ms 대기합니다.
                uint32_t t0 = HAL_GetTick();
                /* ▼▼▼ [수정 2] AltSettings가 2가 될 때까지 기다리도록 변경 ▼▼▼ */
                while ( (ha->microphone.AltSettings != 2 || ha->microphone.frame_length != expect)
                        && (HAL_GetTick() - t0 < 300U) ) {
                    HAL_Delay(10);
                }

                char m[128];
                /* ▼▼▼ [수정 3] 로그 메시지도 실제 스펙(bps=3)에 맞게 변경 ▼▼▼ */
                int n = snprintf(m, sizeof(m),
                    "Mic IF=%u Alt=%u bps=3 ch=2 fs=%luHz frame_len=%u (expect %u)\r\n",
                    ha->microphone.interface, ha->microphone.AltSettings,
                    (unsigned long)ha->microphone.frequency,
                    ha->microphone.frame_length, expect);
                HAL_UART_Transmit(&huart2, (uint8_t*)m, n, HAL_MAX_DELAY);
              }

              // ★ 여기에서 READY! -> 이제 vUSBReadTask가 시작되어도 안정적임
              Appli_state = APPLICATION_READY;
              sprintf(msg, "USB: CLASS_ACTIVE\r\n");
              break;

        // 호스트가 디바이스의 Configuration을 선택하는 열거 단계.
        case HOST_USER_SELECT_CONFIGURATION:
            sprintf(msg, "USB: Select Configuration - Interfaces:%d\r\n",
                   phost->device.CfgDesc.bNumInterfaces);
            break;

        // 디바이스의 인터페이스와 호환되는 클래스 드라이버가 매칭된 시점.
        case HOST_USER_CLASS_SELECTED:
            AUDIO_DumpAltSettings();
            /* ▼▼▼ [수정 4] 장치의 24비트 모드(Alt=2)를 선택하도록 요청 ▼▼▼ */
            (void)USBH_SetInterface(&hUsbHostFS, /*IF*/1, /*Alt*/2);
            (void)USBH_AUDIO_SetFrequency(&hUsbHostFS, 16000, 2, 24); // 비트 수도 24로 명시
            break;


        default:
            sprintf(msg, "USB: Event %d\r\n", id);
            break;
    }

    HAL_UART_Transmit(&huart2, (uint8_t*)msg, strlen(msg), HAL_MAX_DELAY);
}




/**
  * @}
  */

/**
  * @}
  */

