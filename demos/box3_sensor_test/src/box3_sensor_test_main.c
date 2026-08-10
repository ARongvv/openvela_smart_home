/****************************************************************************
 * demos/box3_sensor_test/src/box3_sensor_test_main.c
 *
 * SPDX-License-Identifier: Apache-2.0
 ****************************************************************************/

/****************************************************************************
 * Included Files
 ****************************************************************************/

#include <nuttx/config.h>

#include <arch/board/board.h>

#include <stdbool.h>
#include <stdint.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <nuttx/sensors/ioctl.h>

/****************************************************************************
 * Pre-processor Definitions
 ****************************************************************************/

#define BOX3_SENSOR_TEST_DEVPATH "/dev/aht0"
#define BOX3_SENSOR_TEST_INTERVAL_SEC 2

/****************************************************************************
 * Private Functions
 ****************************************************************************/

static void print_usage(FAR const char *program)
{
  printf("Usage: %s [--once]\n", program);
}

static void print_measurement(FAR const struct box3_aht30_data_s *data)
{
  int temperature = data->temperature;
  int humidity = data->humidity;
  int temperature_abs = temperature < 0 ? -temperature : temperature;

  printf("[box3_sensor_test] temperature=%s%d.%03d C humidity=%d.%03d %%RH\n",
         temperature < 0 ? "-" : "", temperature_abs / 1000,
         temperature_abs % 1000, humidity / 1000, humidity % 1000);
}

int main(int argc, FAR char *argv[])
{
  struct box3_aht30_data_s data;
  bool once = false;
  int fd;
  int ret;

  if (argc == 2 && strcmp(argv[1], "--once") == 0)
    {
      once = true;
    }
  else if (argc != 1)
    {
      print_usage(argv[0]);
      return EXIT_FAILURE;
    }

  printf("[box3_sensor_test] opening %s\n", BOX3_SENSOR_TEST_DEVPATH);
  fd = open(BOX3_SENSOR_TEST_DEVPATH, O_RDONLY);
  if (fd < 0)
    {
      printf("[box3_sensor_test] open %s failed: %d (%s)\n",
             BOX3_SENSOR_TEST_DEVPATH, errno, strerror(errno));
      return EXIT_FAILURE;
    }

  do
    {
      ret = ioctl(fd, SNIOC_READ_CONVERT_DATA,
                  (unsigned long)(uintptr_t)&data);
      if (ret < 0)
        {
          printf("[box3_sensor_test] read failed: %d (%s)\n", errno,
                 strerror(errno));
        }
      else
        {
          print_measurement(&data);
        }

      if (!once)
        {
          sleep(BOX3_SENSOR_TEST_INTERVAL_SEC);
        }
    }
  while (!once);

  close(fd);
  return ret < 0 ? EXIT_FAILURE : EXIT_SUCCESS;
}
