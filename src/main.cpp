#include "WiFi.h"
#include "ESPAsyncWebServer.h"
#include <Adafruit_Sensor.h>
#include <DHT.h>
#include <math.h>
#include <gas_sensor.h>
#include <MS5611.h>


// Thông tin WiFi
const char* ssid = "HH 5";
const char* password = "toikocan";

// Chân GPIO điều khiển quạt
#define FAN_PIN 25  

// Cấu hình chân cảm biến
#define DHTPIN 15         // DHT - nhiệt độ, độ ẩm
#define LIGHTPIN 33       // TEMT6000 (cảm biến ánh sáng)

#define DHTTYPE DHT11 

// Cấu hình chân điều khiển BTS7960 cho xi lanh
#define RPWM_PIN 27       // Chân RPWM của BTS7960
#define LPWM_PIN 26       // Chân LPWM của BTS7960

DHT dht(DHTPIN, DHTTYPE);
AsyncWebServer server(80);

extern float MQ2_curve[3];
extern float MQ135_curve[3];
extern float Ro_MQ2;
extern float Ro_MQ135;

// Biến lưu trữ giá trị cảm biến
String temperature = "--";
String humidity = "--";
String gas = "--";
String light = "--";
String co2 = "--";
String ms5611Pressure = "--";

// Biến lưu trữ tổng và số lần đo cho mỗi cảm biến
float sumTemperature = 0, sumPressure = 0, sumHumidity = 0, sumGas = 0, sumLight = 0, sumCO2 = 0;
int measureCount = 0;

// Biến trạng thái hiển thị "measuring"
bool isManualMeasuringPhase = false; // true khi đang ở giai đoạn đo 10s



// Biến quản lý trạng thái đo
bool isContinuousMode = true;  // Mặc định là chế độ đo liên tục
bool isManualMeasuring = false;  // Trạng thái đang đo thủ công
unsigned long manualMeasureStartTime = 0;  // Thời điểm bắt đầu đo manual
unsigned long fanStartTime = 0;  // Thời điểm bật quạt trong chế độ manual
int fanDuration = 10;      // Thời gian bật quạt (giây)
int measureDuration = 10;  // Thời gian đo (giây)
bool cylinderExtended = false;  // Trạng thái xi lanh
bool fanControlledManually = false;  // Biến theo dõi quạt có đang được điều khiển thủ công

// Biến đếm phiên đo
int measurementCount = 0;

// Địa chỉ MS5611
MS5611 MS5611(0x77);
bool ms5611Available = false; // Biến kiểm tra MS5611 đã kết nối chưa

void setMeasuringPlaceholders() {
  temperature = "measuring";
  ms5611Pressure = "measuring";
  humidity = "measuring";
  gas = "measuring";
  light = "measuring";
  co2 = "measuring";
}

String readTemperature() {
  if (ms5611Available) {
    MS5611.read();
    float temp = MS5611.getTemperature();
    if (!isnan(temp)) {
      return String(temp, 2); // Độ phân giải 0.01°C
    } else {
      // Nếu đọc lỗi, thử lại với DHT11
      float t = dht.readTemperature();
      return isnan(t) ? "--" : String(t);
    }
  } else {
    float t = dht.readTemperature();
    return isnan(t) ? "--" : String(t);
  }
}

// Đọc áp suất
String readPressure() {
  if (ms5611Available) {
    MS5611.read();
    float pressure_mbar = MS5611.getPressure(); // Giá trị trả về là mbar (hPa)
    if (!isnan(pressure_mbar)) {
      float pressure_atm = pressure_mbar * 0.0009869233; // Đổi sang atm
      return String(pressure_atm, 5); // Độ phân giải đến 0.00001 atm
    } else {
      return "--";
    }
  } else {
    return "--";
  }
}


//  Đọc độ ẩm
String readDHTHumidity() {
  float h = dht.readHumidity();
  return isnan(h) ? "--" : String(h);
}

// Hàm đọc cảm biến ánh sáng
String readLight() {
  int adcValue = analogRead(LIGHTPIN);
  float Vout = adcValue * 3.3 / 4095.0; // ESP32 12-bit ADC, Vref = 3.3V
  float lux = Vout * 50.0; // Theo tài liệu Sparkfun
  return String(lux, 1); // Làm tròn 1 chữ số thập phân
}


// Hàm điều khiển quạt
void controlFan(bool state) {
  digitalWrite(FAN_PIN, state ? HIGH : LOW);
}

