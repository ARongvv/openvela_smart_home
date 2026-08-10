/****************************************************************************
 * board/esp32s3-box-3/src/esp32s3_box3_aht30.c
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * AHT30 protocol driver used only by the ESP32-S3-BOX-3 SENSOR-01 board
 * configuration.  It intentionally does not depend on the NuttX AHT10
 * driver because the SENSOR-01 dock carries an AHT30.
 ****************************************************************************/

/****************************************************************************
 * Included Files
 ****************************************************************************/

#include <nuttx/config.h>

#include <errno.h>
#include <stdio.h>

#include <arch/board/board.h>
#include <nuttx/fs/fs.h>
#include <nuttx/i2c/i2c_master.h>
#include <nuttx/kmalloc.h>
#include <nuttx/mutex.h>
#include <nuttx/sensors/ioctl.h>
#include <nuttx/signal.h>

#include "esp32s3_box3_aht30.h"

/****************************************************************************
 * Pre-processor Definitions
 ****************************************************************************/

#define BOX3_AHT30_I2C_FREQUENCY      100000

#define BOX3_AHT30_SOFT_RESET         0xba
#define BOX3_AHT30_CALIBRATE          0xbe
#define BOX3_AHT30_MEASURE            0xac

#define BOX3_AHT30_STATUS_CALIBRATED  0x08
#define BOX3_AHT30_STATUS_BUSY        0x80

#define BOX3_AHT30_MEASURE_WAIT_US    80000
#define BOX3_AHT30_POLL_WAIT_US       10000
#define BOX3_AHT30_POLL_COUNT         5

/****************************************************************************
 * Private Types
 ****************************************************************************/

struct box3_aht30_dev_s
{
  FAR struct i2c_master_s *i2c;
  uint8_t addr;
  mutex_t lock;
};

/****************************************************************************
 * Private Function Prototypes
 ****************************************************************************/

static ssize_t box3_aht30_read(FAR struct file *filep, FAR char *buffer,
                               size_t buflen);
static int box3_aht30_ioctl(FAR struct file *filep, int cmd,
                            unsigned long arg);

/****************************************************************************
 * Private Data
 ****************************************************************************/

static const struct file_operations g_box3_aht30_fops =
{
  NULL,                 /* open */
  NULL,                 /* close */
  box3_aht30_read,      /* read */
  NULL,                 /* write */
  NULL,                 /* seek */
  box3_aht30_ioctl,     /* ioctl */
  NULL,                 /* mmap */
  NULL,                 /* truncate */
  NULL,                 /* poll */
  NULL,                 /* readv */
  NULL                  /* writev */
};

/****************************************************************************
 * Private Functions
 ****************************************************************************/

static int box3_aht30_transfer(FAR struct box3_aht30_dev_s *priv,
                               uint16_t flags, FAR uint8_t *buffer,
                               size_t length)
{
  struct i2c_msg_s msg;
  int ret;

  msg.frequency = BOX3_AHT30_I2C_FREQUENCY;
  msg.addr = priv->addr;
  msg.flags = flags;
  msg.buffer = buffer;
  msg.length = length;

  ret = I2C_TRANSFER(priv->i2c, &msg, 1);
  return ret < 0 ? ret : OK;
}

static int box3_aht30_write(FAR struct box3_aht30_dev_s *priv,
                            FAR uint8_t *buffer, size_t length)
{
  return box3_aht30_transfer(priv, 0, buffer, length);
}

static int box3_aht30_readbytes(FAR struct box3_aht30_dev_s *priv,
                                FAR uint8_t *buffer, size_t length)
{
  return box3_aht30_transfer(priv, I2C_M_READ, buffer, length);
}

static int box3_aht30_initialize(FAR struct box3_aht30_dev_s *priv)
{
  uint8_t command[3];
  uint8_t status;
  int ret;

  command[0] = BOX3_AHT30_SOFT_RESET;
  ret = box3_aht30_write(priv, command, 1);
  if (ret < 0)
    {
      return ret;
    }

  nxsig_usleep(20000);

  ret = box3_aht30_readbytes(priv, &status, 1);
  if (ret < 0)
    {
      return ret;
    }

  if ((status & BOX3_AHT30_STATUS_CALIBRATED) == 0)
    {
      command[0] = BOX3_AHT30_CALIBRATE;
      command[1] = 0x08;
      command[2] = 0x00;
      ret = box3_aht30_write(priv, command, sizeof(command));
      if (ret < 0)
        {
          return ret;
        }

      nxsig_usleep(10000);
      ret = box3_aht30_readbytes(priv, &status, 1);
      if (ret < 0)
        {
          return ret;
        }
    }

  return (status & BOX3_AHT30_STATUS_CALIBRATED) != 0 ? OK : -EIO;
}

