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
extern UART_HandleTypeDef huart2;
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* USER CODE BEGIN PV */
/* Private variables ---------------------------------------------------------*/

/* USER CODE END PV */

/* USER CODE BEGIN PFP */
/* Private function prototypes -----------------------------------------------*/

/* USER CODE END PFP */

/* USB Host core handle declaration */
extern UART_HandleTypeDef huart2;
USBH_HandleTypeDef hUsbHostFS;
ApplicationTypeDef Appli_state = APPLICATION_IDLE;

/*
 * -- Insert your variables declaration here --
 */
/* USER CODE BEGIN 0 */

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
 * user callback definition
 */

static void USBH_UserProcess(USBH_HandleTypeDef *phost, uint8_t id)
{
    char msg[300];

    switch(id) {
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

        case HOST_USER_CLASS_ACTIVE:
            Appli_state = APPLICATION_READY;
            sprintf(msg, "USB: CLASS_ACTIVE - Device Class:0x%02X SubClass:0x%02X Protocol:0x%02X\r\n",
                   phost->device.CfgDesc.Itf_Desc[0].bInterfaceClass,
                   phost->device.CfgDesc.Itf_Desc[0].bInterfaceSubClass,
                   phost->device.CfgDesc.Itf_Desc[0].bInterfaceProtocol);
            break;

        case HOST_USER_SELECT_CONFIGURATION:
            sprintf(msg, "USB: Select Configuration - Interfaces:%d\r\n",
                   phost->device.CfgDesc.bNumInterfaces);
            break;

        case HOST_USER_CLASS_SELECTED:
            sprintf(msg, "USB: CLASS_SELECTED - Trying AltSetting 1 for Audio\r\n");
            break;

        default:
            sprintf(msg, "USB: Event %d\r\n", id);
            break;
    }

    HAL_UART_Transmit(&huart2, (uint8_t*)msg, strlen(msg), HAL_MAX_DELAY);
}

//static void USBH_UserProcess(USBH_HandleTypeDef *phost, uint8_t id)
//{
//    char msg[300];
//
//    switch(id) {
//        case HOST_USER_CONNECTION:
//            Appli_state = APPLICATION_START;
//            sprintf(msg, "USB: Connected - VID:0x%04X PID:0x%04X\r\n",
//                   phost->device.DevDesc.idVendor, phost->device.DevDesc.idProduct);
//            break;
//
//        case HOST_USER_DISCONNECTION:
//            Appli_state = APPLICATION_DISCONNECT;
//            sprintf(msg, "USB: Disconnected (State:%d)\r\n",
//                   phost->gState);
//            break;
//
//        case HOST_USER_CLASS_ACTIVE:
//			AUDIO_HandleTypeDef *ha =
//				  (AUDIO_HandleTypeDef*)hUsbHostFS.pActiveClass->pData;
//
//			// 핸들이 유효하고 마이크 기능이 지원되는지 확인합니다.
//			if (ha && ha->microphone.supported)
//			{
//				// 일부 장치가 현재 주파수 요청(GET_CUR)에 제대로 응답하지 않는 경우를 대비해,
//				// 우리가 요청했던 16000Hz를 핸들 변수에 직접 설정해 줍니다.
//				ha->microphone.frequency = 16000U;
//
//				// 24비트, 16kHz, 2채널 스트림에서 1ms당 기대되는 데이터 크기를 계산합니다.
//				// 계산: 2(채널) * 3(바이트/샘플) * 16(kHz/1000) = 96 바이트
//				const uint16_t expect = (uint16_t)(2U * 3U * (16000U / 1000U));
//
//				// 아래 while 루프가 무한정 실행되는 것을 방지하기 위해, 타임아웃용 ｃ시작 시간을 기록합니다.
//				uint32_t t0 = HAL_GetTick();
//
//				// 장치가 우리가 요청한 상태(Alt=2, frame_len=96)로 완전히 전환될 때까지 최대 300ms 동안 기다립니다.
//				while ( (ha->microphone.AltSettings != 2 || ha->microphone.frame_length != expect) // 조건 1: AltSetting이 2이고, 실제 수신 프레임 길이가 96인가?
//						&& (HAL_GetTick() - t0 < 1000U) )                                           // 조건 2: 아직 300ms가 지나지 않았는가?
//				{
//					// 조건이 만족되지 않으면 10ms 대기 후 다시 확인합니다.
//					HAL_Delay(10);
//				}
//
//				// 최종적으로 확인된 마이크의 현재 상태를 로그로 출력하기 위해 문자열을 만듭니다.
//				char m[128];
//				int n = snprintf(m, sizeof(m),
//					"Mic IF=%u Alt=%u bps=3 ch=2 fs=%luHz frame_len=%u (expect %u)\r\n",
//					ha->microphone.interface,       			// 실제 활성화된 인터페이스 번호
//					ha->microphone.AltSettings,     			// 실제 활성화된 Alt Setting
//					(unsigned long)ha->microphone.frequency,    // 설정된 주파수
//					ha->microphone.frame_length,    			// 하드웨어가 실제로 수신한 1ms당 데이터 크기
//					expect);                        			// 코드가 기대했던 1ms당 데이터 크기
//
//				// 만들어진 로그 메시지를 PC로 전송합니다.
//				HAL_UART_Transmit(&huart2, (uint8_t*)m, n, HAL_MAX_DELAY);
//			}
//
//            Appli_state = APPLICATION_READY;
//            sprintf(msg, "USB: CLASS_ACTIVE - Device Class:0x%02X SubClass:0x%02X Protocol:0x%02X\r\n",
//                   phost->device.CfgDesc.Itf_Desc[0].bInterfaceClass,
//                   phost->device.CfgDesc.Itf_Desc[0].bInterfaceSubClass,
//                   phost->device.CfgDesc.Itf_Desc[0].bInterfaceProtocol);
//            break;
//
//        case HOST_USER_SELECT_CONFIGURATION:
//            sprintf(msg, "USB: Select Configuration - Interfaces:%d\r\n",
//                   phost->device.CfgDesc.bNumInterfaces);
//            break;
//
//        case HOST_USER_CLASS_SELECTED:
//            sprintf(msg, "USB: CLASS_SELECTED - Trying AltSetting 1 for Audio\r\n");
//            break;
//
//        default:
//            sprintf(msg, "USB: Event %d\r\n", id);
//            break;
//    }
//
//    HAL_UART_Transmit(&huart2, (uint8_t*)msg, strlen(msg), HAL_MAX_DELAY);
//}




/**
  * @}
  */

/**
  * @}
  */

