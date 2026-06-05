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
#include "cmsis_os.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <CLCD_I2C.h>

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
ADC_HandleTypeDef hadc1;

I2C_HandleTypeDef hi2c1;

TIM_HandleTypeDef htim1;

UART_HandleTypeDef huart1;

osThreadId SensorTaskHandle;
/* USER CODE BEGIN PV */

/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_ADC1_Init(void);
static void MX_I2C1_Init(void);
static void MX_TIM1_Init(void);
static void MX_USART1_UART_Init(void);

/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
//define chan
#define MQ2_PIN GPIO_PIN_0
#define MQ2_PORT GPIOA
#define BAT_PIN GPIO_PIN_1
#define BAT_PORT GPIOA
#define BUZZER_Pin GPIO_PIN_2
#define BUZZER_GPIO_Port GPIOA
#define BATTERY_THRESHOLD_PERCENT 10

//define time delay
#define FIRE_COOLDOWN_MS 180000
#define SENSOR_DELAY 500
#define BATTERY_DELAY 10000
#define VOLTAGE_MAX 11.1
#define VOLTAGE_MIN 7.5

//Enum
typedef enum {
	 FIRE_ALARM = 1,  		// Bao chay
	 FIRE_SAFE  = 2,   		// Het chay
	 FIRE_LOW_BATTERY = 3, 	//Canh bao pin yeu
}EventType_t;

typedef struct {
    EventType_t event_id; //ID
    uint8_t value; 		// Task B: Dùng để chứa % pin
} SystemMsg_t;

//
CLCD_I2C_Name LCD1;

// Khai báo Handle thuần FreeRTOS cho Queue và Semaphore
QueueHandle_t xQueue_ESP = NULL;
SemaphoreHandle_t xFireSemaphore = NULL;

// Protype Function
int Read_ADC(ADC_HandleTypeDef *hadcx);
uint8_t Get_Battery_Percent_From_ADC(void);
void LCD_Print_Battery(uint8_t percent);
void Task_Sensor(void *pvParameters);
void Task_Battery_LCD(void *pvParameters);
void Task_FireAlarm(void *pvParameters);
void Task_ESP_Comm(void *pvParameters);

//Function
int Read_ADC(ADC_HandleTypeDef *hadcx){
	if(hadcx == &hadc1){
		HAL_ADC_Start(&hadc1);
		HAL_ADC_PollForConversion(&hadc1, 200);
		int value = HAL_ADC_GetValue(&hadc1);
		HAL_ADC_Stop(&hadc1);
		return value;
	}
	return 0;
}

uint8_t Get_Battery_Percent_From_ADC()
{	//Nmax= 3444 - 20
	//N50 = 3257 - 20
	//N10 = 2978
	int value = Read_ADC(&hadc1);
	if(value > 3420){ // voltage_output >= 3.7
		return 90;
	}
	else if(value > 3200){ //voltage > 3.5
		return 70;
	}
	else if(value > 2978){ //voltage >3.2
		return 50;
	}
	else{
		return 10; //  voltage <3.2
	}
}

