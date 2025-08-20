// MyCustomLib.h
#ifndef GAS_SENSOR
#define GAS_SENSOR
#include <Arduino.h>
#define MQ135PIN 32       // MQ-135 - CO2
#define MQ2PIN 34         // MQ2 - CH4

// Thông số cho MQ-2 (CH4)
#define RL_VALUE_MQ2 5.0   // Điện trở tải RL (kOhm)
#define RO_CLEAN_AIR_MQ2 9.83  // Rs/R0 trong không khí sạch (từ datasheet MQ-2)

#define RL_VALUE_MQ135 5   // Điện trở tải RL (kOhm) - Thật ra là 20k
#define RO_CLEAN_AIR_MQ135 3.7  // Rs/R0 trong không khí sạch (từ datasheet MQ-135)



float calculate_resistance(int adc_value, float RL);
float SensorCalibration(int pin, float RL, float RO_CLEAN_AIR);
int gas_plot_log_scale(float rs_ro_ratio, float *curve);
String readMQ2();
String readMQ135();


#endif