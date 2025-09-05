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

#include "usb_host.h"
#include "usbh_core.h"
#include "usbh_audio.h"
extern UART_HandleTypeDef huart2;

extern volatile uint32_t g_otg_irq_cnt;
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* USER CODE BEGIN PV */
/* Private variables ---------------------------------------------------------*/

/* USER CODE END PV */

/* USER CODE BEGIN PFP */
/* Private function prototypes -----------------------------------------------*/

/* USER CODE END PFP */

/* USB Host core handle declaration */
USBH_HandleTypeDef hUsbHostFS;
volatile ApplicationTypeDef Appli_state = APPLICATION_IDLE;

volatile uint8_t g_usb_dbg_enable = 1;

/*
 * -- Insert your variables declaration here --
 */
/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

/*
 * user callback declaration
 */
static void USBH_UserProcess(USBH_HandleTypeDef *phost, uint8_t id);

static uint32_t last_debug = 0;
static uint32_t last_irq = 0;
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
// usb_host.c

// usb_host.c
#include <stdio.h>          // snprintf
#include <string.h>         // strlen (혹시 쓸 경우)

extern UART_HandleTypeDef huart2;          // UART 로그용
extern volatile uint32_t g_otg_irq_cnt;    // OTG ISR에서 증가시키는 카운터

/* ... 생략 ... */

static const char* enum_to_str(uint8_t e) {
    switch (e) {
        case 0:  return "ENUM_IDLE";
        case 1:  return "GET_FULL_DEV_DESC";
        case 2:  return "SET_ADDR";
        case 3:  return "GET_CFG_DESC";
        case 4:  return "GET_FULL_CFG_DESC";
        case 5:  return "GET_MFC_STR";
        case 6:  return "GET_PROD_STR";
        case 7:  return "GET_SERIAL_STR";
        case 8:  return "SET_CONFIG";
        case 9:  return "DEV_CONFIGURED";
        default: return "UNKNOWN_ENUM";
    }
}

void MX_USB_HOST_Process(void)
{
  USBH_Process(&hUsbHostFS);   // 꼭 돌아가야 하는 상태머신

  if (!g_usb_dbg_enable) return;   // ★ 측정 중이면 아래 로그 생략

  static uint32_t last_tick = 0, last_irq = 0;
  static uint8_t  last_g = 0xFF, last_e = 0xFF;

  uint8_t g = hUsbHostFS.gState;
  uint8_t e = hUsbHostFS.EnumState;

  if (g != last_g || e != last_e || (HAL_GetTick() - last_tick) > 500) {
    last_tick = HAL_GetTick();

    char s[120];
    int n = snprintf(s, sizeof(s),
                     "[DBG] tick=%lu irq=%lu(+%lu) g=%d e=%d app=%d\r\n",
                     (unsigned long)HAL_GetTick(),
                     (unsigned long)g_otg_irq_cnt,
                     (unsigned long)(g_otg_irq_cnt - last_irq),
                     (int)g, (int)e, (int)Appli_state);
    last_irq = g_otg_irq_cnt;
    HAL_UART_Transmit(&huart2, (uint8_t*)s, n, 50);

    last_g = g; last_e = e;
  }
}



//void MX_USB_HOST_Process(void)
//{
//    // 1) 호스트 상태머신
//    USBH_Process(&hUsbHostFS);
//
//    // 2) 상태 변화/주기 디버그
//    static uint32_t last_tick = 0, last_irq = 0;
//    static uint8_t  last_g = 0xFF, last_e = 0xFF;
//    uint8_t g = hUsbHostFS.gState;
//    uint8_t e = hUsbHostFS.EnumState;
//
//    if (g != last_g || e != last_e || (HAL_GetTick() - last_tick) > 500) {
//        last_tick = HAL_GetTick();
//
//        char s[120];
//        int n = snprintf(s, sizeof(s),
//                         "[DBG] tick=%lu irq=%lu(+%lu) g=%d e=%d(%s) app=%d\r\n",
//                         (unsigned long)HAL_GetTick(),
//                         (unsigned long)g_otg_irq_cnt,
//                         (unsigned long)(g_otg_irq_cnt - last_irq),
//                         (int)g, (int)e, enum_to_str(e), (int)Appli_state);
//        last_irq = g_otg_irq_cnt;
//        HAL_UART_Transmit(&huart2, (uint8_t*)s, n, 50);
//
//        last_g = g; last_e = e;
//    }
//}

//void MX_USB_HOST_Process(void)
//{
//    USBH_Process(&hUsbHostFS);
//
//    static uint32_t last_debug = 0;
//    static uint8_t last_state = 0xFF;
//    if (hUsbHostFS.gState != last_state || (HAL_GetTick() - last_debug > 2000)) {
//        const char *enum_str;
//        switch (hUsbHostFS.EnumState) {
//            case 0: enum_str = "ENUM_IDLE"; break;
//            case 1: enum_str = "GET_FULL_DEV_DESC"; break;
//            case 2: enum_str = "SET_ADDR"; break;
//            case 3: enum_str = "GET_CFG_DESC"; break;
//            case 4: enum_str = "GET_FULL_CFG_DESC"; break;
//            case 5: enum_str = "GET_MFC_STR"; break;
//            case 6: enum_str = "GET_PROD_STR"; break;
//            case 7: enum_str = "GET_SERIAL_STR"; break;
//            case 8: enum_str = "SET_CONFIG"; break;
//            case 9: enum_str = "DEV_CONFIGURED"; break;
//            default: enum_str = "UNKNOWN_ENUM"; break;
//        }
//        last_state = hUsbHostFS.gState;
//        last_debug = HAL_GetTick();
//
//        /*
//         * Debugging 용 출력 코드
//         */
//        char line[96];
//        int n = snprintf(line, sizeof(line),
//                         "[USB] gState=%d enum=%s\r\n",
//                         (int)hUsbHostFS.gState, enum_str);
//        HAL_UART_Transmit(&huart2, (uint8_t*)line, n, 100);
//    }
//}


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




/**
  * @}
  */

/**
  * @}
  */

