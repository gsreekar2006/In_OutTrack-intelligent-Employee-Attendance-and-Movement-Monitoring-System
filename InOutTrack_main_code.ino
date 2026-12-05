#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecure.h>
#include <SPI.h>
#include <MFRC522.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>


// ---------------- WIFI DETAILS ----------------
char ssid[] = " your_ssid";
char password[] = "your_password";


// ---------------- GOOGLE SCRIPT URL ----------------
String scriptURL = "https://script.google.com/macros/s/AKfycbwAtwphRxWaREd397lztdaFvdzKAMeLVTMZLGlJWUT_HeRD-_vO2TErklYL3-37FFDU/exec";


// ---------------- RFID PINS ----------------
#define SS_PIN  D8
#define RST_PIN D3


MFRC522 rfid(SS_PIN, RST_PIN);


// ---------------- LCD ----------------
LiquidCrystal_I2C lcd(0x27, 20, 4);


// ---------------- BUZZER ----------------
#define BUZZER_PIN D0


// ---------------- VARIABLES ----------------
String lastUID = "";
unsigned long lastScanTime = 0;


// =================================================
// SETUP
// =================================================
void setup() {


  Serial.begin(115200);
  delay(500);


  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);


  // LCD
  Wire.begin(D2, D1);
  lcd.init();
  lcd.backlight();


  showWelcome();


  // RFID
  SPI.begin();
  rfid.PCD_Init();


  Serial.println();
  Serial.println("RFID OFFICE ATTENDANCE");
  Serial.println("----------------------");


  // WiFi
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);


  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Connecting WiFi...");


  Serial.print("Connecting WiFi");


  int count = 0;


  while (WiFi.status() != WL_CONNECTED && count < 30) {
    delay(500);
    Serial.print(".");
    count++;
  }


  if (WiFi.status() == WL_CONNECTED) {


    Serial.println();
    Serial.println("WiFi Connected!");
    Serial.print("IP Address: ");
    Serial.println(WiFi.localIP());


    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("WiFi Connected!");


    beepSuccess();
    delay(1500);


  } else {


    Serial.println();
    Serial.println("WiFi Connection Failed!");


    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("WiFi Failed!");


    beepError();
    delay(2000);
  }


  showWelcome();
}


// =================================================
// LOOP
// =================================================
void loop() {


  // Check RFID card
  if (!rfid.PICC_IsNewCardPresent()) {
    return;
  }


  if (!rfid.PICC_ReadCardSerial()) {
    return;
  }


  // Read UID
  String uid = "";


  for (byte i = 0; i < rfid.uid.size; i++) {


    if (rfid.uid.uidByte[i] < 0x10) {
      uid += "0";
    }


    uid += String(rfid.uid.uidByte[i], HEX);
  }


  uid.toUpperCase();


  Serial.println();
  Serial.println("----------------------");
  Serial.print("Card UID: ");
  Serial.println(uid);


  // Avoid repeated scanning
  if (uid == lastUID && millis() - lastScanTime < 3000) {


    rfid.PICC_HaltA();
    rfid.PCD_StopCrypto1();


    return;
  }


  lastUID = uid;
  lastScanTime = millis();


  // LCD
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Card Detected!");


  lcd.setCursor(0, 1);
  lcd.print("UID: ");
  lcd.print(uid);


  lcd.setCursor(0, 2);
  lcd.print("Sending to Google");


  lcd.setCursor(0, 3);
  lcd.print("Sheets...");


  Serial.println("Sending to Google Sheets...");


  // Send data
  String response = sendToGoogleSheets(uid);


  Serial.println("Final Response:");
  Serial.println(response);


  // Display result
  displayResponse(response);


  // Stop RFID reading
  rfid.PICC_HaltA();
  rfid.PCD_StopCrypto1();


  delay(4000);


  showWelcome();
}


// =================================================
// GOOGLE SHEETS CONNECTION
// =================================================
String sendToGoogleSheets(String uid) {


  if (WiFi.status() != WL_CONNECTED) {


    Serial.println("WiFi Not Connected!");


    WiFi.reconnect();


    return "WiFi Connection Failed";
  }


  WiFiClientSecure client;
  client.setInsecure();


  HTTPClient https;


  https.setTimeout(15000);


  https.setFollowRedirects(
    HTTPC_STRICT_FOLLOW_REDIRECTS
  );


  String url = scriptURL + "?uid=" + uid;


  Serial.println();
  Serial.println("Connecting to Google Sheets...");
  Serial.println("Request URL:");
  Serial.println(url);


  if (!https.begin(client, url)) {


    Serial.println("HTTPS Begin Failed!");


    return "Connection Failed";
  }


  Serial.println("HTTPS Started");
  Serial.println("Sending GET Request...");


  int httpCode = https.GET();


  Serial.print("HTTP Code: ");
  Serial.println(httpCode);


  if (httpCode > 0) {


    String response = https.getString();


    Serial.println("Google Response:");
    Serial.println(response);


    https.end();


    return response;


  } else {


    Serial.print("HTTP Error: ");
    Serial.println(https.errorToString(httpCode));


    https.end();


    return "Connection Failed";
  }
}