// Hàm cập nhật tất cả giá trị cảm biến
void updateAllSensors() {
  temperature = readTemperature();
  ms5611Pressure = readPressure();
  humidity = readDHTHumidity();
  gas = readMQ2();
  light = readLight();
  co2 = readMQ135();
  
  measurementCount++;
  Serial.print("Đo lần thứ "); 
  Serial.println(measurementCount);
}

// HTML template đã cập nhật với chế độ đo
const char index_html[] PROGMEM = R"rawliteral(
  <!DOCTYPE HTML><html>
  <head>
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <link rel="stylesheet" href="https://cdnjs.cloudflare.com/ajax/libs/font-awesome/6.0.0/css/all.min.css">
    <style>
      body {
        background-color: #f4f7f9;
        color: #333;
        font-family: 'Segoe UI', Tahoma, Geneva, Verdana, sans-serif;
        text-align: center;
        margin: 0;
        padding: 20px;
      }
      h2 {
        font-size: 2.8rem;
        color: #2c3e50;
        margin-bottom: 20px;
      }
      .sensor-grid {
        display: flex;
        flex-wrap: wrap;
        justify-content: center;
        gap: 20px;
      }
      .sensor-box {
        background-color: #fff;
        border-radius: 15px;
        box-shadow: 0 2px 5px rgba(0,0,0,0.2);
        padding: 20px;
        width: 220px;
      }
      .sensor-box p {
        font-size: 1.8rem;
        margin: 10px 0;
      }
      .units {
        font-size: 1.2rem;
      }
      .sensor-box i {
        margin-right: 10px;
      }
      .button-container {
        margin-top: 30px;
        display: flex;
        flex-wrap: wrap;
        justify-content: center;
        gap: 15px;
      }
      button {
        padding: 15px 25px;
        font-size: 1.4rem;
        border: none;
        border-radius: 8px;
        cursor: pointer;
        transition: background-color 0.3s, transform 0.2s;
      }
      button:hover {
        transform: scale(1.05);
      }
      .extend {
        background-color: #27ae60;
        color: white;
      }
      .retract {
        background-color: #c0392b;
        color: white;
      }
      .fan {
        background-color: #3498db;
        color: white;
      }
      .mode-button {
        background-color: #9b59b6;
        color: white;
      }
      .measure-button {
        background-color: #f39c12;
        color: white;
      }
      .mode-container {
        margin-top: 20px;
        padding: 10px;
        background-color: #fff;
        border-radius: 10px;
        box-shadow: 0 2px 5px rgba(0,0,0,0.1);
        max-width: 600px;
        margin-left: auto;
        margin-right: auto;
      }
      .status-text {
        font-size: 1.6rem;
        margin-top: 20px;
        color: #2980b9;
      }
      .countdown {
        font-size: 1.4rem;
        color: #e74c3c;
        font-weight: bold;
      }
      .active-mode {
        font-weight: bold;
        background-color: #8e44ad;
      }
      .disabled {
        opacity: 0.5;
        cursor: not-allowed;
      }
    </style>
  </head>
  <body>
    <h2>ESP32 ENVIRONMENT & ACTUATOR MONITOR</h2>
    <div class="sensor-grid">
      <div class="sensor-box">
        <p><i class="fas fa-thermometer-half" style="color:#059e8a;"></i>
           <span class="sensor-labels">Temperature</span><br>
           <span id="temperature">%TEMPERATURE%</span><sup class="units">&deg;C</sup>
        </p>
      </div>
      <div class="sensor-box">
        <p><i class="fas fa-tachometer-alt" style="color:#2980b9;"></i>
          <span class="sensor-labels">Pressure</span><br>
          <span id="pressure">%PRESSURE%</span><sup class="units">atm</sup>
        </p>
      </div>
      <div class="sensor-box">
        <p><i class="fas fa-tint" style="color:#00add6;"></i>
           <span class="sensor-labels">Humidity</span><br>
           <span id="humidity">%HUMIDITY%</span><sup class="units">&percnt;</sup>
        </p>
      </div>
      <div class="sensor-box gas-warning">
        <p><i class="fas fa-fire"></i>
           <span class="sensor-labels">Gas Level</span><br>
           <span id="gas">%GAS%</span><sup class="units">ppm</sup>
        </p>
      </div>
      <div class="sensor-box">
        <p><i class="fas fa-sun" style="color:#FFD700;"></i>
           <span class="sensor-labels">Light Intensity</span><br>
           <span id="light">%LIGHT%</span><sup class="units">lux</sup>
        </p>
      </div>
      <div class="sensor-box">
        <p><i class="fas fa-cloud" style="color:#2ecc71;"></i>
           <span class="sensor-labels">CO2 Level</span><br>
           <span id="co2">%CO2%</span><sup class="units">ppm</sup>
        </p>
      </div>
    </div>

    <div class="mode-container">
      <h3>Measurement Mode</h3>
      <div class="button-container">
        <button id="continuousBtn" class="mode-button" onclick="setMode('continuous')">Continuous Mode</button>
        <button id="manualBtn" class="mode-button" onclick="setMode('manual')">Manual Mode</button>
      </div>
      <p id="mode_status" class="status-text">Current Mode: Continuous</p>
      <p id="measure_status" class="status-text"></p>
      <p id="countdown" class="countdown"></p>
      <button id="measureBtn" class="measure-button" onclick="startManualMeasure()" style="display:none;">Start Measurement</button>
    </div>

    <div class="button-container">
      <button class="extend" onclick="sendCommand('/open')">Extend Cylinder</button>
      <button class="retract" onclick="sendCommand('/close')">Retract Cylinder</button>
      <button class="fan" onclick="toggleFan()">Toggle Fan</button>
    </div>
    <p id="cylinder_status" class="status-text"></p>
    <p id="fan_status" class="status-text"></p>

    <script>
      let currentMode = "continuous";
      let measuring = false;
      let measureInterval;
      let countdownInterval;
      
      function updateSensor(id, endpoint) {
        if (currentMode === "manual" && !measuring) {
          return; // KhÃ´ng cáº­p nháº­t trong cháº¿ Ä‘á»™ manual náº¿u khÃ´ng Ä‘ang Ä‘o
        }
        
        var xhttp = new XMLHttpRequest();
        xhttp.onreadystatechange = function() {
          if (this.readyState == 4 && this.status == 200) {
            document.getElementById(id).innerHTML = this.responseText;
          }
        };
        xhttp.open("GET", endpoint, true);
        xhttp.send();
      }
      
      function setMode(mode) {
        if (measuring) return; // KhÃ´ng thay Ä‘á»•i cháº¿ Ä‘á»™ khi Ä‘ang Ä‘o
        
        var xhttp = new XMLHttpRequest();
        xhttp.onreadystatechange = function() {
          if (this.readyState == 4 && this.status == 200) {
            currentMode = mode;
            document.getElementById("mode_status").innerHTML = "Current Mode: " + (mode === "continuous" ? "Continuous" : "Manual");
            
            // Highlight the active mode button
            document.getElementById("continuousBtn").classList.toggle("active-mode", mode === "continuous");
            document.getElementById("manualBtn").classList.toggle("active-mode", mode === "manual");
            
            // Show or hide measure button
            document.getElementById("measureBtn").style.display = mode === "manual" ? "block" : "none";
            
            // Clear status
            document.getElementById("measure_status").innerHTML = "";
            document.getElementById("countdown").innerHTML = "";
            
            if (mode === "continuous") {
              startContinuousUpdates();
            } else {
              stopContinuousUpdates();
            }
          }
        };
        xhttp.open("GET", "/setMode?mode=" + mode, true);
        xhttp.send();
      }
      
      function startContinuousUpdates() {
        // Start continuous updates if not already running
        if (!measureInterval) {
          measureInterval = setInterval(updateAllSensors, 1000);
        }
      }
      
      function stopContinuousUpdates() {
        // Stop continuous updates
        clearInterval(measureInterval);
        measureInterval = null;
      }
      
      function updateAllSensors() {
        updateSensor("temperature", "/temperature");
        updateSensor("pressure", "/pressure");
        updateSensor("humidity", "/humidity");
        updateSensor("gas", "/gas");
        updateSensor("light", "/light");
        updateSensor("co2", "/co2");
      }

      
      function startManualMeasure() {
        if (measuring) return;
        measuring = true;
        
        var xhttp = new XMLHttpRequest();
        xhttp.onreadystatechange = function() {
          if (this.readyState == 4 && this.status == 200) {
            document.getElementById("measure_status").innerHTML = "Starting fan...";
            document.getElementById("measureBtn").disabled = true;
            document.getElementById("measureBtn").classList.add("disabled");
            
            // Disable mode buttons during measurement
            document.getElementById("continuousBtn").disabled = true;
            document.getElementById("continuousBtn").classList.add("disabled");
            document.getElementById("manualBtn").disabled = true;
            document.getElementById("manualBtn").classList.add("disabled");
            
            startCountdown(10, "Fan running: ", function() {
              document.getElementById("measure_status").innerHTML = "Measuring...";
              startCountdown(10, "Measuring: ", function() {
                // Get final readings
                updateAllSensors();
                document.getElementById("measure_status").innerHTML = "Measurement complete!";
                document.getElementById("countdown").innerHTML = "";
                measuring = false;
                
                // Re-enable buttons
                document.getElementById("measureBtn").disabled = false;
                document.getElementById("measureBtn").classList.remove("disabled");
                document.getElementById("continuousBtn").disabled = false;
                document.getElementById("continuousBtn").classList.remove("disabled");
                document.getElementById("manualBtn").disabled = false;
                document.getElementById("manualBtn").classList.remove("disabled");
              });
            });
          }
        };
        xhttp.open("GET", "/startManualMeasure", true);
        xhttp.send();
      }
      
      function startCountdown(seconds, prefix, callback) {
        let remainingTime = seconds;
        
        clearInterval(countdownInterval);
        countdownInterval = setInterval(function() {
          document.getElementById("countdown").innerHTML = prefix + remainingTime + "s";
          remainingTime--;
          
          if (remainingTime < 0) {
            clearInterval(countdownInterval);
            if (callback) callback();
          }
        }, 1000);
      }
      
      function sendCommand(endpoint) {
        var xhttp = new XMLHttpRequest();
        xhttp.onreadystatechange = function() {
          if(this.readyState == 4 && this.status == 200) {
            document.getElementById("cylinder_status").innerHTML = this.responseText;
          }
        };
        xhttp.open("GET", endpoint, true);
        xhttp.send();
      }
      
      function toggleFan() {
        var xhttp = new XMLHttpRequest();
        xhttp.onreadystatechange = function() {
          if (this.readyState == 4 && this.status == 200) {
            document.getElementById("fan_status").innerHTML = this.responseText;
          }
        };
        xhttp.open("GET", "/toggleFan", true);
        xhttp.send();
      }
      
      // Initialize the interface
      window.onload = function() {
        document.getElementById("continuousBtn").classList.add("active-mode");
        startContinuousUpdates();
        
        // Fetch initial cylinder and fan status
        var xhttp = new XMLHttpRequest();
        xhttp.onreadystatechange = function() {
          if (this.readyState == 4 && this.status == 200) {
            const status = JSON.parse(this.responseText);
            document.getElementById("cylinder_status").innerHTML = status.cylinderStatus;
            document.getElementById("fan_status").innerHTML = status.fanStatus;
            document.getElementById("mode_status").innerHTML = "Current Mode: " + (status.continuousMode ? "Continuous" : "Manual");
            
            // Set mode UI
            currentMode = status.continuousMode ? "continuous" : "manual";
            document.getElementById("continuousBtn").classList.toggle("active-mode", status.continuousMode);
            document.getElementById("manualBtn").classList.toggle("active-mode", !status.continuousMode);
            document.getElementById("measureBtn").style.display = !status.continuousMode ? "block" : "none";
          }
        };
        xhttp.open("GET", "/status", true);
        xhttp.send();
      };
      
      // Setup continuous updates if in continuous mode
      if (currentMode === "continuous") {
        startContinuousUpdates();
      }
    </script>
  </body>
  </html>
)rawliteral";