void LCD_Print_Battery(uint8_t percent) {
    char lcd_buf[16];
    //Xóa
    CLCD_I2C_SetCursor(&LCD1, 0, 1); // Cột 0, Hàng 1
    CLCD_I2C_WriteString(&LCD1, "                "); // 16 dấu cách

    // Bước 2: Đóng gói % pin
    sprintf(lcd_buf, "Pin: %d%%", percent);

    // Bước 3: In
    CLCD_I2C_SetCursor(&LCD1, 0, 1);
    CLCD_I2C_WriteString(&LCD1, lcd_buf);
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

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_ADC1_Init();
  MX_I2C1_Init();
  MX_TIM1_Init();
  MX_USART1_UART_Init();
  /* USER CODE BEGIN 2 */
  // Khoi tao LCD
  CLCD_I2C_Init(&LCD1, &hi2c1, 0x4e, 16, 2);
  CLCD_I2C_SetCursor(&LCD1, 0, 0);
  CLCD_I2C_WriteString(&LCD1, "He Thong Ready");

  // 1. Khởi tạo Hàng đợi (Queue) - chứa tối đa 5 gói tin SystemMsg_t
  xQueue_ESP = xQueueCreate(5, sizeof(SystemMsg_t));

  // 2. Khởi tạo Semaphore Nhị phân để báo cháy từ Task A sang Task C
  xFireSemaphore = xSemaphoreCreateBinary();

   // Kiểm tra nếu khởi tạo phần cứng RTOS thành công thì mới tạo Task
   if (xQueue_ESP != NULL && xFireSemaphore != NULL)
   {

       // 3. Tạo Task bằng API gốc xTaskCreate (Không phụ thuộc CMSIS)
       // Cú pháp: xTaskCreate(Hàm_Task, "Tên_Task", Kích_thước_Stack, Tham_số, Mức_ưu_tiên, Handle);

       xTaskCreate(Task_Sensor,      "Task_Sensor",  128, NULL, 3, NULL); // Task A - Ưu tiên 3
       xTaskCreate(Task_Battery_LCD, "Task_BatLCD",  256, NULL, 1, NULL); // Task B - Ưu tiên 1
       xTaskCreate(Task_FireAlarm,   "Task_Alarm",   128, NULL, 4, NULL); // Task C - Ưu tiên 4
       xTaskCreate(Task_ESP_Comm,    "Task_ESP",     256, NULL, 2, NULL); // Task D - Ưu tiên 2
    }
  /* USER CODE END 2 */

  /* USER CODE BEGIN RTOS_MUTEX */
  /* add mutexes, ... */
  /* USER CODE END RTOS_MUTEX */

  /* USER CODE BEGIN RTOS_SEMAPHORES */
  /* add semaphores, ... */
  /* USER CODE END RTOS_SEMAPHORES */

  /* USER CODE BEGIN RTOS_TIMERS */
  /* start timers, add new ones, ... */
  /* USER CODE END RTOS_TIMERS */

  /* USER CODE BEGIN RTOS_QUEUES */
  /* add queues, ... */
  /* USER CODE END RTOS_QUEUES */

  /* Create the thread(s) */
  /* definition and creation of SensorTask */
//  osThreadDef(SensorTask, Task01, osPriorityIdle, 0, 128);
//  SensorTaskHandle = osThreadCreate(osThread(SensorTask), NULL);

  /* USER CODE BEGIN RTOS_THREADS */
  /* add threads, ... */
  /* USER CODE END RTOS_THREADS */

  /* Start scheduler */
  osKernelStart();

  /* We should never get here as control is now taken by the scheduler */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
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
  RCC_PeriphCLKInitTypeDef PeriphClkInit = {0};

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL9;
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
  PeriphClkInit.PeriphClockSelection = RCC_PERIPHCLK_ADC;
  PeriphClkInit.AdcClockSelection = RCC_ADCPCLK2_DIV6;
  if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInit) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief ADC1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_ADC1_Init(void)
{

  /* USER CODE BEGIN ADC1_Init 0 */

  /* USER CODE END ADC1_Init 0 */

  ADC_ChannelConfTypeDef sConfig = {0};

  /* USER CODE BEGIN ADC1_Init 1 */

  /* USER CODE END ADC1_Init 1 */

  /** Common config
  */
  hadc1.Instance = ADC1;
  hadc1.Init.ScanConvMode = ADC_SCAN_DISABLE;
  hadc1.Init.ContinuousConvMode = DISABLE;
  hadc1.Init.DiscontinuousConvMode = DISABLE;
  hadc1.Init.ExternalTrigConv = ADC_SOFTWARE_START;
  hadc1.Init.DataAlign = ADC_DATAALIGN_RIGHT;
  hadc1.Init.NbrOfConversion = 1;
  if (HAL_ADC_Init(&hadc1) != HAL_OK)
  {
    Error_Handler();
  }

  /** Configure Regular Channel
  */
  sConfig.Channel = ADC_CHANNEL_1;
  sConfig.Rank = ADC_REGULAR_RANK_1;
  sConfig.SamplingTime = ADC_SAMPLETIME_239CYCLES_5;
  if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN ADC1_Init 2 */

  /* USER CODE END ADC1_Init 2 */

}

