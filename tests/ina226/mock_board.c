/* SYNTHETIC only: execute the real entry, replace GPIO, LCD, clock and I2C. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint32_t Pin, Mode, Pull, Speed, Alternate; } GPIO_InitTypeDef;
typedef struct { unsigned ClockSpeed, DutyCycle, AddressingMode, DualAddressMode,
                          GeneralCallMode, NoStretchMode; } I2C_InitTypeDef;
typedef struct { unsigned Instance; I2C_InitTypeDef Init; } I2C_HandleTypeDef;
typedef struct { unsigned IDR; } Port;
typedef enum { HAL_OK, HAL_BUSY, HAL_ERROR, HAL_TIMEOUT } HAL_StatusTypeDef;
enum { GPIO_PIN_4 = 16, GPIO_PIN_6 = 64, GPIO_PIN_7 = 128,
       GPIO_PIN_8 = 256, GPIO_PIN_9 = 512, GPIO_PIN_SET = 1,
       GPIO_MODE_INPUT = 0, GPIO_MODE_AF_OD = 4, GPIO_NOPULL = 0, GPIO_PULLUP = 1,
       GPIO_SPEED_FREQ_HIGH = 2, GPIO_AF4_I2C1 = 4, I2C1 = 1, I2C_DUTYCYCLE_2 = 2,
       I2C_ADDRESSINGMODE_7BIT = 7, I2C_DUALADDRESS_DISABLE = 0,
       I2C_GENERALCALL_DISABLE = 0, I2C_NOSTRETCH_DISABLE = 0, I2C_MEMADD_SIZE_8BIT = 1,
       HAL_I2C_ERROR_AF = 4, HAL_I2C_ERROR_TIMEOUT = 32, WHITE = 65535, BLACK = 0, RED = 1, BLUE = 2 };
static Port portb, porte;
static const unsigned selected = INA_USE_PB67 ? 192U : 768U;
static const unsigned ignored = INA_USE_PB67 ? 768U : 192U;
static const unsigned selected_scl = INA_USE_PB67 ? 64U : 256U;
static unsigned tick, active, releases, reads, clocks, initializations, key_count, scenario;
static unsigned drawing, key_phase, id_done;
static struct { unsigned width, height; } lcddev;
static char screen[8][37];

#define GPIOB (&portb)
#define GPIOE (&porte)
#define __HAL_RCC_GPIOB_CLK_ENABLE() ((void)0)
#define __HAL_RCC_GPIOE_CLK_ENABLE() ((void)0)
#define __HAL_RCC_I2C1_CLK_ENABLE() (++clocks)
#define __HAL_RCC_I2C1_FORCE_RESET() assert(clocks)
#define __HAL_RCC_I2C1_RELEASE_RESET() assert(clocks)
#define __HAL_RCC_I2C1_CLK_DISABLE() (clocks = 0)
#define HAL_Init() ((void)0)
#define sys_stm32_clock_init(n,m,p,q) assert(n==336 && m==8 && p==2 && q==7)
#define delay_init(n) assert(n==168)
#define usart_init(n) assert(n==115200)
#define lcd_init() ((void)0)
#define lcd_display_dir(n) assert(n==1)
#define lcd_clear(c) assert(c==WHITE)
#define HAL_GetTick() tick
#define delay_ms(n) (tick += (n))

static void HAL_GPIO_Init(Port *p, GPIO_InitTypeDef *g)
{
    if (p == GPIOE) {
        assert(g->Pin == 16 && g->Mode == GPIO_MODE_INPUT && g->Pull == GPIO_PULLUP);
    } else {
        assert(p == GPIOB && g->Pin == selected && g->Pull == GPIO_NOPULL);
        if (g->Mode == GPIO_MODE_INPUT) { active = 0; ++releases; }
        else {
            assert(g->Mode == GPIO_MODE_AF_OD && g->Alternate == GPIO_AF4_I2C1);
            assert(key_phase == 70 && !active && clocks && (portb.IDR & selected) == selected);
            active = 1;
        }
    }
}
static unsigned HAL_GPIO_ReadPin(Port *p, unsigned pin)
{
    assert(p == GPIOE && pin == GPIO_PIN_4 && !active);
    assert(++key_count < 250);
    if (scenario == 10 || id_done) {
        /* A held-at-boot KEY0 does not arm; a subsequent stable release
         * alone also cannot re-arm after a completed ID sequence. */
        assert(!clocks && reads == (id_done ? 4U : 0U) && releases == (id_done ? 2U : 1U));
        if (key_count == 150) {
            fprintf(stderr, "SYNTHETIC inactive reads=%u releases=%u\n", reads, releases);
            exit(0);
        }
        return id_done;
    }
    /* Stuck low 30 polls, release 4 polls; bounce low 10, high 1;
     * 21 low polls, finally release for 4 more. */
    ++key_phase;
    return (key_phase > 30 && key_phase <= 34) || key_phase == 45 || key_phase > 66;
}
static HAL_StatusTypeDef HAL_I2C_Init(I2C_HandleTypeDef *h)
{
    assert(active && h->Instance == I2C1 && h->Init.ClockSpeed == 84000 &&
           h->Init.AddressingMode == I2C_ADDRESSINGMODE_7BIT);
    ++initializations;
    return scenario == 2 ? HAL_ERROR : HAL_OK;
}
static unsigned HAL_I2C_GetError(I2C_HandleTypeDef *h)
{
    assert(h->Instance == I2C1);
    return scenario == 3 ? HAL_I2C_ERROR_AF : (scenario == 6 ? HAL_I2C_ERROR_TIMEOUT : 0);
}
static HAL_StatusTypeDef HAL_I2C_Mem_Read(I2C_HandleTypeDef *h, uint16_t address,
    uint16_t reg, unsigned address_size, uint8_t *b, unsigned length, unsigned timeout)
{
    static const uint8_t order[] = {0xfe,0xff,0,5,6,1,2,6};
    static const uint16_t words[] = {0x5449,0x2261,0x4127,0,8,0xff38,2641,0};
    assert(h->Instance == I2C1 && active && initializations && clocks);
    assert(address == INA_ADDRESS * 2 && length == 2 && timeout == 10);
    assert(address_size == I2C_MEMADD_SIZE_8BIT && reg == order[reads % 8]);
    ++reads;
    if (scenario == 4) return HAL_BUSY;
    if (scenario == 5 || reads > 8) return HAL_TIMEOUT;
    if (scenario >= 3 && scenario <= 7) return HAL_ERROR;
    uint16_t v = words[(reads-1)%8];
    if (scenario == 8 && reg == 0xff) v = 0x1234;
    b[0] = (uint8_t)(v >> 8);
    b[1] = (uint8_t)v;
    return HAL_OK;
}
static void lcd_show_string(unsigned x, unsigned y, unsigned w, unsigned h, unsigned size,
                            char *s, unsigned color)
{
    assert(x + w <= lcddev.width && y + h <= lcddev.height && size == 16);
    unsigned ix = (y-8)/24;
    assert(ix <= 7 && strlen(s) == 36 && color <= BLUE);
    memcpy(screen[ix], s, 37);
    if (ix != 7) return;
    ++drawing;
    if (drawing == 1) {
        assert(!reads && !clocks && !active && !key_count && releases == 1);
        assert(strstr(screen[1],"LOCKED"));
        assert(strstr(screen[0], INA_USE_PB67 ? "PB6:SCL PB7:SDA" : "PB8:SCL PB9:SDA"));
        return;
    }
    if (scenario == 0 && !INA_ID_ONLY_BUILD && drawing == 2) {
        assert(reads == 8 && active && strstr(screen[2],"3301.25 mV"));
        assert(strstr(screen[3],"-500.0 uV"));
        if (INA_NOMINAL_R100) assert(strstr(screen[4],"-5000 uA"));
        else assert(strstr(screen[4],"--"));
        return;
    }
    assert(!active && !clocks && releases == 2);
    if (scenario == 0 && INA_ID_ONLY_BUILD) {
        assert(reads == 4 && strstr(screen[1],"ID_OK") && strstr(screen[2],"2261"));
        id_done = 1;
        return;
    } else {
        assert(strstr(screen[2],"--") && strstr(screen[3],"--"));
        assert(strstr(screen[4],"--") && strstr(screen[5],"--"));
    }
    if (scenario == 1 || scenario == 2 || scenario == 9) assert(!reads);
    if (scenario == 1 || scenario == 9) assert(!initializations);
    if (scenario == 8) assert(reads == 2);
    if (scenario == 0 && !INA_ID_ONLY_BUILD) {
        assert(reads == 9 && drawing == 3);
    }
    fprintf(stderr, "SYNTHETIC reads=%u releases=%u\n", reads, releases);
    exit(0);
}

#define main ina_main
#include "ina_main.c"
#undef main

int main(int argc, char **argv)
{
    assert(argc == 4);
    lcddev.width = (unsigned)atoi(argv[1]);
    lcddev.height = (unsigned)atoi(argv[2]);
    scenario = (unsigned)atoi(argv[3]);
    /* A low on either selected wire must fail even if both unselected
     * wires are high; conversely, ignore both unselected wires being low. */
    portb.IDR = scenario == 1 ? (ignored | selected_scl) :
                scenario == 9 ? (ignored | (selected ^ selected_scl)) : selected;
    return ina_main();
}
