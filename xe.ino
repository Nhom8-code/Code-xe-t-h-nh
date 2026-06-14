#include <WiFi.h>
#include <WebServer.h>

// =========================================================================
// CẤU HÌNH WIFI PHÒNG
// =========================================================================
const char *ssid = "Longsokiu";
const char *password = "07122004";
WebServer server(80);

// Định nghĩa các trạng thái hoạt động của xe (State Machine)
#define STATE_IDLE 0        // Xe đang dừng chờ lệnh
#define STATE_GO_TO_KHO 1   // Xe đang dò line đi tới Kho (Mục tiêu: Chân 23)
#define STATE_GO_TO_BAI 2   // Xe đang dò line đi tới Bãi (Mục tiêu: Chân 15)

int currentMode = STATE_IDLE; // Trạng thái mặc định ban đầu là DỪNG
String currentStatus = "Xe đang dừng chờ lệnh";

// =========================================================================
// KHAI BÁO CÁC CHÂN KẾT NỐI ĐỘNG CƠ & ĐÈN LED
// =========================================================================
const int ENA = 25; 
const int IN1 = 26; 
const int IN2 = 27; 

const int IN3 = 14; 
const int IN4 = 12; 
const int ENB = 13; 

const int pinLedGreen = 2; // Đèn LED xanh báo xe đang đi

// =========================================================================
// ĐỊNH NGHĨA CHÂN CẢM BIẾN DÒ LINE
// =========================================================================
const int S5 = 32; 
const int S4 = 33; 
const int S3 = 34; 
const int S2 = 35; 
const int S1 = 36; 

// =========================================================================
// ĐỊNH NGHĨA CHÂN 2 CÔNG TẮC HÀNH TRÌNH (BUMPER TRẠM)
// =========================================================================
const int pinSwitch1 = 23; // Công tắc hành trình trạm CẤT HÀNG (Kho)
const int pinSwitch2 = 15; // Công tắc hành trình trạm LẤY HÀNG (Bãi)

// =========================================================================
// CÀI ĐẶT TỐC ĐỘ CƠ BẢN
// =========================================================================
int speedStraight = 75;  
int speedTurn     = 100; 
int speedSpin180  = 75;   // Tốc độ quay xe chậm, chính xác từ code cũ

// =========================================================================
// GIAO DIỆN WEB HTML
// =========================================================================
void handleRoot() {
  String html = "<!DOCTYPE html><html><head><meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0'>";
  html += "<title>AGV Control API</title>";
  html += "<style>body{font-family:Arial,sans-serif; text-align:center; background:#f4f4f9; padding:20px;}";
  html += ".card{background:white; padding:30px; border-radius:15px; box-shadow:0 4px 8px rgba(0,0,0,0.1); display:inline-block;}";
  html += "h1{color:#333;} .status{font-size:22px; font-weight:bold; color:#007bff; margin:20px 0;}";
  html += ".btn{display:inline-block; padding:15px 25px; margin:10px; font-size:16px; font-weight:bold; color:white; border:none; border-radius:8px; cursor:pointer; text-decoration:none;}";
  html += ".btn-kho{background:#28a745;} .btn-bai{background:#ffc107; color:#333;} .btn-stop{background:#dc3545;}</style>";
  html += "<script>setInterval(function(){ fetch('/status').then(r=>r.text()).then(t=>{document.getElementById('st').innerText=t;}); }, 500);</script>"; 
  html += "</head><body>";
  html += "<div class='card'><h1>HỆ THỐNG ĐIỀU KHIỂN AGV</h1>";
  html += "<p>Trạng thái thực tế của xe:</p>";
  html += "<div class='status' id='st'>" + currentStatus + "</div>";
  html += "<a href='/goto_kho' class='btn btn-kho'>ĐI TỚI KHO</a>";
  html += "<a href='/goto_bai' class='btn btn-bai'>ĐI TỚI BÃI</a>";
  html += "<a href='/stop' class='btn btn-stop'>DỪNG KHẨN CẤP</a>";
  html += "</div></body></html>";
  server.send(200, "text/html", html);
}

