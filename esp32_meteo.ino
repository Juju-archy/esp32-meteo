/*
 * Météo sur LCD 16x2 I2C (module PCF8574) avec ESP32-C3 + OpenWeatherMap
 *
 * Bibliothèque (Gestionnaire de bibliothèques Arduino) :
 *   - ArduinoJson (Benoit Blanchon, v7)
 * Le pilote LCD I2C est inclus dans le projet (lcd_i2c.h).
 *
 * Câblage :
 *   LCD 5V  -> 5V
 *   LCD GND -> GND
 *   LCD SDA -> GPIO3
 *   LCD SCL -> GPIO4
 */
#include <WiFi.h>
#include <HTTPClient.h>
#include <Wire.h>
#include "lcd_i2c.h"
#include <ArduinoJson.h>
#include "secret.h"

// ---- Configuration ----
#define I2C_SDA        3
#define I2C_SCL        4
#define LCD_ADDR       0x27      // détectée automatiquement au démarrage
const unsigned long REFRESH_MS = 10UL * 60UL * 1000UL;  // MAJ météo : 10 min
const unsigned long PAGE_MS    = 4000;                  // changement d'écran : 4 s

LcdI2C lcd(LCD_ADDR, 16, 2);

struct Meteo {
  bool   ok = false;
  String ville;
  String description;
  float  temp = 0;
  int    humidite = 0;
} meteo;

unsigned long dernierFetch = 0;
unsigned long dernierePage = 0;
uint8_t page = 0;

// Le LCD HD44780 ne gère pas les accents : on les remplace.
String sansAccents(const String &in) {
  String out;
  for (size_t i = 0; i < in.length(); i++) {
    uint8_t c = in[i];
    if (c == 0xC3 && i + 1 < in.length()) {
      uint8_t d = in[++i];
      switch (d) {
        case 0xA0: case 0xA2: case 0xA4: out += 'a'; break;
        case 0xA7: out += 'c'; break;
        case 0xA8: case 0xA9: case 0xAA: case 0xAB: out += 'e'; break;
        case 0xAE: case 0xAF: out += 'i'; break;
        case 0xB4: case 0xB6: out += 'o'; break;
        case 0xB9: case 0xBB: case 0xBC: out += 'u'; break;
        case 0x89: out += 'E'; break;
        default: out += '?';
      }
    } else if (c < 0x80) {
      out += (char)c;
    }
  }
  return out;
}

void afficher(const String &l1, const String &l2) {
  lcd.clear();
  lcd.setCursor(0, 0); lcd.print(l1.substring(0, 16));
  lcd.setCursor(0, 1); lcd.print(l2.substring(0, 16));
}

void connecterWifi() {
  afficher("Connexion WiFi", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) {
    delay(500);
    Serial.print('.');
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("\nWiFi OK : %s\n", WiFi.localIP().toString().c_str());
    afficher("WiFi connecte", WiFi.localIP().toString());
  } else {
    Serial.println("\nEchec WiFi");
    afficher("Echec WiFi", "Nouvel essai...");
  }
  delay(1000);
}

bool recupererMeteo() {
  if (WiFi.status() != WL_CONNECTED) connecterWifi();
  if (WiFi.status() != WL_CONNECTED) return false;

  String url = String("http://api.openweathermap.org/data/2.5/weather?q=") + OWM_CITY +
               "&appid=" + OWM_API_KEY + "&units=metric&lang=fr";

  HTTPClient http;
  http.begin(url);
  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    Serial.printf("Erreur HTTP %d\n", code);
    http.end();
    afficher("Erreur API", "HTTP " + String(code));
    return false;
  }

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, http.getStream());
  http.end();
  if (err) {
    Serial.printf("Erreur JSON : %s\n", err.c_str());
    afficher("Erreur JSON", err.c_str());
    return false;
  }

  meteo.ville       = sansAccents(doc["name"] | "?");
  meteo.description = sansAccents(doc["weather"][0]["description"] | "?");
  meteo.temp        = doc["main"]["temp"] | 0.0f;
  meteo.humidite    = doc["main"]["humidity"] | 0;
  if (meteo.description.length())
    meteo.description[0] = toupper(meteo.description[0]);
  meteo.ok = true;

  Serial.printf("%s : %.1f C, %d%%, %s\n", meteo.ville.c_str(), meteo.temp,
                meteo.humidite, meteo.description.c_str());
  return true;
}

void afficherPage() {
  if (!meteo.ok) return;
  if (page == 0) {
    afficher(meteo.ville, meteo.description);
  } else {
    char l1[17], l2[17];
    snprintf(l1, sizeof(l1), "Temp: %.1f%cC", meteo.temp, (char)223);  // 223 = °
    snprintf(l2, sizeof(l2), "Humidite: %d%%", meteo.humidite);
    afficher(l1, l2);
  }
}

// Cherche l'écran sur le bus I2C (0x27 ou 0x3F en général).
void detecterLcd() {
  for (uint8_t a = 0x20; a <= 0x3F; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) {
      Serial.printf("LCD trouve a l'adresse 0x%02X\n", a);
      lcd.setAddress(a);
      return;
    }
  }
  Serial.println("Aucun LCD I2C detecte : verifie SDA/SCL/5V/GND");
}

void setup() {
  Serial.begin(115200);
  Wire.begin(I2C_SDA, I2C_SCL);
  detecterLcd();
  lcd.init();
  lcd.backlight();
  afficher("Station meteo", "ESP32-C3");
  delay(1500);

  connecterWifi();
  recupererMeteo();
  dernierFetch = millis();
  afficherPage();
  dernierePage = millis();
}

void loop() {
  unsigned long now = millis();

  if (now - dernierFetch >= REFRESH_MS || (!meteo.ok && now - dernierFetch >= 30000)) {
    recupererMeteo();
    dernierFetch = now;
  }

  if (now - dernierePage >= PAGE_MS) {
    page = (page + 1) % 2;
    afficherPage();
    dernierePage = now;
  }

  delay(50);
}
