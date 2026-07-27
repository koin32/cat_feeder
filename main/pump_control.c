/**
 * @file pump_control.c
 * @brief Pump control implementation
 *
 * Simple GPIO-based pump control.
 * High GPIO level - pump on,
 * low GPIO level - pump off.
 */

#include "pump_control.h"
#include "driver/gpio.h"
#include "esp_log.h"

static const char *TAG = "pump";

/** Current pump state */
static bool pump_state = false;

void pump_init(void)
{
    /* Configure GPIO as output */
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << PUMP_GPIO_NUM),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io_conf);

    /* Initial state - off */
    gpio_set_level(PUMP_GPIO_NUM, 0);
    pump_state = false;
    ESP_LOGI(TAG, "Pump GPIO%d initialized", PUMP_GPIO_NUM);
}

void pump_set_state(bool on)
{
    /* Set GPIO level: 1 - on, 0 - off */
    gpio_set_level(PUMP_GPIO_NUM, on ? 1 : 0);
    pump_state = on;
    ESP_LOGI(TAG, "Pump %s", on ? "ON" : "OFF");
}

bool pump_get_state(void)
{
    return pump_state;
}

void pump_toggle(void)
{
    pump_set_state(!pump_state);
}
