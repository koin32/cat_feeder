/**
 * @file pump_control.h
 * @brief Pump control for food dispensing
 *
 * Controls pump via GPIO.
 * Pump is connected to GPIO12 (D6 on NodeMCU).
 */

#ifndef PUMP_CONTROL_H
#define PUMP_CONTROL_H

#include <stdbool.h>

/** Pump GPIO pin (D6 on NodeMCU) */
#define PUMP_GPIO_NUM 12

/**
 * @brief Initialize pump
 *
 * Configures GPIO as output and turns off pump.
 */
void pump_init(void);

/**
 * @brief Set pump state
 * @param on true - turn pump on, false - turn off
 */
void pump_set_state(bool on);

/**
 * @brief Get current pump state
 * @return true if pump is on, false if off
 */
bool pump_get_state(void);

/**
 * @brief Toggle pump state
 */
void pump_toggle(void);

#endif
