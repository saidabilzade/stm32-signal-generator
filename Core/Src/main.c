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
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "lcd_i2c.h"
#include <stdbool.h>
#include <stdio.h>
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */
typedef enum {
	WAVE_TRIANGLE = 0,
	WAVE_SQUARE,
	WAVE_SAW_UP,
	WAVE_SAW_DOWN,
	WAVE_COUNT
} Waveform_t;
/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define STEPS_PER_PERIOD    100U    /* Bir periodda nümunə sayı (cüt olmalıdır) */
#define STEP_DELAY_MIN_MS   1U
#define STEP_DELAY_MAX_MS   25U
#define ADC_MAX_VALUE       4095U
#define DAC_MAX_VALUE       4095U
#define DAC_VREF            3.3f
#define AMPLITUDE_STEP      400U
#define AMPLITUDE_MAX       4000U
#define AMPLITUDE_DEFAULT   2000U
#define PERIOD_AVG_COUNT    5U      /* Ortalama aparılan period sayı */
#define DEBOUNCE_MS         200U
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/
ADC_HandleTypeDef hadc1;

DAC_HandleTypeDef hdac;

I2C_HandleTypeDef hi2c1;

/* USER CODE BEGIN PV */
/* Kəsmə (EXTI) ilə əsas dövr arasında bayraqlar */
static volatile bool running = false;
static volatile bool next_wave_flag = false;
static volatile bool prev_wave_flag = false;
static volatile bool amp_up_flag = false;
static volatile bool amp_down_flag = false;

static Waveform_t waveform = WAVE_TRIANGLE;
static uint32_t amplitude = AMPLITUDE_DEFAULT;