// =================================================
// DISPLAY GOOGLE SHEETS RESPONSE
// =================================================
void displayResponse(String response) {


  lcd.clear();


  // Unknown card
  if (response.indexOf("Unknown") >= 0 ||
      response.indexOf("not registered") >= 0 ||
      response.indexOf("Not Registered") >= 0) {


    lcd.setCursor(0, 0);
    lcd.print("Unknown Card!");


    lcd.setCursor(0, 1);
    lcd.print("Please Register");


    beepUnknown();


    return;
  }


  // Connection errors
  if (response.indexOf("Connection Failed") >= 0 ||
      response.indexOf("WiFi Connection Failed") >= 0) {


    lcd.setCursor(0, 0);
    lcd.print("Connection Failed");


    lcd.setCursor(0, 1);
    lcd.print("Check WiFi/Server");


    beepError();


    return;
  }


  // Extract response values
  String officer = getValue(response, "Officer: ");
  String action = getValue(response, "Action: ");
  String time = getValue(response, "Time: ");
  String trips = getValue(response, "Outside Trips: ");
  String hours = getValue(response, "Office Hours: ");


  // LCD display
  lcd.setCursor(0, 0);


  if (officer.length() > 0) {
    lcd.print(officer.substring(0, 20));
  } else {
    lcd.print("Attendance Updated");
  }


  lcd.setCursor(0, 1);
  lcd.print("STATUS: ");


  if (action.length() > 0) {
    lcd.print(action.substring(0, 12));
  } else {
    lcd.print("Success");
  }


  lcd.setCursor(0, 2);
  lcd.print("TIME: ");


  if (time.length() > 0) {
    lcd.print(time.substring(0, 14));
  }


  lcd.setCursor(0, 3);
  lcd.print("Trips:");


  if (trips.length() > 0) {
    lcd.print(trips.substring(0, 5));
  } else {
    lcd.print("0");
  }


  lcd.print(" Hrs:");


  if (hours.length() > 0) {
    lcd.print(hours.substring(0, 7));
  } else {
    lcd.print("0");
  }


  // Buzzer
  if (action.indexOf("OUT") >= 0) {
    beepExit();
  } else {
    beepSuccess();
  }
}


// =================================================
// EXTRACT VALUE FROM RESPONSE
// =================================================
String getValue(String data, String key) {


  int startIndex = data.indexOf(key);


  if (startIndex == -1) {
    return "";
  }


  startIndex += key.length();


  int endIndex = data.indexOf("\n", startIndex);


  if (endIndex == -1) {
    endIndex = data.length();
  }


  String value = data.substring(startIndex, endIndex);


  value.trim();


  return value;
}


// =================================================
// WELCOME SCREEN
// =================================================
void showWelcome() {


  lcd.clear();


  lcd.setCursor(0, 0);
  lcd.print("Welcome to Office");


  lcd.setCursor(0, 1);
  lcd.print("Have a Productive");


  lcd.setCursor(0, 2);
  lcd.print("Day!");


  lcd.setCursor(0, 3);
  lcd.print("Scan Your RFID Card");
}


// =================================================
// BUZZER FUNCTIONS
// =================================================


// One beep - IN / Success
void beepSuccess() {


  digitalWrite(BUZZER_PIN, HIGH);
  delay(150);


  digitalWrite(BUZZER_PIN, LOW);
}


// Two beeps - OUT
void beepExit() {


  for (int i = 0; i < 2; i++) {


    digitalWrite(BUZZER_PIN, HIGH);
    delay(150);


    digitalWrite(BUZZER_PIN, LOW);
    delay(150);
  }
}


// Three beeps - Unknown card
void beepUnknown() {


  for (int i = 0; i < 3; i++) {


    digitalWrite(BUZZER_PIN, HIGH);
    delay(100);


    digitalWrite(BUZZER_PIN, LOW);
    delay(100);
  }
}


// Long beep - Error
void beepError() {


  digitalWrite(BUZZER_PIN, HIGH);
  delay(800);


  digitalWrite(BUZZER_PIN, LOW);
}