void setup() {
  Serial.begin(115200);

  pinMode(ENA, OUTPUT); pinMode(IN1, OUTPUT); pinMode(IN2, OUTPUT);
  pinMode(IN3, OUTPUT); pinMode(IN4, OUTPUT); pinMode(ENB, OUTPUT);
  pinMode(pinLedGreen, OUTPUT);
  digitalWrite(pinLedGreen, LOW);

  pinMode(S1, INPUT); pinMode(S2, INPUT); pinMode(S3, INPUT);
  pinMode(S4, INPUT); pinMode(S5, INPUT);

  pinMode(pinSwitch1, INPUT);
  pinMode(pinSwitch2, INPUT);

  // Kết nối WiFi phòng
  WiFi.disconnect(); 
  WiFi.mode(WIFI_STA);
  delay(100);
  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi Connected!");
  Serial.print("IP Address: "); Serial.println(WiFi.localIP());

  // Định nghĩa API đầu cuối cho C# và Trình duyệt
  server.on("/", handleRoot);
  
  server.on("/status", []() {
    server.send(200, "text/plain", currentStatus);
  });

  server.on("/goto_kho", []() {
    currentMode = STATE_GO_TO_KHO;
    currentStatus = "Xe đang đi";
    server.send(200, "text/plain", "CMD_GOTO_KHO_OK");
  });

  server.on("/goto_bai", []() {
    currentMode = STATE_GO_TO_BAI;
    currentStatus = "Xe đang đi";
    server.send(200, "text/plain", "CMD_GOTO_BAI_OK");
  });

  server.on("/stop", []() {
    currentMode = STATE_IDLE;
    currentStatus = "Xe đang dừng";
    server.send(200, "text/plain", "CMD_STOP_OK");
  });

  server.begin();
}

void loop() {
  server.handleClient(); // Luôn lắng nghe lệnh C#

  int sw1 = digitalRead(pinSwitch1); // Đọc chân 23 (Kho)
  int sw2 = digitalRead(pinSwitch2); // Đọc chân 15 (Bãi)

  // =========================================================================
  // BỘ ĐIỀU KHIỂN TRẠNG THÁI THÔNG MINH (STATE MACHINE)
  // =========================================================================
  
  // TRẠNG THÁI 1: XE ĐANG DỪNG CHỜ LỆNH
  if (currentMode == STATE_IDLE) {
    stopMotors();
    digitalWrite(pinLedGreen, LOW); 
  }
  
  // TRẠNG THÁI 2: XE ĐANG ĐI ĐẾN KHO (MỤC TIÊU LÀ CHÂN 23)
  else if (currentMode == STATE_GO_TO_KHO) {
    digitalWrite(pinLedGreen, HIGH); 

    if (sw1 == LOW) { 
      // ĐÃ ĐẾN ĐÚNG TRẠM KHO -> Dừng xe, chuyển về trạng thái chờ lệnh mới
      stopMotors();
      currentMode = STATE_IDLE; 
      currentStatus = "Xe đang ở vị trí cất hàng";
    } 
    else if (sw2 == LOW) { 
      // ĐI NHẦM VÀO TRẠM BÃI (Chân 15 sáng) -> Lùi lại, tự động quay đầu và tiếp tục hành trình đi Kho
      turnAround180(); 
      currentStatus = "Xe đang đi"; // Đặt lại trạng thái hiển thị sau khi quay đầu thành công
    } 
    else {
      doLineFollowing(); // Nếu không gặp trạm nào thì cứ dò line bình thường
    }
  }
  
  // TRẠNG THÁI 3: XE ĐANG ĐI ĐẾN BÃI (MỤC TIÊU LÀ CHÂN 15)
  else if (currentMode == STATE_GO_TO_BAI) {
    digitalWrite(pinLedGreen, HIGH); 

    if (sw2 == LOW) { 
      // ĐÃ ĐẾN ĐÚNG TRẠM BÃI -> Dừng xe, chuyển về trạng thái chờ lệnh mới
      stopMotors();
      currentMode = STATE_IDLE; 
      currentStatus = "Xe đang ở vị trí lấy hàng";
    } 
    else if (sw1 == LOW) { 
      // ĐI NHẦM VÀO TRẠM KHO (Chân 23 sáng) -> Lùi lại, tự động quay đầu và tiếp tục hành trình đi Bãi
      turnAround180(); 
      currentStatus = "Xe đang đi"; // Đặt lại trạng thái hiển thị sau khi quay đầu thành công
    } 
    else {
      doLineFollowing(); // Nếu không gặp trạm nào thì cứ dò line bình thường
    }
  }
}