/* Period ölçməsi */
static uint32_t period_buf[PERIOD_AVG_COUNT];
static uint32_t period_index = 0;
static uint32_t period_count = 0;
static uint32_t period_last_tick = 0;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_ADC1_Init(void);
static void MX_DAC_Init(void);
static void MX_I2C1_Init(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
/* DAC çıxışını təyin edir */
static void dac_write(uint32_t value) {
	HAL_DAC_SetValue(&hdac, DAC_CHANNEL_1, DAC_ALIGN_12B_R, value);
}

/* Potensiometrdən addım gecikməsini oxuyur (ms) */
static uint32_t read_step_delay_ms(void) {
	static uint32_t delay_ms = STEP_DELAY_MIN_MS;

	HAL_ADC_Start(&hadc1);
	if (HAL_ADC_PollForConversion(&hadc1, 10) == HAL_OK) {
		uint32_t adc = HAL_ADC_GetValue(&hadc1);
		delay_ms = STEP_DELAY_MIN_MS
				+ adc * (STEP_DELAY_MAX_MS - STEP_DELAY_MIN_MS) / ADC_MAX_VALUE;
	}
	HAL_ADC_Stop(&hadc1);

	return delay_ms;
}

/* Periodun verilmiş addımı üçün DAC dəyəri */
static uint32_t waveform_sample(Waveform_t wave, uint32_t step, uint32_t amp) {
	const uint32_t half = STEPS_PER_PERIOD / 2U;

	switch (wave) {
	case WAVE_TRIANGLE:
		return amp * (step < half ? step : STEPS_PER_PERIOD - step) / half;
	case WAVE_SQUARE:
		return (step < half) ? amp : 0U;
	case WAVE_SAW_UP:
		return amp * step / (STEPS_PER_PERIOD - 1U);
	case WAVE_SAW_DOWN:
		return amp * (STEPS_PER_PERIOD - 1U - step) / (STEPS_PER_PERIOD - 1U);
	default:
		return 0U;
	}
}

/* Düymə bayraqlarını emal edir; nəsə dəyişibsə true qaytarır */
static bool process_buttons(void) {
	bool changed = false;

	if (next_wave_flag) {
		next_wave_flag = false;
		waveform = (Waveform_t) ((waveform + 1) % WAVE_COUNT);
		changed = true;
	}
	if (prev_wave_flag) {
		prev_wave_flag = false;
		waveform = (Waveform_t) ((waveform + WAVE_COUNT - 1) % WAVE_COUNT);
		changed = true;
	}
	if (amp_up_flag) {
		amp_up_flag = false;
		amplitude = (amplitude + AMPLITUDE_STEP > AMPLITUDE_MAX) ?
				AMPLITUDE_MAX : amplitude + AMPLITUDE_STEP;
		changed = true;
	}
	if (amp_down_flag) {
		amp_down_flag = false;
		amplitude = (amplitude < AMPLITUDE_STEP) ?
				0U : amplitude - AMPLITUDE_STEP;
		changed = true;
	}

	return changed;
}

/* Bir period generasiya edir; yarımçıq kəsilərsə false qaytarır */
static bool generate_period(uint32_t delay_ms) {
	for (uint32_t step = 0; step < STEPS_PER_PERIOD; step++) {
		if (!running || process_buttons()) {
			return false;
		}
		dac_write(waveform_sample(waveform, step, amplitude));
		HAL_Delay(delay_ms);
	}
	return true;
}

static void period_reset(void) {
	period_index = 0;
	period_count = 0;
	period_last_tick = HAL_GetTick();
}

/* Son periodların ortalamasını saniyə ilə qaytarır */
static float period_update(void) {
	uint32_t now = HAL_GetTick();
	uint32_t sum = 0;

	period_buf[period_index] = now - period_last_tick;
	period_last_tick = now;
	period_index = (period_index + 1U) % PERIOD_AVG_COUNT;
	if (period_count < PERIOD_AVG_COUNT) {
		period_count++;
	}

	for (uint32_t i = 0; i < period_count; i++) {
		sum += period_buf[i];
	}
	return (float) sum / (1000.0f * (float) period_count);
}

/* 2-ci sətir: siqnal, period (s), tezlik (Hz), amplitud (V) */
static void display_update(float period_s) {
	static const char *const names[WAVE_COUNT] = { "UCB", "PWM", "TMI", "DMI" };
	float volts = (float) amplitude * DAC_VREF / (float) DAC_MAX_VALUE;
	char line[17];

	if (period_s > 0.0f) {
		snprintf(line, sizeof(line), "%-3s %3.1f %3.1f %3.1f",
				names[waveform], period_s, 1.0f / period_s, volts);
	} else {
		snprintf(line, sizeof(line), "%-3s --- --- %3.1f", names[waveform], volts);
	}

	LCD_SetCursor(1, 0);
	LCD_Print(line);
}
/* USER CODE END 0 */

/**
 * @brief  The application entry point.
 * @retval int
 */
int main(void) {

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
	MX_DAC_Init();
	MX_I2C1_Init();
	/* USER CODE BEGIN 2 */
	HAL_DAC_Start(&hdac, DAC_CHANNEL_1);
	LCD_Init(&hi2c1);
	bool was_running = false;
	/* USER CODE END 2 */

	/* Infinite loop */
	/* USER CODE BEGIN WHILE */
	while (1) {
		/* USER CODE END WHILE */

		/* USER CODE BEGIN 3 */
		if (!running) {
			dac_write(0);
			HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, GPIO_PIN_RESET);
			was_running = false;
			HAL_Delay(10);
			continue;
		}

		if (!was_running) {
			was_running = true;
			HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, GPIO_PIN_SET);
			LCD_SetCursor(0, 0);
			LCD_Print("SIQ ZAM TEZ AMP");
			display_update(0.0f);
			period_reset();
		}

		if (generate_period(read_step_delay_ms())) {
			display_update(period_update());
		} else if (running) {
			/* Siqnal və ya amplitud dəyişdi: ölçməni yenidən başlat */
			display_update(0.0f);
			period_reset();
		}
	}
	/* USER CODE END 3 */
}

