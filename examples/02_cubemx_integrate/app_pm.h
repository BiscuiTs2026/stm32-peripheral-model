#ifndef APP_PM_H
#define APP_PM_H

#include <stdint.h>
#include "pm_err.h"

pm_err_t app_pm_init(uint8_t hw_id, uint32_t baud);
void app_pm_step(void);

#endif /* APP_PM_H */