/**
  * @brief I2C1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_I2C1_Init(void)
{

  /* USER CODE BEGIN I2C1_Init 0 */

  /* USER CODE END I2C1_Init 0 */

  /* USER CODE BEGIN I2C1_Init 1 */

  /* USER CODE END I2C1_Init 1 */
  hi2c1.Instance = I2C1;
  hi2c1.Init.ClockSpeed = 100000;
  hi2c1.Init.DutyCycle = I2C_DUTYCYCLE_2;
  hi2c1.Init.OwnAddress1 = 0;
  hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
  hi2c1.Init.OwnAddress2 = 0;
  hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
  hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN I2C1_Init 2 */

  /* USER CODE END I2C1_Init 2 */

}

/**
  * @brief TIM1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_TIM1_Init(void)
{

  /* USER CODE BEGIN TIM1_Init 0 */

  /* USER CODE END TIM1_Init 0 */

  TIM_ClockConfigTypeDef sClockSourceConfig = {0};
  TIM_MasterConfigTypeDef sMasterConfig = {0};
  TIM_OC_InitTypeDef sConfigOC = {0};
  TIM_BreakDeadTimeConfigTypeDef sBreakDeadTimeConfig = {0};

  /* USER CODE BEGIN TIM1_Init 1 */

  /* USER CODE END TIM1_Init 1 */
  htim1.Instance = TIM1;
  htim1.Init.Prescaler = 0;
  htim1.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim1.Init.Period = 65535;
  htim1.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim1.Init.RepetitionCounter = 0;
  htim1.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  if (HAL_TIM_Base_Init(&htim1) != HAL_OK)
  {
    Error_Handler();
  }
  sClockSourceConfig.ClockSource = TIM_CLOCKSOURCE_INTERNAL;
  if (HAL_TIM_ConfigClockSource(&htim1, &sClockSourceConfig) != HAL_OK)
  {
    Error_Handler();
  }
  if (HAL_TIM_PWM_Init(&htim1) != HAL_OK)
  {
    Error_Handler();
  }
  sMasterConfig.MasterOutputTrigger = TIM_TRGO_RESET;
  sMasterConfig.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
  if (HAL_TIMEx_MasterConfigSynchronization(&htim1, &sMasterConfig) != HAL_OK)
  {
    Error_Handler();
  }
  sConfigOC.OCMode = TIM_OCMODE_PWM1;
  sConfigOC.Pulse = 0;
  sConfigOC.OCPolarity = TIM_OCPOLARITY_HIGH;
  sConfigOC.OCNPolarity = TIM_OCNPOLARITY_HIGH;
  sConfigOC.OCFastMode = TIM_OCFAST_DISABLE;
  sConfigOC.OCIdleState = TIM_OCIDLESTATE_RESET;
  sConfigOC.OCNIdleState = TIM_OCNIDLESTATE_RESET;
  if (HAL_TIM_PWM_ConfigChannel(&htim1, &sConfigOC, TIM_CHANNEL_1) != HAL_OK)
  {
    Error_Handler();
  }
  sBreakDeadTimeConfig.OffStateRunMode = TIM_OSSR_DISABLE;
  sBreakDeadTimeConfig.OffStateIDLEMode = TIM_OSSI_DISABLE;
  sBreakDeadTimeConfig.LockLevel = TIM_LOCKLEVEL_OFF;
  sBreakDeadTimeConfig.DeadTime = 0;
  sBreakDeadTimeConfig.BreakState = TIM_BREAK_DISABLE;
  sBreakDeadTimeConfig.BreakPolarity = TIM_BREAKPOLARITY_HIGH;
  sBreakDeadTimeConfig.AutomaticOutput = TIM_AUTOMATICOUTPUT_DISABLE;
  if (HAL_TIMEx_ConfigBreakDeadTime(&htim1, &sBreakDeadTimeConfig) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN TIM1_Init 2 */

  /* USER CODE END TIM1_Init 2 */
  HAL_TIM_MspPostInit(&htim1);

}