/**
 * @brief System Clock Configuration
 * @retval None
 */
void SystemClock_Config(void) {
	RCC_OscInitTypeDef RCC_OscInitStruct = { 0 };
	RCC_ClkInitTypeDef RCC_ClkInitStruct = { 0 };

	/** Configure the main internal regulator output voltage
	 */
	__HAL_RCC_PWR_CLK_ENABLE();
	__HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE3);

	/** Initializes the RCC Oscillators according to the specified parameters
	 * in the RCC_OscInitTypeDef structure.
	 */
	RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
	RCC_OscInitStruct.HSIState = RCC_HSI_ON;
	RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
	RCC_OscInitStruct.PLL.PLLState = RCC_PLL_NONE;
	if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK) {
		Error_Handler();
	}

	/** Initializes the CPU, AHB and APB buses clocks
	 */
	RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK
			| RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
	RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
	RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
	RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
	RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

	if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_0) != HAL_OK) {
		Error_Handler();
	}
}

/**
 * @brief ADC1 Initialization Function
 * @param None
 * @retval None
 */
static void MX_ADC1_Init(void) {

	/* USER CODE BEGIN ADC1_Init 0 */

	/* USER CODE END ADC1_Init 0 */

	ADC_ChannelConfTypeDef sConfig = { 0 };

	/* USER CODE BEGIN ADC1_Init 1 */

	/* USER CODE END ADC1_Init 1 */

	/** Configure the global features of the ADC (Clock, Resolution, Data Alignment and number of conversion)
	 */
	hadc1.Instance = ADC1;
	hadc1.Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV2;
	hadc1.Init.Resolution = ADC_RESOLUTION_12B;
	hadc1.Init.ScanConvMode = DISABLE;
	hadc1.Init.ContinuousConvMode = ENABLE;
	hadc1.Init.DiscontinuousConvMode = DISABLE;
	hadc1.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
	hadc1.Init.ExternalTrigConv = ADC_SOFTWARE_START;
	hadc1.Init.DataAlign = ADC_DATAALIGN_RIGHT;
	hadc1.Init.NbrOfConversion = 1;
	hadc1.Init.DMAContinuousRequests = DISABLE;
	hadc1.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
	if (HAL_ADC_Init(&hadc1) != HAL_OK) {
		Error_Handler();
	}

	/** Configure for the selected ADC regular channel its corresponding rank in the sequencer and its sample time.
	 */
	sConfig.Channel = ADC_CHANNEL_1;
	sConfig.Rank = 1;
	sConfig.SamplingTime = ADC_SAMPLETIME_480CYCLES;
	if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK) {
		Error_Handler();
	}
	/* USER CODE BEGIN ADC1_Init 2 */

	/* USER CODE END ADC1_Init 2 */

}

/**
 * @brief DAC Initialization Function
 * @param None
 * @retval None
 */
static void MX_DAC_Init(void) {

	/* USER CODE BEGIN DAC_Init 0 */

	/* USER CODE END DAC_Init 0 */

	DAC_ChannelConfTypeDef sConfig = { 0 };

	/* USER CODE BEGIN DAC_Init 1 */

	/* USER CODE END DAC_Init 1 */

	/** DAC Initialization
	 */
	hdac.Instance = DAC;
	if (HAL_DAC_Init(&hdac) != HAL_OK) {
		Error_Handler();
	}

	/** DAC channel OUT1 config
	 */
	sConfig.DAC_Trigger = DAC_TRIGGER_NONE;
	sConfig.DAC_OutputBuffer = DAC_OUTPUTBUFFER_ENABLE;
	if (HAL_DAC_ConfigChannel(&hdac, &sConfig, DAC_CHANNEL_1) != HAL_OK) {
		Error_Handler();
	}
	/* USER CODE BEGIN DAC_Init 2 */

	/* USER CODE END DAC_Init 2 */

}

