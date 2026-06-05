#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <ArduinoJson.h>

// ===== CẤU HÌNH WiFi =====
#define WIFI_SSID     "B-LINK_F62EE9"
#define WIFI_PASSWORD ""

// ===== CẤU HÌNH TELEGRAM =====
#define BOT_TOKEN  "8642568562:AAF9gPIdG8KQsnf74D_zH57FM4iWBQZ5nWM"
#define CHAT_ID    "7378782406"

// ===== CẤU HÌNH UART (nhận từ STM32) =====
#define RXD2 18
#define TXD2 17

WiFiClientSecure client;
UniversalTelegramBot bot(BOT_TOKEN, client);

void setup() {
  Serial.begin(9600);
  Serial2.begin(9600, SERIAL_8N1, RXD2, TXD2);

  // Kết nối WiFi
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Đang kết nối WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi đã kết nối!");

  client.setInsecure(); // Bỏ qua xác thực SSL
  bot.sendMessage(CHAT_ID, "✅ Hệ thống FireAlarm đã khởi động!", "");
}

void loop() {
  if (Serial2.available()) {
    char msg = Serial2.read();

    if (msg == '1') { // FIRE_ALARM
      bot.sendMessage(CHAT_ID, "🔥 CẢNH BÁO CHÁY! Phát hiện lửa!", "");
    }
    else if (msg == '2') { // FIRE_SAFE
      bot.sendMessage(CHAT_ID, "✅ An toàn! Không còn phát hiện lửa.", "");
    }
    else if (msg == '3')   { // FIRE_LOW_BATTERY //(msg == '3')
      bot.sendMessage(CHAT_ID, "🔋 CẢNH BÁO: Pin yếu dưới 10%!", "");
    }
  }
} 