// Xử lý placeholder
String processor(const String& var) {
  if(var == "TEMPERATURE") return temperature;
  if(var == "HUMIDITY") return humidity;
  if(var == "GAS") return gas;
  if(var == "LIGHT") return light;
  if(var == "CO2") return co2;
  if(var == "PRESSURE") return ms5611Pressure;
  return String();
}

void setup() {
  Serial.begin(115200);
  pinMode(MQ2PIN, INPUT);
  pinMode(LIGHTPIN, INPUT);
  pinMode(MQ135PIN, INPUT);
  // Khởi tạo chân điều khiển BTS7960 cho xi lanh
  pinMode(RPWM_PIN, OUTPUT);
  pinMode(LPWM_PIN, OUTPUT);
  // Ban đầu dừng hoạt động của xi lanh
  digitalWrite(RPWM_PIN, LOW);
  digitalWrite(LPWM_PIN, LOW);
  // Khởi tạo chân điều khiển quạt
  pinMode(FAN_PIN, OUTPUT);
  digitalWrite(FAN_PIN, LOW);  // Ban đầu tắt quạt
  Wire.begin(21, 22);  // <-- Khởi tạo I2C đúng chân cho ESP32
  dht.begin();

  // Kết nối WiFi
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(1000);
    Serial.println("Connecting to WiFi...");
  }
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());

  // Hiệu chỉnh cảm biến MQ-2 và MQ-135
  Serial.println("Calibrating MQ-2...");
  // Ro_MQ2 = SensorCalibration(MQ2PIN, RL_VALUE_MQ2, RO_CLEAN_AIR_MQ2);
  Ro_MQ2 = 10.47;
  Serial.print("Ro_MQ2: ");
  Serial.println(Ro_MQ2);

  Serial.println("Calibrating MQ-135...");
  // Ro_MQ135 = SensorCalibration(MQ135PIN, RL_VALUE_MQ135, RO_CLEAN_AIR_MQ135); // Tạm thời comment dòng này
  Ro_MQ135 = 13.68;
  Serial.print("Ro_MQ135: ");
  Serial.println(Ro_MQ135);

  if (MS5611.begin()) {
    ms5611Available = true;
    Serial.println("MS5611 detected!");
  } else {
    ms5611Available = false;
    Serial.println("MS5611 not found, fallback to DHT11.");
  }


  // Đọc giá trị ban đầu cho các cảm biến
  updateAllSensors();

  // Cấu hình routes
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send_P(200, "text/html", index_html, processor);
  });
  
  server.on("/temperature", HTTP_GET, [](AsyncWebServerRequest *request){
    if (isContinuousMode || isManualMeasuring) {
      temperature = readTemperature();
    }
    request->send(200, "text/plain", temperature);
  });
  server.on("/pressure", HTTP_GET, [](AsyncWebServerRequest *request){
    if (isContinuousMode || isManualMeasuring) {
      ms5611Pressure = readPressure();
    }
    request->send(200, "text/plain", ms5611Pressure);
  });
  server.on("/humidity", HTTP_GET, [](AsyncWebServerRequest *request){
    if (isContinuousMode || isManualMeasuring) {
      humidity = readDHTHumidity();
    }
    request->send(200, "text/plain", humidity);
  });
  
  server.on("/gas", HTTP_GET, [](AsyncWebServerRequest *request){
    if (isContinuousMode || isManualMeasuring) {
      gas = readMQ2();
    }
    request->send(200, "text/plain", gas);
  });
  
  server.on("/light", HTTP_GET, [](AsyncWebServerRequest *request){
    if (isContinuousMode || isManualMeasuring) {
      light = readLight();
    }
    request->send(200, "text/plain", light);
  });
  
  server.on("/co2", HTTP_GET, [](AsyncWebServerRequest *request){
    if (isContinuousMode || isManualMeasuring) {
      co2 = readMQ135();
    }
    request->send(200, "text/plain", co2);
  });

  // Route điều khiển xi lanh: mở (extend)
  server.on("/open", HTTP_GET, [](AsyncWebServerRequest *request){
    digitalWrite(RPWM_PIN, LOW);
    digitalWrite(LPWM_PIN, HIGH);
    // Tự động bật quạt khi xi lanh mở, chỉ khi quạt không được điều khiển thủ công
    controlFan(true);
    cylinderExtended = true;
    request->send(200, "text/plain", "Cylinder Extended - Fan Turned On");
  });
  
  // Route điều khiển xi lanh: thu (retract)
  server.on("/close", HTTP_GET, [](AsyncWebServerRequest *request){
    digitalWrite(RPWM_PIN, HIGH);
    digitalWrite(LPWM_PIN, LOW);
    // Tự động tắt quạt khi xi lanh đóng, chỉ khi quạt không được điều khiển thủ công
    controlFan(false);
    cylinderExtended = false;
    request->send(200, "text/plain", "Cylinder Retracted - Fan Turned Off");
  });

  server.on("/toggleFan", HTTP_GET, [](AsyncWebServerRequest *request){
    fanControlledManually = true;  // Đánh dấu quạt đang được điều khiển thủ công
    static bool fanState = false;  // Biến tĩnh lưu trạng thái quạt
    fanState = !fanState;          // Đảo trạng thái (bật -> tắt, tắt -> bật)
    controlFan(fanState);  // Điều khiển quạt
    String status = fanState ? "Fan is ON (Manual Control)" : "Fan is OFF (Manual Control)";
    request->send(200, "text/plain", status);
  });
  
  // Route thiết lập chế độ đo
  server.on("/setMode", HTTP_GET, [](AsyncWebServerRequest *request){
    if (request->hasParam("mode")) {
      String mode = request->getParam("mode")->value();
      isContinuousMode = (mode == "continuous");
      // Cập nhật giá trị nếu chuyển sang chế độ liên tục
      if (isContinuousMode) {
        updateAllSensors();
      }
      String response = isContinuousMode ? "Continuous Mode Activated" : "Manual Mode Activated";
      request->send(200, "text/plain", response);
    } else {
      request->send(400, "text/plain", "Mode parameter missing");
    }
  });
  
  // Route bắt đầu đo trong chế độ manual
  server.on("/startManualMeasure", HTTP_GET, [](AsyncWebServerRequest *request){
    if (!isContinuousMode && !isManualMeasuring) {
      isManualMeasuring = true;
      // Bật quạt và ghi nhớ thời điểm bắt đầu
      controlFan(true);
      fanStartTime = millis();
      request->send(200, "text/plain", "Manual measurement started");
    } else {
      request->send(400, "text/plain", "Cannot start manual measurement now");
    }
  });
  
  // Route lấy trạng thái hệ thống
  server.on("/status", HTTP_GET, [](AsyncWebServerRequest *request){
    String cylinderStatus = cylinderExtended ? "Cylinder Extended" : "Cylinder Retracted";
    String fanStatus = digitalRead(FAN_PIN) ? "Fan is ON" : "Fan is OFF";
    String statusJson = "{\"cylinderStatus\":\"" + cylinderStatus + 
                       "\",\"fanStatus\":\"" + fanStatus + 
                       "\",\"continuousMode\":" + (isContinuousMode ? "true" : "false") + "}";
    request->send(200, "text/plain", statusJson);
  });

  // Start server
  server.begin();
}

