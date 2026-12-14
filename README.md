# 🌱 Smart Farming System Using IoT

## 📌 Overview

The **Smart Farming System Using IoT** is an automated agriculture monitoring and irrigation project built using the ESP32 microcontroller.

The system uses different sensors to monitor soil moisture, temperature, humidity, and light intensity. Based on soil moisture readings, the system can automatically control a water pump through a relay module.

The main objective is to reduce manual intervention, improve irrigation efficiency, and support smart agriculture using IoT technology.

## 🎯 Features

- 🌱 Soil moisture monitoring
- 🌡️ Temperature and humidity monitoring
- ☀️ Light intensity monitoring
- 💧 Automatic water pump control
- 📟 Real-time sensor information on 16×2 LCD
- ⚡ ESP32-based embedded control system
- 🔌 Relay-based pump switching

## 🛠️ Components Required

| No. | Component | Quantity |
|---|---|---|
| 1 | ESP32 DevKit V1 | 1 |
| 2 | Soil Moisture Sensor | 1 |
| 3 | DHT11 Sensor | 1 |
| 4 | LDR Module | 1 |
| 5 | 16×2 LCD (RG1602A) | 1 |
| 6 | 1-Channel Relay Module | 1 |
| 7 | DC Water Pump | 1 |
| 8 | 220Ω Resistor | 1 |
| 9 | External Pump Power Supply | 1 |
| 10 | Jumper Wires | As required |

## 🔌 Circuit Connections

### ESP32 Pin Configuration

| Component | Pin | ESP32 GPIO |
|---|---|---|
| LCD | RS | GPIO 13 |
| LCD | E | GPIO 14 |
| LCD | D4 | GPIO 16 |
| LCD | D5 | GPIO 17 |
| LCD | D6 | GPIO 18 |
| LCD | D7 | GPIO 19 |
| DHT11 | DATA | GPIO 4 |
| Soil Moisture | AO | GPIO 34 |
| LDR Module | AO | GPIO 35 |
| Relay Module | IN | GPIO 26 |

### Power Connections

- ESP32 is powered through USB.
- DHT11, soil moisture and LDR modules use 3.3V.
- LCD and relay module use 5V.
- All circuit grounds must be connected together.
- The water pump uses a separate external power supply through the relay contacts.

## 💻 Software Requirements

- Arduino IDE
- ESP32 Board Package
- DHT Sensor Library
- LiquidCrystal Library

## ⚙️ Working Principle

1. The soil moisture sensor measures the moisture level in the soil.
2. DHT11 measures temperature and humidity.
3. The LDR module detects surrounding light intensity.
4. ESP32 reads the sensor values.
5. Sensor information is displayed on the 16×2 LCD.
6. When soil moisture reaches the configured threshold, ESP32 controls the relay to switch the water pump.
7. The pump helps maintain the required soil moisture level.

## 📊 System Architecture

**Input Sensors → ESP32 Processing → LCD Display / Relay Control → Water Pump**

## 📷 Circuit Diagram

![Smart Farming System Circuit Diagram](Circuit-Diagram/smart-farming-circuit.png)

## 🚀 How to Run

1. Download or clone this repository.
2. Open the `Code` folder.
3. Open `smart_farming.ino` in Arduino IDE.
4. Install the required libraries.
5. Select the ESP32 DevKit board.
6. Select the correct COM port.
7. Upload the program to ESP32.
8. Connect the sensors and other components according to the circuit diagram.
9. Power on the system and observe the readings on the LCD.

## 🔮 Future Improvements

- IoT-based remote monitoring.
- Mobile application integration.
- Cloud-based sensor data storage.
- Weather-based irrigation automation.
- Advanced water management.

## 👨‍💻 Author

**Ganesh Handore**

Electronics and Telecommunication Engineering Student

- GitHub: [ganeshhandore25](https://github.com/ganeshhandore25)
- LinkedIn: [Ganesh Handore](https://linkedin.com/in/ganeshhandore)

## 📄 License

This project is licensed under the MIT License.
