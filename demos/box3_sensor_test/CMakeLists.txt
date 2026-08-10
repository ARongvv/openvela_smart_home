if(CONFIG_BOX3_SENSOR_TEST)
  nuttx_add_application(
    NAME box3_sensor_test
    SRCS src/box3_sensor_test_main.c
    STACKSIZE ${CONFIG_BOX3_SENSOR_TEST_STACKSIZE}
    PRIORITY ${CONFIG_BOX3_SENSOR_TEST_PRIORITY}
  )
endif()
