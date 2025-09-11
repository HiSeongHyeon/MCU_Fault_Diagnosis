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
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include "usb_host.h"
#include "usbh_core.h"
#include "usbh_audio.h"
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

/*
 * AudioStreaming AltSetting 확인!
 */
static void AUDIO_DumpAltSettings(void) {

	// 1. 오디오 정보가 담긴 구조체 포인터 가져오기 */
    AUDIO_HandleTypeDef *haudio = (AUDIO_HandleTypeDef*)hUsbHostFS.pActiveClass->pData;
    if (!haudio) return;

    char msg[128];

    // 2. 장치가 가진 모든 오디오 스트리밍 모드를 순회하는 루프 */
    // stream_in[]: 각 AudioStreaming IN의 (interface, AltSettings, EpSize 등) 보유
    // class_desc.as_desc[]: 각 스트림에 대한 Class-Specific AS/Format 디스크립터
    for (int i = 0; i < AUDIO_MAX_AUDIO_STD_INTERFACE; i++) {
    	// 라이브러리가 발견한 모든 오디오 입력 모드(Alt Setting)의 목록
        if (!haudio->stream_in[i].valid) continue;

        uint8_t  ifnum = haudio->stream_in[i].interface;   // 인터페이스 번호 (Alt Setting이 달라도 인터페이스는 1로 동일, 장치의 기능을 의미)
        uint8_t  alt   = haudio->stream_in[i].AltSettings; // Alt Setting 번호
        uint16_t mps   = haudio->stream_in[i].EpSize;      // EndPoint Size
        uint16_t poll  = haudio->stream_in[i].Poll;        // Poll : 데이터 전송을 얼마나 자주 요청할지?

        // 상세 오디오 포맷 정보(FMT)가 있는지 확인 */
        AUDIO_ASFormatTypeDescTypeDef *fmt = NULL;
        if (haudio->class_desc.as_desc[i].FormatTypeDesc) {
            fmt = haudio->class_desc.as_desc[i].FormatTypeDesc;
        }

        // haudio->stream_in[i]에서 읽어온 4가지 정보 출력
        int n = snprintf(msg, sizeof(msg),
                         "[AS%02d] IF=%u Alt=%u EpSize=%u Poll=%u %s\r\n",
                         i, ifnum, alt, mps, poll, (fmt ? "" : "(no fmt)"));
        HAL_UART_Transmit(&huart2, (uint8_t*)msg, n, HAL_MAX_DELAY);

        //
        if (fmt) {
        	// 지원하는 모든 샘플링레이트(Fs) 목록 출력 (핵심) */
            n = snprintf(msg, sizeof(msg),
                         "  FMT: ch=%u subframe=%uB bits=%u SamFreqType=%u\r\n",
                         fmt->bNrChannels, fmt->bSubframeSize, fmt->bBitResolution, fmt->bSamFreqType);
            HAL_UART_Transmit(&huart2, (uint8_t*)msg, n, HAL_MAX_DELAY);



            // bSamFreqType>0 이면 이산 샘플레이트 목록(tSamFreq[])이 들어있음(3바이트 LE)
            uint8_t nf = fmt->bSamFreqType; // 장치가 지원하는 샘플링레이트 총 개수
            for (int k = 0; k < nf && k < AUDIO_MAX_SAMFREQ_NBR; k++)
            {

            	// 장치가 보내준 샘플링레이트 값은 3바이트 배열(fmt->tSamFreq[k]) 형태
            	// e.g., 16000은 [0x80, 0x3E, 0x00] 와 같이 저장
            	// 이 코드는 비트 연산(|, <<)을 통해 이 3개의 바이트를 조합하여 우리가 아는 십진수 숫자 16000으로 복원하는 역할
                uint32_t fs = (uint32_t)fmt->tSamFreq[k][0]
                            | ((uint32_t)fmt->tSamFreq[k][1] << 8)
                            | ((uint32_t)fmt->tSamFreq[k][2] << 16);
                n = snprintf(msg, sizeof(msg), "    Fs[%d]=%lu Hz\r\n", k, (unsigned long)fs);

                HAL_UART_Transmit(&huart2, (uint8_t*)msg, n, HAL_MAX_DELAY);
            }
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

// USB 호스트 시작 함수
// 1단계: USBH_Init : USB 호스트 기능의 핵심 엔진을 초기화하는 단계
// 2단계: USBH_RegisterClass : 이 USB 호스트는 오디오 클래스 장치(USB 마이크, 사운드카드 등)를 지원합니다
// 3단계: USBH_Start : USB 포트를 활성화하고 실제 장치 연결을 감지하기 시작
void MX_USB_HOST_Init(void)
{
  /* USER CODE BEGIN USB_HOST_Init_PreTreatment */

  /* USER CODE END USB_HOST_Init_PreTreatment */

  /* Init host Library, add supported class and start the library. */
  if (USBH_Init(&hUsbHostFS, USBH_UserProcess, HOST_FS) != USBH_OK) // 인자 설명 (1) 초기화할 USB 호스트 시스템, (2) 콜백 (3) USB_Host Controller ID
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
 *
 * MX_USB_HOST_Process
 *
 * Background task
 *
 * main.c의 vUSBInitTask가 이 함수를 주기적으로 호출함으로써,
 * USB 라이브러리는 장치가 연결되거나 분리되는지, 데이터가 도착했는지 등을 지속적으로 체크하고 필요한 내부 작업을 처리합니다.
 */

/**
  * @brief  USB 호스트의 백그라운드 프로세스를 처리하는 함수.
  * @note   이 함수는 주기적으로 호출되어야 USB 시스템이 정상 동작합니다.
  */
void MX_USB_HOST_Process(void)
{
  /* 1. USB 호스트 라이브러리의 핵심 처리 함수를 호출합니다. */
  // 이 함수가 USB 연결/해제 감지, 데이터 송수신, 열거 과정 등을 모두 처리합니다.
  USBH_Process(&hUsbHostFS);

  /* 아래는 순수 디버깅 목적으로, 현재 USB 상태를 추적하기 위한 코드입니다. */

  // 마지막으로 디버그 정보를 확인했을 때의 시간과 상태를 기억하기 위한 static 변수
  static uint32_t last_debug = 0;
  static uint8_t last_state = 0;

  // 2. USB 상태가 변경되었거나, 마지막 확인 후 2초가 지났는지 확인합니다.
  if(hUsbHostFS.gState != last_state || (HAL_GetTick() - last_debug > 2000))
  {
      // USB 열거 상태를 문자열로 변환하여 저장할 포인터
      const char *enum_str;

      // 3. 현재 USB 열거(Enumeration) 상태 값에 따라 적절한 문자열을 선택합니다.
      switch(hUsbHostFS.EnumState)
      {
          case 0: enum_str = "ENUM_IDLE"; break;             // 열거 시작 전 유휴 상태
          case 1: enum_str = "GET_FULL_DEV_DESC"; break;   // 장치 기술자 요청 단계
          case 2: enum_str = "SET_ADDR"; break;              // 장치 주소 할당 단계
          case 3: enum_str = "GET_CFG_DESC"; break;          // 구성 기술자 요청 단계
          case 4: enum_str = "GET_FULL_CFG_DESC"; break;    // 전체 구성 기술자 요청 단계
          case 5: enum_str = "GET_MFC_STR"; break;           // 제조사 문자열 요청 단계
          case 6: enum_str = "GET_PROD_STR"; break;          // 제품 문자열 요청 단계
          case 7: enum_str = "GET_SERIAL_STR"; break;        // 시리얼 번호 문자열 요청 단계
          case 8: enum_str = "SET_CONFIG"; break;            // 장치 구성 설정 단계
          case 9: enum_str = "DEV_CONFIGURED"; break;        // 장치 구성 완료
          default: enum_str = "UNKNOWN_ENUM"; break;
      }

      // 4. 마지막으로 확인한 상태와 시간을 현재 값으로 업데이트합니다.
      last_state = hUsbHostFS.gState;
      last_debug = HAL_GetTick();

      // 참고: 이 위치에 enum_str 변수를 UART로 출력하는 코드가 있어야
      //      실제로 디버그 로그를 터미널에서 볼 수 있습니다.
      // 예: HAL_UART_Transmit(&huart2, (uint8_t*)enum_str, strlen(enum_str), HAL_MAX_DELAY);
  }
}

/*
 * STM32 USB Host 스택이 장치 연결/열거/클래스 초기화 단계마다 너한테 “이벤트”를 알려줄 때 호출돼. 각 case는 그 이벤트를 의미
 *
 *
 *
 *
 */

/* in usbh_core.h
 * #define HOST_USER_SELECT_CONFIGURATION          0x01U (Step 2)
 * #define HOST_USER_CLASS_ACTIVE                  0x02U (Step 4)
 * #define HOST_USER_CLASS_SELECTED                0x03U (Step 3)
 * #define HOST_USER_CONNECTION                    0x04U (Step 1)
 * #define HOST_USER_DISCONNECTION                 0x05U
 * #define HOST_USER_UNRECOVERED_ERROR             0x06U
 *
 */

static void USBH_UserProcess(USBH_HandleTypeDef *phost, uint8_t id)
{
    char msg[300];

    switch(id) {

    	// Step 1. 케이블이 꽂혔을 때. 아직 열거 전이라 인터페이스/엔드포인트는 열리지 않았어.
        case HOST_USER_CONNECTION:
            Appli_state = APPLICATION_START;
            sprintf(msg, "USB: Connected - VID:0x%04X PID:0x%04X\r\n",
                   phost->device.DevDesc.idVendor, phost->device.DevDesc.idProduct);
            break;

		// Step 2. 호스트가 디바이스의 Configuration을 선택하는 열거 단계.
		case HOST_USER_SELECT_CONFIGURATION:
			sprintf(msg, "USB: Select Configuration - Interfaces:%d\r\n",
				   phost->device.CfgDesc.bNumInterfaces);
			break;

		// Step 3. 디바이스의 인터페이스와 호환되는 클래스 드라이버가 매칭된 시점.
		case HOST_USER_CLASS_SELECTED:

			// 순수하게 디버깅 목적입니다. 개발자는 이 로그를 보고 "아, 이 장치는 16비트(Alt=1)와 24비트(Alt=2) 모드를 지원하는구나 파악
			AUDIO_DumpAltSettings();
//			/* ▼▼▼ [수정 4] 장치의 24비트 모드(Alt=2)를 선택하도록 요청 ▼▼▼ */
//			(void)USBH_SetInterface(&hUsbHostFS, /*IF*/1, /*Alt*/2);
//			// (void)USBH_AUDIO_SetFrequency(&hUsbHostFS, 16000, 2, 24); // 비트 수도 24로 명시
//			(void)USBH_AUDIO_MicSetFrequency(&hUsbHostFS, 16000, 2, 24);
			break;


		/* Step 4.
		 *
		 * * 이벤트 ID: HOST_USER_CLASS_ACTIVE
		 * 의미: 장치 설정이 끝나고, 실제 데이터 스트림이 열려 통신이 가능해진 상태입니다.
		 * 역할: 데이터 수집 시작 전 최종 상태를 확인하고, main.c의 데이터 처리 태스크를 깨웁니다.
		 */
		case HOST_USER_CLASS_ACTIVE:
//			(void)USBH_AUDIO_ForceMicAltAndRate(&hUsbHostFS, 1, 2, 16000, 2, 24);
			// 장치가 인터페이스 변경(SetInterface) 명령을 처리하고 안정화될 시간을 벌어주기 위한 지연입니다.
			HAL_Delay(100);

			// 현재 활성화된 오디오 클래스의 모든 정보가 담긴 데이터 핸들을 가져옵니다.
			AUDIO_HandleTypeDef *ha =
				  (AUDIO_HandleTypeDef*)hUsbHostFS.pActiveClass->pData;

			// 핸들이 유효하고 마이크 기능이 지원되는지 확인합니다.
			if (ha && ha->microphone.supported)
			{
				// 일부 장치가 현재 주파수 요청(GET_CUR)에 제대로 응답하지 않는 경우를 대비해,
				// 우리가 요청했던 16000Hz를 핸들 변수에 직접 설정해 줍니다.
				ha->microphone.frequency = 16000U;

				// 24비트, 16kHz, 2채널 스트림에서 1ms당 기대되는 데이터 크기를 계산합니다.
				// 계산: 2(채널) * 3(바이트/샘플) * 16(kHz/1000) = 96 바이트
				const uint16_t expect = (uint16_t)(2U * 3U * (16000U / 1000U));

				// 아래 while 루프가 무한정 실행되는 것을 방지하기 위해, 타임아웃용 ｃ시작 시간을 기록합니다.
				uint32_t t0 = HAL_GetTick();

				// 장치가 우리가 요청한 상태(Alt=2, frame_len=96)로 완전히 전환될 때까지 최대 300ms 동안 기다립니다.
				while ( (ha->microphone.AltSettings != 2 || ha->microphone.frame_length != expect) // 조건 1: AltSetting이 2이고, 실제 수신 프레임 길이가 96인가?
						&& (HAL_GetTick() - t0 < 1000U) )                                           // 조건 2: 아직 300ms가 지나지 않았는가?
				{
					// 조건이 만족되지 않으면 10ms 대기 후 다시 확인합니다.
					HAL_Delay(10);
				}

				// 최종적으로 확인된 마이크의 현재 상태를 로그로 출력하기 위해 문자열을 만듭니다.
				char m[128];
				int n = snprintf(m, sizeof(m),
					"Mic IF=%u Alt=%u bps=3 ch=2 fs=%luHz frame_len=%u (expect %u)\r\n",
					ha->microphone.interface,       			// 실제 활성화된 인터페이스 번호
					ha->microphone.AltSettings,     			// 실제 활성화된 Alt Setting
					(unsigned long)ha->microphone.frequency,    // 설정된 주파수
					ha->microphone.frame_length,    			// 하드웨어가 실제로 수신한 1ms당 데이터 크기
					expect);                        			// 코드가 기대했던 1ms당 데이터 크기

				// 만들어진 로그 메시지를 PC로 전송합니다.
				HAL_UART_Transmit(&huart2, (uint8_t*)m, n, HAL_MAX_DELAY);
			}

			// *** 가장 중요한 역할 ***
			// 모든 준비가 완료되었음을 알리는 전역 상태 플래그를 'READY'로 변경합니다.
			// 이 신호를 통해 main.c의 vUSBReadTask가 "Waiting for USB ready..." 대기 상태를 끝내고
			// 실제 데이터 수집을 시작하게 됩니다.
			Appli_state = APPLICATION_READY;

			// USB 클래스가 활성화되었음을 알리는 일반 메시지를 생성합니다.
			// (이 메시지는 switch문 밖에서 최종적으로 전송됩니다.)
			sprintf(msg, "USB: CLASS_ACTIVE\r\n");
			break;

        case HOST_USER_DISCONNECTION:
            Appli_state = APPLICATION_DISCONNECT;
            sprintf(msg, "USB: Disconnected (State:%d)\r\n",
                   phost->gState);
            break;

        default:
            sprintf(msg, "USB: Event %d\r\n", id);
            break;
    }

    HAL_UART_Transmit(&huart2, (uint8_t*)msg, strlen(msg), HAL_MAX_DELAY);
}

