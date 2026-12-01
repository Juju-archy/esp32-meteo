#pragma once
// Pilote minimal pour LCD HD44780 16x2 avec module I2C PCF8574.
// Brochage PCF8574 standard : P0=RS P1=RW P2=EN P3=Retroeclairage P4..P7=D4..D7
#include <Arduino.h>
#include <Wire.h>

class LcdI2C : public Print {
public:
  LcdI2C(uint8_t addr, uint8_t cols, uint8_t rows)
    : _addr(addr), _cols(cols), _rows(rows) {}

  void setAddress(uint8_t addr) { _addr = addr; }

  void init() {
    delay(50);
    expanderWrite(0);
    // Séquence d'initialisation en mode 4 bits (datasheet HD44780)
    write4(0x30); delayMicroseconds(4500);
    write4(0x30); delayMicroseconds(4500);
    write4(0x30); delayMicroseconds(150);
    write4(0x20);
    command(0x28);  // 4 bits, 2 lignes, police 5x8
    command(0x0C);  // affichage ON, curseur OFF
    clear();
    command(0x06);  // écriture de gauche à droite
  }

  void backlight()   { _bl = 0x08; expanderWrite(0); }
  void noBacklight() { _bl = 0x00; expanderWrite(0); }

  void clear() { command(0x01); delay(2); }

  void setCursor(uint8_t col, uint8_t row) {
    static const uint8_t offsets[] = {0x00, 0x40, 0x14, 0x54};
    if (row >= _rows) row = _rows - 1;
    command(0x80 | (col + offsets[row]));
  }

  size_t write(uint8_t c) override { send(c, 0x01); return 1; }
  using Print::write;

private:
  void command(uint8_t v) { send(v, 0x00); }

  void send(uint8_t v, uint8_t mode) {
    write4((v & 0xF0) | mode);
    write4(((v << 4) & 0xF0) | mode);
  }

  void write4(uint8_t v) {
    expanderWrite(v);
    expanderWrite(v | 0x04);   // EN haut
    delayMicroseconds(1);
    expanderWrite(v & ~0x04);  // EN bas
    delayMicroseconds(50);
  }

  void expanderWrite(uint8_t d) {
    Wire.beginTransmission(_addr);
    Wire.write(d | _bl);
    Wire.endTransmission();
  }

  uint8_t _addr, _cols, _rows, _bl = 0x08;
};