void loop() {
  static unsigned long lastMeasure = 0;
  unsigned long currentTime = millis();

  // Manual Mode
  if (!isContinuousMode && isManualMeasuring) {
    // 10s đầu bật quạt
    if (currentTime - fanStartTime < fanDuration * 1000) {
      // Quạt đang chạy, hiển thị "measuring" trên web
      isManualMeasuringPhase = false;
      setMeasuringPlaceholders();
    }
    // 10s tiếp theo: tắt quạt, bắt đầu đo
    else if (currentTime - fanStartTime >= fanDuration * 1000 && currentTime - fanStartTime < (fanDuration + measureDuration) * 1000) {
      if (!isManualMeasuringPhase) {
        // Bắt đầu pha đo, reset tổng và đếm
        isManualMeasuringPhase = true;
        manualMeasureStartTime = currentTime;
        sumTemperature = sumPressure = sumHumidity = sumGas = sumLight = sumCO2 = 0;
        measureCount = 0;
        controlFan(false);
      }
      // Cứ mỗi 500ms đo một lần
      if (currentTime - lastMeasure >= 500) {
        lastMeasure = currentTime;
        // Đọc và cộng dồn giá trị
        sumTemperature += readTemperature().toFloat();
        sumPressure += readPressure().toFloat();
        sumHumidity += readDHTHumidity().toFloat();
        sumGas += readMQ2().toFloat();
        sumLight += readLight().toFloat();
        sumCO2 += readMQ135().toFloat();
        measureCount++;
        setMeasuringPlaceholders();
      }
    }
    // Kết thúc chu trình đo
    else {
      if (isManualMeasuringPhase && measureCount > 0) {
        // Tính trung bình và cập nhật biến hiển thị
        temperature = String(sumTemperature / measureCount, 2);
        ms5611Pressure = String(sumPressure / measureCount, 5);
        humidity = String(sumHumidity / measureCount, 2);
        gas = String(sumGas / measureCount, 2);
        light = String(sumLight / measureCount, 2);
        co2 = String(sumCO2 / measureCount, 2);
      }
      // Reset trạng thái
      isManualMeasuring = false;
      isManualMeasuringPhase = false;
      manualMeasureStartTime = 0;
    }
  }
  // Continuous mode
  if (isContinuousMode) {
    static unsigned long lastUpdate = 0;
    if (currentTime - lastUpdate >= 2000) {
      updateAllSensors();
      lastUpdate = currentTime;
    }
  }
  if (!ms5611Available) {
    if (MS5611.begin()) {
      ms5611Available = true;
      Serial.println("MS5611 reconnected!");
    }
  }
  delay(50);
}