/**
 * @brief I2C1 Initialization Function
 * @param None
 * @retval None
 */
static void MX_I2C1_Init(void) {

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
	if (HAL_I2C_Init(&hi2c1) != HAL_OK) {
		Error_Handler();
	}
	/* USER CODE BEGIN I2C1_Init 2 */

	/* USER CODE END I2C1_Init 2 */

}

/**
 * @brief GPIO Initialization Function
 * @param None
 * @retval None
 */
static void MX_GPIO_Init(void) {
	GPIO_InitTypeDef GPIO_InitStruct = { 0 };
	/* USER CODE BEGIN MX_GPIO_Init_1 */

	/* USER CODE END MX_GPIO_Init_1 */

	/* GPIO Ports Clock Enable */
	__HAL_RCC_GPIOA_CLK_ENABLE();
	__HAL_RCC_GPIOB_CLK_ENABLE();

	/*Configure GPIO pin Output Level */
	HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, GPIO_PIN_RESET);

	/*Configure GPIO pin : PA5 */
	GPIO_InitStruct.Pin = GPIO_PIN_5;
	GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
	GPIO_InitStruct.Pull = GPIO_NOPULL;
	GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
	HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

	/*Configure GPIO pins : PB0 PB3 PB4 PB5 */
	GPIO_InitStruct.Pin = GPIO_PIN_0 | GPIO_PIN_3 | GPIO_PIN_4 | GPIO_PIN_5;
	GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING;
	GPIO_InitStruct.Pull = GPIO_NOPULL;
	HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

	/*Configure GPIO pin : PA10 */
	GPIO_InitStruct.Pin = GPIO_PIN_10;
	GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING;
	GPIO_InitStruct.Pull = GPIO_NOPULL;
	HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

	/* EXTI interrupt init*/
	HAL_NVIC_SetPriority(EXTI0_IRQn, 0, 0);
	HAL_NVIC_EnableIRQ(EXTI0_IRQn);

	HAL_NVIC_SetPriority(EXTI3_IRQn, 0, 0);
	HAL_NVIC_EnableIRQ(EXTI3_IRQn);

	HAL_NVIC_SetPriority(EXTI4_IRQn, 0, 0);
	HAL_NVIC_EnableIRQ(EXTI4_IRQn);

	HAL_NVIC_SetPriority(EXTI9_5_IRQn, 0, 0);
	HAL_NVIC_EnableIRQ(EXTI9_5_IRQn);

	HAL_NVIC_SetPriority(EXTI15_10_IRQn, 0, 0);
	HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);

	/* USER CODE BEGIN MX_GPIO_Init_2 */

	/* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin) {
	static uint32_t last_press[16];
	uint32_t line = (uint32_t) __builtin_ctz(GPIO_Pin);
	uint32_t now = HAL_GetTick();

	/* Düymə titrəməsinin (bounce) qarşısını alır */
	if (now - last_press[line] < DEBOUNCE_MS) {
		return;
	}
	last_press[line] = now;

	switch (GPIO_Pin) {
	case GPIO_PIN_0:    /* PB0: işə sal / dayandır */
		running = !running;
		break;
	case GPIO_PIN_10:   /* PA10: növbəti siqnal */
		next_wave_flag = true;
		break;
	case GPIO_PIN_5:    /* PB5: əvvəlki siqnal */
		prev_wave_flag = true;
		break;
	case GPIO_PIN_3:    /* PB3: amplitudu artır */
		amp_up_flag = true;
		break;
	case GPIO_PIN_4:    /* PB4: amplitudu azalt */
		amp_down_flag = true;
		break;
	default:
		break;
	}
}
/* USER CODE END 4 */

/**
 * @brief  This function is executed in case of error occurrence.
 * @retval None
 */
void Error_Handler(void) {
	/* USER CODE BEGIN Error_Handler_Debug */
	/* User can add his own implementation to report the HAL error return state */
	__disable_irq();
	while (1) {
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