static int box3_aht30_sample(FAR struct box3_aht30_dev_s *priv,
                             FAR struct box3_aht30_data_s *data)
{
  uint8_t command[3];
  uint8_t raw[6];
  uint32_t humidity;
  uint32_t temperature;
  int count;
  int ret;

  command[0] = BOX3_AHT30_MEASURE;
  command[1] = 0x33;
  command[2] = 0x00;

  ret = box3_aht30_write(priv, command, sizeof(command));
  if (ret < 0)
    {
      return ret;
    }

  nxsig_usleep(BOX3_AHT30_MEASURE_WAIT_US);

  for (count = 0; count < BOX3_AHT30_POLL_COUNT; count++)
    {
      ret = box3_aht30_readbytes(priv, raw, sizeof(raw));
      if (ret < 0)
        {
          return ret;
        }

      if ((raw[0] & BOX3_AHT30_STATUS_BUSY) == 0)
        {
          break;
        }

      nxsig_usleep(BOX3_AHT30_POLL_WAIT_US);
    }

  if (count == BOX3_AHT30_POLL_COUNT)
    {
      return -ETIMEDOUT;
    }

  humidity = ((uint32_t)raw[1] << 12) |
             ((uint32_t)raw[2] << 4) |
             ((uint32_t)raw[3] >> 4);
  temperature = ((uint32_t)(raw[3] & 0x0f) << 16) |
                ((uint32_t)raw[4] << 8) |
                raw[5];

  data->temperature = ((temperature * 3125) >> 14) - 50000;
  data->humidity = (humidity * 3125) >> 15;
  return OK;
}

static int box3_aht30_get(FAR struct box3_aht30_dev_s *priv,
                          FAR struct box3_aht30_data_s *data)
{
  int ret;

  ret = nxmutex_lock(&priv->lock);
  if (ret < 0)
    {
      return ret;
    }

  ret = box3_aht30_sample(priv, data);
  nxmutex_unlock(&priv->lock);
  return ret;
}

static ssize_t box3_aht30_read(FAR struct file *filep, FAR char *buffer,
                               size_t buflen)
{
  FAR struct box3_aht30_dev_s *priv = filep->f_inode->i_private;
  struct box3_aht30_data_s data;
  int length;
  int ret;

  if (buffer == NULL)
    {
      return -EINVAL;
    }

  if (buflen == 0)
    {
      return 0;
    }

  ret = box3_aht30_get(priv, &data);
  if (ret < 0)
    {
      return ret;
    }

  length = snprintf(buffer, buflen, "%d %d\n", data.temperature,
                    data.humidity);
  if (length < 0)
    {
      return -EIO;
    }

  return length < (int)buflen ? length : (ssize_t)(buflen - 1);
}

static int box3_aht30_ioctl(FAR struct file *filep, int cmd,
                            unsigned long arg)
{
  FAR struct box3_aht30_dev_s *priv = filep->f_inode->i_private;
  FAR struct box3_aht30_data_s *data;
  int ret;

  switch (cmd)
    {
      case SNIOC_RESET:
        ret = nxmutex_lock(&priv->lock);
        if (ret < 0)
          {
            return ret;
          }

        ret = box3_aht30_initialize(priv);
        nxmutex_unlock(&priv->lock);
        return ret;

      case SNIOC_READ_CONVERT_DATA:
        data = (FAR struct box3_aht30_data_s *)(uintptr_t)arg;
        if (data == NULL)
          {
            return -EINVAL;
          }

        return box3_aht30_get(priv, data);

      default:
        return -ENOTTY;
    }
}

/****************************************************************************
 * Public Functions
 ****************************************************************************/

int box3_aht30_register(FAR const char *devpath,
                         FAR struct i2c_master_s *i2c, uint8_t addr)
{
  FAR struct box3_aht30_dev_s *priv;
  int ret;

  if (devpath == NULL || i2c == NULL)
    {
      return -EINVAL;
    }

  priv = kmm_zalloc(sizeof(*priv));
  if (priv == NULL)
    {
      return -ENOMEM;
    }

  priv->i2c = i2c;
  priv->addr = addr;
  nxmutex_init(&priv->lock);

  nxsig_usleep(40000);
  ret = box3_aht30_initialize(priv);
  if (ret < 0)
    {
      nxmutex_destroy(&priv->lock);
      kmm_free(priv);
      return ret;
    }

  ret = register_driver(devpath, &g_box3_aht30_fops, 0444, priv);
  if (ret < 0)
    {
      nxmutex_destroy(&priv->lock);
      kmm_free(priv);
    }

  return ret;
}