// =========================================================================
// HÀM QUAY XE 180 ĐỘ KHI VA CHẠM HOẶC SAI TRẠM (MƯỢT MÀ & CHẬM RÃI)
// =========================================================================
void turnAround180() {
  stopMotors();
  delay(300); 

  // Lùi xe chậm rãi thoát trạm
  digitalWrite(IN1, LOW);  digitalWrite(IN2, HIGH);
  digitalWrite(IN3, LOW);  digitalWrite(IN4, HIGH);
  analogWrite(ENA, speedSpin180);
  analogWrite(ENB, speedSpin180);
  delay(500); 

  // Xoay tròn tại chỗ chậm rãi để bắt lại vạch dò line
  digitalWrite(IN1, HIGH);  digitalWrite(IN2, LOW);  
  digitalWrite(IN3, LOW);   digitalWrite(IN4, HIGH); 
  analogWrite(ENA, speedSpin180);
  analogWrite(ENB, speedSpin180);
  
  delay(500); // Cho xe xoay mù một đoạn để thoát hẳn mắt vạch cũ
  
  while(digitalRead(S3) == 1) { 
    server.handleClient(); // Đảm bảo kết nối C# không bị đứt lúc đang xoay xe
    delay(1); 
  }
  
  stopMotors();
  delay(400); // Triệt tiêu quán tính trước khi trả quyền chạy tiếp cho hàm loop
}

// =========================================================================
// HÀM CHỨA TẬP LỆNH DÒ LINE TỰ ĐỘNG
// =========================================================================
void doLineFollowing() {
  int val1 = !digitalRead(S5); 
  int val2 = !digitalRead(S4); 
  int val3 = !digitalRead(S3); 
  int val4 = !digitalRead(S2); 
  int val5 = !digitalRead(S1); 

  if (val1 == 1 && val2 == 1 && val3 == 1 && val4 == 1 && val5 == 1) {
    stopMotors();
  }
  else if (val1 == 1) {
    spinLeft(speedTurn);
  }
  else if (val5 == 1) {
    spinRight(speedTurn);
  }
  else if (val2 == 1) {
    moveForward(0, speedTurn); 
  }
  else if (val4 == 1) {
    moveForward(speedTurn, 0);
  }
  else if (val3 == 1) {
    moveForward(speedStraight, speedStraight);
  }
}

// =========================================================================
// CÁC HÀM ĐIỀU KHIỂN ĐỘNG CƠ CƠ BẢN
// =========================================================================
void moveForward(int speedLeft, int speedRight) {
  digitalWrite(IN1, HIGH);  digitalWrite(IN2, LOW);
  analogWrite(ENA, speedLeft);
  digitalWrite(IN3, HIGH);  digitalWrite(IN4, LOW);
  analogWrite(ENB, speedRight);
}

void spinLeft(int speed) {
  digitalWrite(IN1, LOW);   digitalWrite(IN2, HIGH);
  analogWrite(ENA, speed);
  digitalWrite(IN3, HIGH);  digitalWrite(IN4, LOW);
  analogWrite(ENB, speed);
}

void spinRight(int speed) {
  digitalWrite(IN1, HIGH);  digitalWrite(IN2, LOW);
  analogWrite(ENA, speed);
  digitalWrite(IN3, LOW);   digitalWrite(IN4, HIGH);
  analogWrite(ENB, speed);
}

void stopMotors() {
  digitalWrite(IN1, LOW);  digitalWrite(IN2, LOW);  analogWrite(ENA, 0);
  digitalWrite(IN3, LOW);  digitalWrite(IN4, LOW);  analogWrite(ENB, 0);
}