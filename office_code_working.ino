#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecure.h>
#include <SPI.h>
#include <MFRC522.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// ---------- WiFi details ----------
const char* WIFI_SSID = "1234567890";
const char* WIFI_PASSWORD = "12345678";

// Paste your deployed Google Apps Script Web App URL.
const char* SCRIPT_URL = "https://script.google.com/macros/s/AKfycby_qdizNBldjETvsbCh87qTw_hPLGc3NU7PcGtlW0AMchE7ppofWTRBX_sOjJiZjAo/exec";

// ---------- Pin connections ----------
#define SS_PIN D8
#define RST_PIN D3
#define BUZZER_PIN D0

MFRC522 rfid(SS_PIN, RST_PIN);
LiquidCrystal_I2C lcd(0x27, 20, 4);

String lastUID = "";
unsigned long lastScanTime = 0;

// ---------- LCD line function ----------
void lcdLine(int row, String message) {
  lcd.setCursor(0, row);

  if (message.length() > 20) {
    message = message.substring(0, 20);
  }

  lcd.print(message);

  for (int i = message.length(); i < 20; i++) {
    lcd.print(" ");
  }
}

// ---------- Welcome screen ----------
void showWelcome() {
  lcd.clear();
  lcdLine(0, "Welcome to Office");
  lcdLine(1, "Have a Productive");
  lcdLine(2, "Day!");
  lcdLine(3, "Scan Your RFID Card");
}

// ---------- Buzzer ----------
void successBeep() {
  digitalWrite(BUZZER_PIN, HIGH);
  delay(150);
  digitalWrite(BUZZER_PIN, LOW);
}

void afterOfficeBeep() {
  for (int i = 0; i < 2; i++) {
    digitalWrite(BUZZER_PIN, HIGH);
    delay(150);
    digitalWrite(BUZZER_PIN, LOW);
    delay(150);
  }
}

void errorBeep() {
  digitalWrite(BUZZER_PIN, HIGH);
  delay(700);
  digitalWrite(BUZZER_PIN, LOW);
}

// ---------- WiFi connection ----------
void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  lcd.clear();
  lcdLine(0, "Connecting WiFi...");
  lcdLine(1, "Please Wait");

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println();
  Serial.println("WiFi Connected");
  Serial.println(WiFi.localIP());

  lcd.clear();
  lcdLine(0, "WiFi Connected!");
  lcdLine(1, "System Ready");

  successBeep();
  delay(2000);
}

// ---------- Read response value ----------
String getValue(String response, String key) {
  int start = response.indexOf(key);

  if (start == -1) {
    return "";
  }

  start += key.length();

  int end = response.indexOf('\n', start);

  if (end == -1) {
    end = response.length();
  }

  String value = response.substring(start, end);
  value.trim();

  return value;
}

// ---------- Send RFID UID to Google Sheets ----------
String sendToGoogleSheets(String uid) {
  if (WiFi.status() != WL_CONNECTED) {
    return "ERROR: WiFi Not Connected";
  }

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;

  String url = String(SCRIPT_URL) + "?uid=" + uid;

  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setTimeout(20000);

  if (!http.begin(client, url)) {
    return "ERROR: Connection Failed";
  }

  int httpCode = http.GET();
  String response = "";

  if (httpCode > 0) {
    response = http.getString();
    Serial.println(response);
  } else {
    response = "ERROR: HTTP Request Failed";
    Serial.println(http.errorToString(httpCode));
  }

  http.end();

  return response;
}

// ---------- Display Google Sheets response ----------
void displayResponse(String response) {
  Serial.println("Server Response:");
  Serial.println(response);

  if (response.startsWith("ERROR:")) {
    lcd.clear();
    lcdLine(0, "ERROR");
    lcdLine(1, response.substring(0, 20));
    lcdLine(2, "Please Try Again");

    errorBeep();
    delay(3000);
    showWelcome();
    return;
  }

  // After 5 PM: show office timing over.
  if (response.indexOf("TYPE: AFTER") >= 0) {
    String officer = getValue(response, "Officer: ");
    String timeText = getValue(response, "Time: ");

    lcd.clear();
    lcdLine(0, "Name: " + officer);
    lcdLine(1, "OFFICE TIMING OVER");
    lcdLine(2, "Time: " + timeText);
    lcdLine(3, "Saved After Office");

    afterOfficeBeep();
    delay(4000);
    showWelcome();
    return;
  }

  // Normal office scan.
  if (response.indexOf("TYPE: NORMAL") >= 0) {
    String officer = getValue(response, "Officer: ");
    String action = getValue(response, "Action: ");
    String timeText = getValue(response, "Time: ");
    String trips = getValue(response, "Outside Trips: ");
    String hours = getValue(response, "Office Hours: ");

    lcd.clear();
    lcdLine(0, "Name: " + officer);
    lcdLine(1, "STATUS: " + action);
    lcdLine(2, "TIME: " + timeText);
    lcdLine(3, "Hrs:" + hours + " Trips:" + trips);

    successBeep();
    delay(4000);
    showWelcome();
    return;
  }

  // Any other server message.
  lcd.clear();
  lcdLine(0, "Server Message");
  lcdLine(1, response.substring(0, 20));

  errorBeep();
  delay(3000);
  showWelcome();
}

// ---------- Setup ----------
void setup() {
  Serial.begin(9600);

  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  Wire.begin(D2, D1);

  lcd.init();
  lcd.backlight();

  lcd.clear();
  lcdLine(0, "InOutTrack System");
  lcdLine(1, "Starting...");
  delay(1500);

  SPI.begin();
  rfid.PCD_Init();

  connectWiFi();
  showWelcome();
}

// ---------- Main loop ----------
void loop() {
  // Do not scan cards without WiFi.
  if (WiFi.status() != WL_CONNECTED) {
    lcd.clear();
    lcdLine(0, "WiFi Not Connected");
    lcdLine(1, "Please Wait...");
    connectWiFi();
    showWelcome();
  }

  if (!rfid.PICC_IsNewCardPresent()) {
    return;
  }

  if (!rfid.PICC_ReadCardSerial()) {
    return;
  }

  // Convert card UID to uppercase hexadecimal.
  String uid = "";

  for (byte i = 0; i < rfid.uid.size; i++) {
    if (rfid.uid.uidByte[i] < 0x10) {
      uid += "0";
    }

    uid += String(rfid.uid.uidByte[i], HEX);
  }

  uid.toUpperCase();

  Serial.print("Card UID: ");
  Serial.println(uid);

  // Prevent repeated scans of the same card within 3 seconds.
  if (uid == lastUID && millis() - lastScanTime < 3000) {
    rfid.PICC_HaltA();
    rfid.PCD_StopCrypto1();
    return;
  }

  lastUID = uid;
  lastScanTime = millis();

  lcd.clear();
  lcdLine(0, "Card Detected");
  lcdLine(1, "Please Wait...");
  lcdLine(2, "Saving Data");

  String response = sendToGoogleSheets(uid);

  displayResponse(response);

  rfid.PICC_HaltA();
  rfid.PCD_StopCrypto1();
}
