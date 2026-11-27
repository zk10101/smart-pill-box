#include "stm32f10x.h"
#include <stdint.h>
#include <string.h>

#define MIN_HZ       50U
#define MAX_HZ       2000U
#define MAX_PULSES   12000U
#define LINE_SIZE    40U

static volatile uint32_t target_pulses;
static volatile uint32_t sent_pulses;
static volatile uint8_t motor_busy;
static volatile uint8_t step_high;
static volatile uint8_t move_done;
static uint32_t timer_tick_hz;
static uint16_t pulse_hz = 100U;
static uint8_t dir_level;
static uint8_t en_level;
static uint8_t en_set;
static char line[LINE_SIZE];
static uint8_t line_length;

static void print_text(const char *text)
{
    while (*text != '\0') {
        while (USART_GetFlagStatus(USART2, USART_FLAG_TXE) == RESET) { }
        USART_SendData(USART2, (uint8_t)*text++);
    }
}

static void print_number(uint32_t value)
{
    char digits[11];
    uint8_t count = 0;
    do {
        digits[count++] = (char)('0' + value % 10U);
        value /= 10U;
    } while (value != 0U);
    while (count != 0U) {
        char out[2];
        out[0] = digits[--count];
        out[1] = '\0';
        print_text(out);
    }
}

static uint8_t parse_number(const char *text, uint32_t *value)
{
    uint32_t result = 0U;
    if (*text == '\0') return 0U;
    while (*text >= '0' && *text <= '9') {
        uint32_t digit = (uint32_t)(*text++ - '0');
        if (result > (0xFFFFFFFFUL - digit) / 10UL) return 0U;
        result = result * 10UL + digit;
    }
    if (*text != '\0') return 0U;
    *value = result;
    return 1U;
}

static void release_enable(void)
{
    GPIO_InitTypeDef gpio;
    gpio.GPIO_Pin = GPIO_Pin_12;
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(GPIOC, &gpio);
    en_set = 0U;
}

static void set_enable_level(uint8_t level)
{
    GPIO_InitTypeDef gpio;
    if (level != 0U) GPIO_SetBits(GPIOC, GPIO_Pin_12);
    else GPIO_ResetBits(GPIOC, GPIO_Pin_12);
    gpio.GPIO_Pin = GPIO_Pin_12;
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_Init(GPIOC, &gpio);
    en_level = level;
    en_set = 1U;
}

static void stop_pulses(void)
{
    motor_busy = 0U;
    TIM_Cmd(TIM4, DISABLE);
    GPIO_ResetBits(GPIOB, GPIO_Pin_8);
    step_high = 0U;
    move_done = 0U;
}

void TIM4_IRQHandler(void)
{
    if (TIM_GetITStatus(TIM4, TIM_IT_Update) == RESET) return;
    TIM_ClearITPendingBit(TIM4, TIM_IT_Update);

    if (!motor_busy) return;
    if (step_high) {
        GPIO_ResetBits(GPIOB, GPIO_Pin_8);
        step_high = 0U;
        if (sent_pulses >= target_pulses) {
            TIM_Cmd(TIM4, DISABLE);
            motor_busy = 0U;
            move_done = 1U;
        }
    } else {
        GPIO_SetBits(GPIOB, GPIO_Pin_8);
        step_high = 1U;
        sent_pulses++;
    }
}

static void set_speed(uint16_t hz)
{
    uint32_t ticks = timer_tick_hz / ((uint32_t)hz * 2UL);
    TIM_SetAutoreload(TIM4, (uint16_t)(ticks - 1U));
    pulse_hz = hz;
}

static void start_pulses(uint32_t pulses)
{
    TIM_Cmd(TIM4, DISABLE);
    GPIO_ResetBits(GPIOB, GPIO_Pin_8);
    target_pulses = pulses;
    sent_pulses = 0U;
    step_high = 0U;
    move_done = 0U;
    TIM_SetCounter(TIM4, 0U);
    TIM_ClearITPendingBit(TIM4, TIM_IT_Update);
    motor_busy = 1U;
    TIM_Cmd(TIM4, ENABLE);
}

static void status(void)
{
    print_text("5V=");
    print_number(GPIO_ReadInputDataBit(GPIOC, GPIO_Pin_9) ? 1U : 0U);
    print_text(" BUSY=");
    print_number(motor_busy);
    print_text(" DONE=");
    print_number(sent_pulses);
    print_text(" HZ=");
    print_number(pulse_hz);
    print_text(" DIR=");
    print_number(dir_level);
    print_text(" EN=");
    if (en_set) print_number(en_level);
    else print_text("UNSET");
    print_text("\r\n");
}

