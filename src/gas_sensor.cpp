#include <gas_sensor.h>
#include <Arduino.h>

// MQ_curve = {starting x, starting y, slope}
// slope = (Y2 - Y1)/(X2 - X1)

// (X1, Y1) = (log 200, log 2) = (2.3, 0.3); (X2, Y2) = (log 10000, log 0.4) = (4, -0.4); 
float MQ2_curve[3] = {2.3, 0.30, -0.41};  // Đường cong cho CH4: log(200ppm)=2.3, log(1.6)=0.30; log(10000ppm)=4, log(0.26)=-0.59;


// (X1, Y1) = (log 10, log 2.3) = (1, 0.36); (X2, Y2) = (log 200, log 0.8) = (2.3, -0.09); 
//float MQ135_curve[3] = {1.0, 0.36, -0.35};  // Đường cong cho CO2 - Giá trị gốc
float MQ135_curve[3] = {2.0, 0.46, -0.37};  // Đường cong cho CO2 - Hiệu chỉnh

// Biến lưu trữ R0 sau khi hiệu chỉnh
float Ro_MQ2 = 0.0;
float Ro_MQ135 = 0.0;

// Hàm tính Rs từ giá trị ADC, có tính đến mạch cầu R
float calculate_resistance(int adc_value, float RL) {
    float voltage = (adc_value / 4095.0) * 3.3;  // ESP32 ADC 12-bit, 3.3V
    if (voltage == 0) return -1;  // Tránh chia cho 0
    float Rs = RL * (5 / voltage - 1);
    return Rs;
  }
  
  // Hàm hiệu chỉnh cảm biến MQ trong không khí sạch
  float SensorCalibration(int pin, float RL, float RO_CLEAN_AIR) {
    float val = 0.0;
    for (int i = 0; i < 50; i++) {  // Lấy trung bình 50 mẫu
      int adc = analogRead(pin);
      val += calculate_resistance(adc, RL);
      delay(100);
    }
    val /= 50.0;
    val /= RO_CLEAN_AIR;  // R0 = Rs / (Rs/R0 trong không khí sạch)
    return val;
  }
  
  // Hàm tính ppm từ Rs/R0 dựa trên đường cong logarit
  int gas_plot_log_scale(float rs_ro_ratio, float *curve) {
    // Công thức: log(ppm) = (log(Rs/R0) - b) / m + log(ppm0)
    // Với curve = {log(ppm0), b, m}
    return pow(10, (((log(rs_ro_ratio) - curve[1]) / curve[2]) + curve[0]));
  }
  
  // Hàm đọc cảm biến MQ-2 (CH4)
  String readMQ2() {
    if (Ro_MQ2 == 0.0) return "--";  // Chưa hiệu chỉnh
    int adc = analogRead(MQ2PIN);
    float Rs = calculate_resistance(adc, RL_VALUE_MQ2);
    if (Rs < 0) return "Error";
    float ratio = Rs / Ro_MQ2;
    int ppm = gas_plot_log_scale(ratio, MQ2_curve);
    return String(ppm);
  }
  
  // Hàm đọc cảm biến MQ-135 (CO2)
  String readMQ135() {
    if (Ro_MQ135 == 0.0) return "--";  // Chưa hiệu chỉnh
    int adc = analogRead(MQ135PIN);
    Serial.print("MQ135 ADC: "); Serial.println(adc); // In giá trị ADC
    float Rs = calculate_resistance(adc, RL_VALUE_MQ135);
    if (Rs < 0) return "Error";
    float ratio = Rs / Ro_MQ135;
    int ppm = gas_plot_log_scale(ratio, MQ135_curve);
    Serial.print("CO2: "); Serial.println(ppm); // In giá trị ADC
    return String(ppm);
  }