/* SPDX-License-Identifier: GPL-3.0-only
 * pocket-inputd — derived in part from MustardOS frontend (GPL-3.0); see NOTICE. */
#pragma once

#include <stdint.h>

#define SUNXI_GPIO_INPUT  0u
#define SUNXI_GPIO_OUTPUT 1u

int  sunxi_gpio_init(void);
void sunxi_gpio_close(void);
int  sunxi_gpio_set_cfg(uint32_t pin, uint32_t mode);
int  sunxi_gpio_read(uint32_t pin);
