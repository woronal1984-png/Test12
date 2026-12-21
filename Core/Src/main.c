/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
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
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "crc.h"
#include "dcmi.h"
#include "dma.h"
#include "fatfs.h"
#include "i2c.h"
#include "rtc.h"
#include "sdmmc.h"
#include "spi.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

#include "ov5640.h"
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include "st7735.h"
#include "rgb_convert.h"
#include "ff.h"
#include <stdio.h>   // snprintf
#include <string.h>

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */

/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */


/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
void PeriphCommonClock_Config(void);
static void MPU_Config(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */


uint16_t line_count = 0;
uint32_t frame_count = 0;
uint32_t vsync_count = 0;

volatile uint8_t g_frame_capture_complete = 0;
volatile uint32_t g_frame_counter = 0;

FATFS  g_fs;
FIL    g_file;

/**
 * Ищет первое 32-битное слово, равное нулю.
 *
 * @param buffer  Указатель на массив
 * @param size    Количество слов
 * @param index   [out] Индекс найденного слова
 * @return true, если ноль найден; false, если нет
 */
bool find_first_zero_word(const uint32_t *buffer, uint32_t size, uint32_t *index)
{
    for (uint32_t i = 0; i < size; i++)
    {
        if (buffer[i] == 0)
        {
            *index = i;
            return true;
        }
    }
    return false;
}

uint32_t fps_calc(uint32_t elapsed_ms, uint32_t frames)
{
    if (elapsed_ms == 0) return 0;
    // fps = frames * 1000 / elapsed_ms
    return (uint32_t)(((uint64_t)frames * 1000u) / elapsed_ms);
}

  /*
  * @brief Обработчик завершения DMA для DCMI
  * HAL вызовет эту функцию, когда передача данных закончится
  */
void HAL_DCMI_FrameEventCallback(DCMI_HandleTypeDef *hdcmi) {

    frame_count++;
    g_frame_counter++;
    g_frame_capture_complete = 1;
    HAL_DCMI_Stop(hdcmi);   // остановить всё чисто

}



/**
  * @brief Обработчик ошибок DCMI
  */
volatile uint8_t g_camera_error = 0;

void HAL_DCMI_ErrorCallback(DCMI_HandleTypeDef *hdcmi) {
    // Можно зажечь светодиод ошибки или вывести сообщение в UART
	g_camera_error ++;
}


// Добавим DMA callback для отладки
void HAL_DCMI_LineEventCallback (DCMI_HandleTypeDef *hdcmi) {
    // Этот коллбэк вызывается на каждую строку
	line_count++;

}


void HAL_DCMI_VsyncEventCallback(DCMI_HandleTypeDef *hdcmi) {
    // Этот колбэк должен вызываться на каждый VSYNC
    vsync_count++;
}


FRESULT sd_fs_init(void)
{
    // 1 — монтировать сразу; "" — корень текущего диска
    return f_mount(&g_fs, "", 1);
}


FRESULT save_raw_frame(void)
{
    FRESULT res;
    UINT    written;
    char    name[16];
    FILINFO fno;
    uint32_t  f_counter = g_frame_counter;

    for (;;)
        {
            snprintf(name, sizeof(name), "IMG_%04lu.RAW",
                     (unsigned long)f_counter);

            // Проверяем, существует ли файл
            res = f_stat(name, &fno);
            if (res == FR_NO_FILE)
            {
                // Файла нет — можно использовать это имя
                break;
            }
            else if (res == FR_OK)
            {
                // Файл существует — пробуем следующий номер
            	f_counter++;
                continue;
            }
            else
            {
                // Другая ошибка (например, нет карты/ФС)
                return res;
            }
        }



    // Открываем на запись (создать/перезаписать)
    res = f_open(&g_file, name, FA_CREATE_ALWAYS | FA_WRITE);
    if (res != FR_OK)
        return res;

    // Пишем весь буфер
    res = f_write(&g_file,
                  (const void *)g_camera_frame,
                  IMAGE_BUFFER_BYTES,
                  &written);

    if (res != FR_OK)
    {
        f_close(&g_file);
        return res;
    }

    if (written != IMAGE_BUFFER_BYTES)
    {
        f_close(&g_file);
        return FR_DISK_ERR;   // записалось меньше, чем просили
    }

    res = f_close(&g_file);   // важно: именно close сбрасывает данные на карту
    if (res != FR_OK)
        return res;

    //g_frame_index++;          // следующее имя — на 1 больше
    return FR_OK;
}

/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MPU Configuration--------------------------------------------------------*/
  MPU_Config();

  /* Enable the CPU Cache */

  /* Enable I-Cache---------------------------------------------------------*/
  SCB_EnableICache();

  /* Enable D-Cache---------------------------------------------------------*/
  SCB_EnableDCache();

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* Configure the peripherals common clocks */
  PeriphCommonClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_DMA_Init();
  MX_DCMI_Init();
  MX_RTC_Init();
  MX_I2C1_Init();
  MX_SPI4_Init();
  MX_SDMMC1_SD_Init();
  MX_CRC_Init();
  MX_FATFS_Init();
  /* USER CODE BEGIN 2 */



  // 2. Инициализация дисплея
      ST7735_BL_ON();
      ST7735_Init();
      ST7735_FillScreen(ST7735_BLACK);
      ST7735_DisplayString(10, 10, "Init display...", ST7735_WHITE, ST7735_BLACK);


      // 4. Инициализация камеры
      ST7735_DisplayString(10, 30, "Init camera...", ST7735_WHITE, ST7735_BLACK);
      if (OV5640_Init() != 0) {
          ST7735_DisplayString(10, 50, "Camera FAIL!", ST7735_WHITE, ST7735_BLACK);
          Error_Handler();
      }


      // 5. Запуск захвата
      ST7735_DisplayString(10, 70, "Start capture...", ST7735_WHITE, ST7735_BLACK);

      static uint32_t last_ms    = 0;
      static uint32_t last_frames = 0;
      uint32_t now_ms = HAL_GetTick();

      char buf[16];

      HAL_Delay(1000);
      FRESULT sd_res = sd_fs_init();
      if (sd_res != FR_OK) {
          // карта не смонтирована — обработка ошибки
    	  char err_buf[32];
    	  snprintf(err_buf, sizeof(err_buf), "SD ERR:%d", (int)sd_res);
    	  ST7735_DisplayString(10, 50, err_buf, ST7735_WHITE, ST7735_BLACK);

    	  while(1) {
    	          // Бесконечный цикл — ждём перезагрузки
    	          HAL_Delay(1000);
    	      }
      } else {
    	    // Успешно смонтировано
    	    ST7735_DisplayString(10, 90, "SD OK!", ST7735_WHITE, ST7735_BLACK);
    	}

      OV5640_StartCapture();

  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */

	    if (g_frame_capture_complete) {
	        g_frame_capture_complete = 0;
	        FRESULT r = save_raw_frame();
	        now_ms = HAL_GetTick();
	        if (now_ms - last_ms >= 1000)
	        {
	            uint32_t fps = fps_calc(now_ms - last_ms, g_frame_counter - last_frames);
	            last_ms     = now_ms;
	            last_frames = g_frame_counter;
	            snprintf(buf, sizeof(buf), "%lu", (unsigned long)fps);
	            ST7735_DisplayString(120, 70, buf, ST7735_WHITE, ST7735_BLACK);
	        }

	        raw8_bggr_to_rgb565(g_camera_frame, rgb_buffer, 480, 480);
	        // Обновить дисплей
	        ST7735_DrawImage(20, 20, 48, 48,  rgb_buffer);


	        // Перезапустить захват, если он остановился
	        OV5640_StartCapture();

	    }


  }








  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Supply configuration update enable
  */
  HAL_PWREx_ConfigSupply(PWR_LDO_SUPPLY);

  /** Configure the main internal regulator output voltage
  */
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE0);

  while(!__HAL_PWR_GET_FLAG(PWR_FLAG_VOSRDY)) {}

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_LSI|RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.LSIState = RCC_LSI_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 5;
  RCC_OscInitStruct.PLL.PLLN = 192;
  RCC_OscInitStruct.PLL.PLLP = 2;
  RCC_OscInitStruct.PLL.PLLQ = 8;
  RCC_OscInitStruct.PLL.PLLR = 6;
  RCC_OscInitStruct.PLL.PLLRGE = RCC_PLL1VCIRANGE_2;
  RCC_OscInitStruct.PLL.PLLVCOSEL = RCC_PLL1VCOWIDE;
  RCC_OscInitStruct.PLL.PLLFRACN = 0;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2
                              |RCC_CLOCKTYPE_D3PCLK1|RCC_CLOCKTYPE_D1PCLK1;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.SYSCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB3CLKDivider = RCC_APB3_DIV2;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_APB1_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_APB2_DIV2;
  RCC_ClkInitStruct.APB4CLKDivider = RCC_APB4_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_4) != HAL_OK)
  {
    Error_Handler();
  }
  HAL_RCC_MCOConfig(RCC_MCO1, RCC_MCO1SOURCE_HSE, RCC_MCODIV_1);
}

