/****************************************************************************
 * board/esp32s3-box-3/src/esp32s3_box3_sensor.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

/****************************************************************************
 * Included Files
 ****************************************************************************/

#include <nuttx/config.h>

#include <errno.h>
#include <syslog.h>

#include <nuttx/i2c/i2c_master.h>

#include "esp32s3_i2c.h"
#include "esp32s3-box-3.h"
#include "esp32s3_box3_aht30.h"

/****************************************************************************
 * Public Functions
 ****************************************************************************/

/****************************************************************************
 * Name: board_box3_sensor_initialize
 *
 * Description:
 *   Register the SENSOR-01 AHT30 temperature/humidity sensor.  When the
 *   generic I2C character driver is enabled, also expose I2C1 for board
 *   diagnostics.
 *
 ****************************************************************************/

int board_box3_sensor_initialize(void)
{
  FAR struct i2c_master_s *i2c;
  int ret;

  i2c = esp32s3_i2cbus_initialize(BOX3_SENSOR_I2C_PORT);
  if (i2c == NULL)
    {
      syslog(LOG_ERR, "ERROR: Failed to initialize SENSOR-01 I2C%d\n",
             BOX3_SENSOR_I2C_PORT);
      return -ENODEV;
    }

#ifdef CONFIG_I2C_DRIVER
  ret = i2c_register(i2c, BOX3_SENSOR_I2C_PORT);
  if (ret < 0)
    {
      syslog(LOG_ERR, "ERROR: Failed to register /dev/i2c%d: %d\n",
             BOX3_SENSOR_I2C_PORT, ret);
      esp32s3_i2cbus_uninitialize(i2c);
      return ret;
    }
#endif

  ret = box3_aht30_register(BOX3_SENSOR_DEVPATH, i2c,
                             BOX3_SENSOR_AHT30_ADDR);
  if (ret < 0)
    {
      syslog(LOG_ERR, "ERROR: Failed to register %s: %d\n",
             BOX3_SENSOR_DEVPATH, ret);
      return ret;
    }

  syslog(LOG_INFO, "BOX-3 SENSOR-01: %s, AHT30 at 0x%02x on I2C%d\n",
         BOX3_SENSOR_DEVPATH, BOX3_SENSOR_AHT30_ADDR,
         BOX3_SENSOR_I2C_PORT);
  return OK;
}