/**
  * @brief USART1 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART1_UART_Init(void)
{

  /* USER CODE BEGIN USART1_Init 0 */

  /* USER CODE END USART1_Init 0 */

  /* USER CODE BEGIN USART1_Init 1 */

  /* USER CODE END USART1_Init 1 */
  huart1.Instance = USART1;
  huart1.Init.BaudRate = 115200;
  huart1.Init.WordLength = UART_WORDLENGTH_8B;
  huart1.Init.StopBits = UART_STOPBITS_1;
  huart1.Init.Parity = UART_PARITY_NONE;
  huart1.Init.Mode = UART_MODE_TX_RX;
  huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart1.Init.OverSampling = UART_OVERSAMPLING_16;
  if (HAL_UART_Init(&huart1) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART1_Init 2 */

  /* USER CODE END USART1_Init 2 */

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
  __HAL_RCC_GPIOD_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(BUZZER_GPIO_Port, BUZZER_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin : PA0 */
  GPIO_InitStruct.Pin = GPIO_PIN_0;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pin : BUZZER_Pin */
  GPIO_InitStruct.Pin = BUZZER_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(BUZZER_GPIO_Port, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */
 //TASK A: ĐỌC CẢM BIẾN MQ2 (Chu kỳ 500ms)
void Task_Sensor(void *pvParameters) {
    bool is_start_alarm = false;     // Cờ ghi nhớ trạng thái cháy
    uint32_t last_send_time = 0;     // Lưu mốc thời gian gửi tin nhắn gần nhất

    while(1)
    {
      // Đọc chân Digital D0 của MQ2 (Mức LOW/RESET là phát hiện khói)
      if (HAL_GPIO_ReadPin(MQ2_PORT, MQ2_PIN) == GPIO_PIN_RESET)
      {
           // Nhả semaphore cho Task C (Kích hoạt còi báo)
           xSemaphoreGive(xFireSemaphore);

           // Chống spam
          uint32_t current_time = xTaskGetTickCount(); // Lấy số Tick hiện tại
          if (is_start_alarm == false || (current_time - last_send_time >= pdMS_TO_TICKS(FIRE_COOLDOWN_MS))) {

              SystemMsg_t msg;
              msg.event_id = FIRE_ALARM;
              msg.value = 1;

              // Đẩy gói tin vào Queue, thời gian chờ gửi bằng 0 (Non-blocking)
              xQueueSend(xQueue_ESP, &msg, 0);

              is_start_alarm = true;
              last_send_time = current_time;
          }
       }
       else
       {
           // Khi đã AN TOÀN trở lại
           if (is_start_alarm == true)
           {
               SystemMsg_t msg;
               msg.event_id = FIRE_SAFE;
               msg.value = 0;

               xQueueSend(xQueue_ESP, &msg, 0);
               xSemaphoreGive(xFireSemaphore); //Baos tắt còi
               is_start_alarm = false; // Hạ cờ trạng thái cháy
           }
       }

       // Độc lập delay bằng hàm gốc FreeRTOS
       vTaskDelay(SENSOR_DELAY);
    }
}


void Task_Battery_LCD(void *pvParameters)
{
	bool is_low_batt_sent = false;
    while(1) {
        // 1. Đo V và % dung lượng pin
        uint8_t battery_percent = Get_Battery_Percent_From_ADC();
        // 2. In lên màn hình LCD
        LCD_Print_Battery(battery_percent);

        if (battery_percent <= BATTERY_THRESHOLD_PERCENT && is_low_batt_sent == false)
        {
        	SystemMsg_t msg;
        	msg.event_id = FIRE_LOW_BATTERY;
        	msg.value = battery_percent;

        	xQueueSend(xQueue_ESP, &msg, 0);

        	is_low_batt_sent = true; // Kéo cờ lên để không spam nữa
         }
         else if (battery_percent > BATTERY_THRESHOLD_PERCENT)
         {
             is_low_batt_sent = false;
         }

        // Đóng băng Task 10 giây
        vTaskDelay(BATTERY_DELAY);
    }
}

void Task_FireAlarm(void *pvParameters)
{
    while(1)
    {
        // Ngủ đông vô thời hạn (portMAX_DELAY) cho đến khi Task A "nhả" Semaphore
        if (xSemaphoreTake(xFireSemaphore, portMAX_DELAY) == pdTRUE)
        {
        	if (HAL_GPIO_ReadPin(MQ2_PORT, MQ2_PIN) == GPIO_PIN_RESET)
        	{
               // Nếu chân cảm biến là Mức Thấp (Có khói) -> BẬT CÒI
        		HAL_GPIO_WritePin(BUZZER_GPIO_Port, BUZZER_Pin, GPIO_PIN_SET);
             }
  	         else
             {
  	        	 // Nếu chân cảm biến là Mức Cao (Đã hết khói) -> TẮT CÒI
  	        	 HAL_GPIO_WritePin(BUZZER_GPIO_Port, BUZZER_Pin, GPIO_PIN_RESET);
             }
        }
    }
}

void Task_ESP_Comm(void *pvParameters){
    SystemMsg_t rx_msg;
    uint8_t tx_data;

    while(1) {
        // Chờ Queue xQueue_ESP
        if (xQueueReceive(xQueue_ESP, &rx_msg, portMAX_DELAY) == pdTRUE) {

//            // Xóa rỗng bộ đệm chuỗi
//           memset(uart_buffer, 0, sizeof(uart_buffer));

            // Phân tích ID sự kiện nhận được từ các Task khác bằng switch-case
            switch (rx_msg.event_id) {
                case FIRE_ALARM:
                	tx_data = (uint8_t)(rx_msg.event_id) + '0'; // 1
                    break;

                case FIRE_SAFE:
                	tx_data = (uint8_t)(rx_msg.event_id) + '0'; // 2
                    break;

                case FIRE_LOW_BATTERY:
                	tx_data = (uint8_t)(rx_msg.event_id) + '0'; //3
                    break;
            }

            // Đẩy chuỗi lệnh AT hoàn chỉnh qua cổng UART1 sang mạch ESP8266
            HAL_UART_Transmit(&huart1, &tx_data, 1, 200);
        }
    }
}
/* USER CODE END 4 */

/* USER CODE BEGIN Header_Task01 */
/**
  * @brief  Function implementing the SensorTask thread.
  * @param  argument: Not used
  * @retval None
  */
/* USER CODE END Header_Task01 */
//void Task01(void const * argument)
//{
//  /* USER CODE BEGIN 5 */
////	osDelay(1);
//  /* USER CODE END 5 */
//}

/**
  * @brief  Period elapsed callback in non blocking mode
  * @note   This function is called  when TIM4 interrupt took place, inside
  * HAL_TIM_IRQHandler(). It makes a direct call to HAL_IncTick() to increment
  * a global variable "uwTick" used as application time base.
  * @param  htim : TIM handle
  * @retval None
  */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  /* USER CODE BEGIN Callback 0 */

  /* USER CODE END Callback 0 */
  if (htim->Instance == TIM4)
  {
    HAL_IncTick();
  }
  /* USER CODE BEGIN Callback 1 */

  /* USER CODE END Callback 1 */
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
