/****************************************************************************
 * board/esp32s3-box-3/src/esp32s3_box3_aht30.h
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

#ifndef __BOARD_ESP32S3_BOX3_SRC_ESP32S3_BOX3_AHT30_H
#define __BOARD_ESP32S3_BOX3_SRC_ESP32S3_BOX3_AHT30_H

/****************************************************************************
 * Included Files
 ****************************************************************************/

#include <nuttx/compiler.h>

#include <stdint.h>

struct i2c_master_s;

/****************************************************************************
 * Public Function Prototypes
 ****************************************************************************/

int box3_aht30_register(FAR const char *devpath,
                         FAR struct i2c_master_s *i2c, uint8_t addr);

#endif /* __BOARD_ESP32S3_BOX3_SRC_ESP32S3_BOX3_AHT30_H */