static void command(char *input)
{
    uint32_t value;
    if (strcmp(input, "HELP") == 0) {
        print_text("STATUS | SPEED 50..2000 | DIR 0/1 | EN 0/1 | RELEASE | PULSE 1..12000 | STOP\r\n");
    } else if (strcmp(input, "STATUS") == 0) {
        status();
    } else if (strcmp(input, "STOP") == 0) {
        stop_pulses();
        release_enable();
        print_text("STOPPED; EN RELEASED\r\n");
    } else if (strcmp(input, "RELEASE") == 0) {
        if (motor_busy) print_text("BUSY\r\n");
        else { release_enable(); print_text("EN RELEASED\r\n"); }
    } else if (strncmp(input, "SPEED ", 6U) == 0 &&
               parse_number(input + 6, &value) && value >= MIN_HZ && value <= MAX_HZ) {
        if (motor_busy) print_text("BUSY\r\n");
        else { set_speed((uint16_t)value); print_text("SPEED OK\r\n"); }
    } else if (strncmp(input, "DIR ", 4U) == 0 &&
               parse_number(input + 4, &value) && value <= 1U) {
        if (motor_busy) print_text("BUSY\r\n");
        else {
            dir_level = (uint8_t)value;
            if (dir_level) GPIO_SetBits(GPIOB, GPIO_Pin_9);
            else GPIO_ResetBits(GPIOB, GPIO_Pin_9);
            print_text("DIR OK\r\n");
        }
    } else if (strncmp(input, "EN ", 3U) == 0 &&
               parse_number(input + 3, &value) && value <= 1U) {
        if (motor_busy) print_text("BUSY\r\n");
        else { set_enable_level((uint8_t)value); print_text("EN LEVEL SET\r\n"); }
    } else if (strncmp(input, "PULSE ", 6U) == 0 &&
               parse_number(input + 6, &value) && value >= 1U && value <= MAX_PULSES) {
        if (motor_busy) print_text("BUSY\r\n");
        else if (!en_set) print_text("SET EN LEVEL FIRST\r\n");
        else if (GPIO_ReadInputDataBit(GPIOC, GPIO_Pin_9) == Bit_RESET)
            print_text("BOARD 5V OFF\r\n");
        else { start_pulses(value); print_text("PULSING\r\n"); }
    } else {
        print_text("INVALID; TYPE HELP\r\n");
    }
}

static void init_hardware(void)
{
    GPIO_InitTypeDef gpio;
    USART_InitTypeDef uart;
    TIM_TimeBaseInitTypeDef timer;
    RCC_ClocksTypeDef clocks;

    SystemCoreClockUpdate();
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB |
                           RCC_APB2Periph_GPIOC, ENABLE);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_USART2 | RCC_APB1Periph_TIM4, ENABLE);

    GPIO_ResetBits(GPIOB, GPIO_Pin_8 | GPIO_Pin_9);
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    gpio.GPIO_Pin = GPIO_Pin_8 | GPIO_Pin_9;
    GPIO_Init(GPIOB, &gpio);
    release_enable();

    gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    gpio.GPIO_Pin = GPIO_Pin_9;
    GPIO_Init(GPIOC, &gpio);

    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    gpio.GPIO_Mode = GPIO_Mode_AF_PP;
    gpio.GPIO_Pin = GPIO_Pin_2;
    GPIO_Init(GPIOA, &gpio);
    gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    gpio.GPIO_Pin = GPIO_Pin_3;
    GPIO_Init(GPIOA, &gpio);

    USART_StructInit(&uart);
    uart.USART_BaudRate = 115200U;
    uart.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;
    USART_Init(USART2, &uart);
    USART_Cmd(USART2, ENABLE);

    RCC_GetClocksFreq(&clocks);
    timer_tick_hz = clocks.PCLK1_Frequency;
    if ((RCC->CFGR & RCC_CFGR_PPRE1) != RCC_CFGR_PPRE1_DIV1) timer_tick_hz *= 2UL;
    TIM_TimeBaseStructInit(&timer);
    timer.TIM_Prescaler = (uint16_t)(timer_tick_hz / 1000000UL - 1UL);
    timer.TIM_Period = 5000U - 1U;
    TIM_TimeBaseInit(TIM4, &timer);
    timer_tick_hz = 1000000UL;
    TIM_ClearITPendingBit(TIM4, TIM_IT_Update);
    TIM_ITConfig(TIM4, TIM_IT_Update, ENABLE);
    NVIC_SetPriority(TIM4_IRQn, 1U);
    NVIC_EnableIRQ(TIM4_IRQn);
}

int main(void)
{
    init_hardware();
    print_text("X28S MOTOR TEST READY; TYPE HELP\r\n");
    while (1) {
        if (USART_GetFlagStatus(USART2, USART_FLAG_RXNE) != RESET) {
            char byte = (char)USART_ReceiveData(USART2);
            if (byte == '\r' || byte == '\n') {
                if (line_length != 0U) {
                    line[line_length] = '\0';
                    command(line);
                    line_length = 0U;
                }
            } else if (line_length < LINE_SIZE - 1U) {
                line[line_length++] = byte;
            } else {
                line_length = 0U;
                print_text("LINE TOO LONG\r\n");
            }
        }
        if (move_done) {
            move_done = 0U;
            print_text("DONE ");
            print_number(sent_pulses);
            print_text(" PULSES\r\n");
        }
    }
}
