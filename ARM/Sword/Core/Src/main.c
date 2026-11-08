/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "dma.h"
#include "i2c.h"
#include "tim.h"
#include "usart.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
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
#define LED_NUM 1
#define RESET_PULSES 50
#define FILTER_N 10  // 滑动窗口大小

uint32_t pwmData[LED_NUM * 24 + RESET_PULSES];
int16_t ax, ay, az;
uint8_t check, data;

// 把 recv_buf 和校准相关的变量全部提上来，变成全局变量！
uint8_t recv_buf[6];
int32_t offsetX = 0, offsetY = 0, offsetZ = 0;
int16_t rawX, rawY, rawZ;

// 滤波相关变量
int16_t bufX[FILTER_N], bufY[FILTER_N], bufZ[FILTER_N];
uint8_t buf_idx = 0;
int32_t sumX = 0, sumY = 0, sumZ = 0;
int16_t filterX, filterY, filterZ; // 滤波后的最终数据

uint8_t combo_step = 0;   // 连招状态机：0=待机，1=第一步完成，2=第二步完成
uint32_t time_step1 = 0;  // 记录第一步的时间戳
uint32_t time_step2 = 0;  // 记录第二步的时间戳

// 2. 计算纯动作加速度（扣掉零偏！）
// 1g 的重力大概对应 16384 的数值。咱们把阈值设低点，比如 1500，方便手挥测试。
int16_t actX = 0;
int16_t actY = 0;
int16_t actZ = 0;


/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

// Re printf to USART1
int fputc(int ch, FILE *f)
{
    HAL_UART_Transmit(&huart1, (uint8_t *)&ch, 1, 0xFFFF);
    return ch;
}

void WS2812_Send(uint16_t num, uint8_t r, uint8_t g, uint8_t b)
{
    uint32_t color = (g << 16) | (r << 8) | b;
    uint16_t i = 0;
    
    for (int j = 0; j < num; j++)
    {
        for (int k = 23; k >= 0; k--)
        {
            if (color & (1 << k)) pwmData[i++] = 58;
            else pwmData[i++] = 29;
        }
    }
    for (int j = 0; j < RESET_PULSES; j++) pwmData[i++] = 0;

    //Stop the last DMA when send data, fangzhi HAL_BUSY 
    HAL_TIM_PWM_Stop_DMA(&htim3, TIM_CHANNEL_1);
    
    // Open DMA Send 
    HAL_TIM_PWM_Start_DMA(&htim3, TIM_CHANNEL_1, pwmData, i);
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
  MX_DMA_Init();  // DMA Init must be ahead to TIMER
  MX_TIM3_Init();
  MX_I2C1_Init();
  MX_USART1_UART_Init();
  
  /* USER CODE BEGIN 2 */
  HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1); // 开启 PWM 通道

  // 1. 读 WHO_AM_I 寄存器 (地址 0x75)
  HAL_I2C_Mem_Read(&hi2c1, 0x68 << 1, 0x75, I2C_MEMADD_SIZE_8BIT, &check, 1, 100);
  
  // 2. 唤醒 MPU6050（解除休眠）
  data = 0x00;
  HAL_I2C_Mem_Write(&hi2c1, 0x68 << 1, 0x6B, I2C_MEMADD_SIZE_8BIT, &data, 1, 100);

  // 3. 设置加速度计量程为 ±2g
  data = 0x00;
  HAL_I2C_Mem_Write(&hi2c1, 0x68 << 1, 0x1C, I2C_MEMADD_SIZE_8BIT, &data, 1, 100);

  // 4. 传感器零偏校准（必须在设备静止时进行）
  for(int i = 0; i < 100; i++) {
      HAL_I2C_Mem_Read(&hi2c1, 0x68 << 1, 0x3B, I2C_MEMADD_SIZE_8BIT, recv_buf, 6, 100);
      rawX = (int16_t)((recv_buf[0] << 8) | recv_buf[1]);
      rawY = (int16_t)((recv_buf[2] << 8) | recv_buf[3]);
      rawZ = (int16_t)((recv_buf[4] << 8) | recv_buf[5]);
      
      offsetX += rawX;
      offsetY += rawY;
      offsetZ += rawZ;
      HAL_Delay(10);
  }
  offsetX /= 100;
  offsetY /= 100;
  offsetZ /= 100;
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */


  while (1)
  {
      // 1. 读取数据并滤波（保留你原有的逻辑）
      HAL_I2C_Mem_Read(&hi2c1, 0x68 << 1, 0x3B, I2C_MEMADD_SIZE_8BIT, recv_buf, 6, 100);
      ax = (int16_t)((recv_buf[0] << 8) | recv_buf[1]);
      ay = (int16_t)((recv_buf[2] << 8) | recv_buf[3]);
      az = (int16_t)((recv_buf[4] << 8) | recv_buf[5]);

      sumX = sumX - bufX[buf_idx] + ax;
      sumY = sumY - bufY[buf_idx] + ay;
      sumZ = sumZ - bufZ[buf_idx] + az;
      
      bufX[buf_idx] = ax;
      bufY[buf_idx] = ay;
      bufZ[buf_idx] = az;

      buf_idx++;
      if(buf_idx >= FILTER_N) buf_idx = 0;

      filterX = sumX / FILTER_N;
      filterY = sumY / FILTER_N;
      filterZ = sumZ / FILTER_N;

      // 2. 计算纯动作加速度（扣掉零偏！）
      // 1g 的重力大概对应 16384 的数值。咱们把阈值设低点，比如 1500，方便手挥测试。
       actX = filterX - offsetX;
       actY = filterY - offsetY;
       actZ = filterZ - offsetZ;

      // 3. 连招状态机 (用 switch 处理，逻辑清爽)
      switch(combo_step)
      {
          case 0: // 待机状态，等待第一步：Y轴正向猛推
              if (actY > 1500) 
              {
                  combo_step = 1;
                  time_step1 = HAL_GetTick(); // 记录当前时间（毫秒）
                  // WS2812_Send(1, 0, 0, 255); // 如果想给点反馈，可以这里闪个蓝灯
              }
              break;

          case 1: // 第一步完成，等待第二步：X轴正向猛推
              if (actX > 1500) 
              {
                  combo_step = 2;
                  time_step2 = HAL_GetTick();
                  // WS2812_Send(1, 0, 255, 0); // 闪个绿灯
              }
              // 超时判定：如果距离第一步超过了 1000ms，说明连招断了，重置！
              else if (HAL_GetTick() - time_step1 > 1000)
              {
                  combo_step = 0; 
              }
              break;

          case 2: // 第二步完成，等待第三步：Z轴或者任意方向重击
              if (actZ < -1500 || actY < -1500) 
              {
                  // 连招成功！
                  combo_step = 0; // 立刻重置，准备下一次
                  
                  // 触发特效！比如亮红灯
                  WS2812_Send(1, 255, 0, 0); 
              }
              else if (HAL_GetTick() - time_step2 > 1000)
              {
                  combo_step = 0; // 超时重置
              }
              break;
      }

      HAL_Delay(20); // 20ms 刷新一次，相当于 50Hz 的判定频率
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

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}

#ifdef  USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