/**
  * @brief Peripherals Common Clock Configuration
  * @retval None
  */
void PeriphCommonClock_Config(void)
{
  RCC_PeriphCLKInitTypeDef PeriphClkInitStruct = {0};

  /** Initializes the peripherals clock
  */
  PeriphClkInitStruct.PeriphClockSelection = RCC_PERIPHCLK_TIM;
  PeriphClkInitStruct.TIMPresSelection = RCC_TIMPRES_ACTIVATED;

  if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInitStruct) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

 /* MPU Configuration */

void MPU_Config(void)
{
  MPU_Region_InitTypeDef MPU_InitStruct = {0};

  /* Disables the MPU */
  HAL_MPU_Disable();

  /** Initializes and configures the Region and the memory to be protected
  */
  MPU_InitStruct.Enable = MPU_REGION_ENABLE;
  MPU_InitStruct.Number = MPU_REGION_NUMBER0;
  MPU_InitStruct.BaseAddress = 0x24000000;
  MPU_InitStruct.Size = MPU_REGION_SIZE_512KB;
  MPU_InitStruct.SubRegionDisable = 0x00;
  MPU_InitStruct.TypeExtField = MPU_TEX_LEVEL0;
  MPU_InitStruct.AccessPermission = MPU_REGION_FULL_ACCESS;
  MPU_InitStruct.DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE;
  MPU_InitStruct.IsShareable = MPU_ACCESS_NOT_SHAREABLE;
  MPU_InitStruct.IsCacheable = MPU_ACCESS_NOT_CACHEABLE;
  MPU_InitStruct.IsBufferable = MPU_ACCESS_NOT_BUFFERABLE;

  HAL_MPU_ConfigRegion(&MPU_InitStruct);

  /** Initializes and configures the Region and the memory to be protected
  */
  MPU_InitStruct.Number = MPU_REGION_NUMBER1;
  MPU_InitStruct.BaseAddress = 0x30000000;
  MPU_InitStruct.Size = MPU_REGION_SIZE_256KB;
  MPU_InitStruct.SubRegionDisable = 0x0;
  MPU_InitStruct.DisableExec = MPU_INSTRUCTION_ACCESS_ENABLE;
  MPU_InitStruct.IsCacheable = MPU_ACCESS_CACHEABLE;
  MPU_InitStruct.IsBufferable = MPU_ACCESS_BUFFERABLE;

  HAL_MPU_ConfigRegion(&MPU_InitStruct);
  /* Enables the MPU */
  HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);

}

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
