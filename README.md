# Industrial Helmet Sanitization & Disinfection System

**Embedded Control | Industrial Automation | Process Sequencing | Relay-Based Control | Real-Time Monitoring**

An automated helmet sanitization and drying system designed around the ESP32 microcontroller. The system coordinates multiple treatment stages through relay-controlled outputs, provides real-time operational feedback through a TFT display, maintains timekeeping through a DS3231 RTC, and uses addressable RGB LEDs to visualize system states and process progression.

The firmware implements sequential process control, operator start/stop interaction, configurable stage timing, cycle statistics, and persistent settings to support repeatable operation and monitoring.

> **Project status:** Embedded control prototype. Industrial deployment requires validation of the mechanical design, electrical installation, process effectiveness, and independent safety systems.

## 1. System Overview

The system is designed to coordinate a multi-stage helmet treatment process consisting of UV treatment, water washing, sanitizer application, and forced-air drying.

An ESP32 acts as the central controller, managing process transitions and output states. A TFT display provides the operator interface, while an RTC provides date and time information. Relay outputs control the associated equipment, and RGB LED animations provide visual indication of operating states.

### Key capabilities

- Sequential execution of four configured process stages
- Relay-based control of treatment equipment
- TFT-based status and process information
- RTC-based timekeeping
- Configurable stage durations in firmware
- Operator start/stop interface
- Persistent settings and cycle statistics
- RGB status indication and buzzer feedback
- Firmware-level emergency-stop handling

## 2. System Architecture

```text
             ┌──────────────────────┐
             │    Operator Input    │
             │    Start / Stop      │
             └──────────┬───────────┘
                        │
                        ▼
             ┌──────────────────────┐
             │     ESP32 MCU        │
             │ Process Controller   │
             └───────┬──────────────┘
                     │
        ┌────────────┼─────────────┐
        │            │             │
        ▼            ▼             ▼
 ┌────────────┐ ┌────────────┐ ┌────────────┐
 │ TFT Display│ │ RTC DS3231 │ │ RGB LEDs & │
 │ Operator UI│ │ Timekeeping│ │   Buzzer   │
 └────────────┘ └────────────┘ └────────────┘
                     │
                     ▼
             ┌──────────────────────┐
             │   Relay Interface    │
             └──────────┬───────────┘
                        │
          ┌─────────────┼─────────────┐
          │             │             │
          ▼             ▼             ▼
      UV Stage      Water Pump    Sanitizer Stage
                        │
                        ▼
                   Drying Fan
```

*Conceptual architecture: the four treatment loads are independently controlled through the relay interface. The actual wiring, isolation, and safety interlocks must be verified against the hardware implementation.*

## 3. Hardware Configuration

| Subsystem | Component | Function |
|---|---|---|
| Main controller | ESP32 | Process logic and output coordination |
| Operator interface | ILI9341 TFT | Status, progress, and system information |
| Real-time clock | DS3231 | Date and timekeeping |
| Output interface | Four-channel relay module | Switching treatment loads |
| Status indication | WS2811-compatible addressable RGB LEDs | Operating-state visualization |
| Operator input | Push button | Start/stop interaction |
| Audio indication | Buzzer | Audible status feedback |
| Treatment equipment | UV source, pump, sanitizer mechanism, fan | Configured process stages |
| Non-volatile storage | ESP32 Preferences and storage-related code | Retention of supported settings |

Component selection and load ratings should be finalized according to the intended installation, electrical design, and operating environment.

## 4. Process Sequence

The firmware defines four sequential stages with the following default durations.

| Stage | Process | Default duration |
|---|---|---:|
| 1 | UV treatment | 120 seconds |
| 2 | Water washing | 10 seconds |
| 3 | Sanitizer application | 180 seconds |
| 4 | Forced-air drying | 10 seconds |
| | **Total programmed cycle** | **320 seconds** |

The total programmed duration is approximately **5 minutes and 20 seconds**, excluding startup, transitions, and any additional delays.

The stage durations are software configuration values. They are not validated treatment parameters and must not be interpreted as proof of disinfection effectiveness.

### Operating workflow

1. Initialize the ESP32, display, RTC, storage, relay outputs, button, and RGB LEDs.
2. Execute the startup indication sequence.
3. Wait for an operator start command.
4. Execute the configured stages in sequence.
5. Update the display and visual indicators during operation.
6. Monitor the stop input and process state.
7. Complete the cycle, update available cycle statistics, and return to the appropriate idle state.

## 5. Control and Indication

### Relay outputs

The four relay channels are assigned to:

- UV treatment
- Water pump
- Sanitizer application
- Drying fan

The firmware coordinates the outputs according to the configured stage sequence. Relay activation polarity, startup state, and load behavior must be verified on the actual hardware.

### RGB status indication

The firmware contains multiple RGB animation functions, including breathing, blinking, chase, gradient, progress, and rainbow effects.

| Color | Intended indication |
|---|---|
| Orange | UV treatment |
| Blue | Water washing |
| White | Sanitizer application |
| Green | Drying or ready state |
| Red | Warning or error indication |
| Yellow | Warning or cancellation indication |

These are intended status meanings; the exact indication should be verified against the final firmware and operating procedure.

### Operator interaction

The physical button provides start/stop interaction, including long-press handling for firmware-level stopping. The TFT and RGB indicators provide local operational feedback.

**Safety requirement:** A firmware stop command must not be the sole means of isolating hazardous equipment.

## 6. ESP32 Pin Assignment

The following pin map is based on the project firmware.

| Signal | ESP32 GPIO |
|---|---:|
| TFT chip select | GPIO 15 |
| TFT data/command | GPIO 2 |
| TFT reset | GPIO 4 |
| TFT clock (SCLK) | GPIO 18 |
| TFT data (MOSI) | GPIO 23 |
| TFT data (MISO) | GPIO 19 |
| Operator button | GPIO 27 |
| RGB LED data | GPIO 14 |
| UV relay | GPIO 16 |
| Water pump relay | GPIO 17 |
| Sanitizer relay | GPIO 5 |
| Drying fan relay | GPIO 13 |
| RTC SDA | GPIO 21 |
| RTC SCL | GPIO 22 |

GPIO 5 is an ESP32 strapping pin. Confirm the attached relay circuitry does not interfere with booting; consider a suitable alternative GPIO if necessary. Verify all assignments against the actual PCB and wiring before commissioning.

## 7. Software Architecture

The firmware is developed for the Arduino framework on the ESP32.

| Software component | Responsibility |
|---|---|
| Process-control logic | Stage sequencing and state transitions |
| Relay control | Switching configured process loads |
| TFT interface | Operator status and progress display |
| RTC interface | Real-time clock access |
| RGB animation logic | Visual status indication |
| Button handling | Start/stop input processing |
| Preferences/storage | Persistent configuration and supported statistics |

### Development environment

- Arduino IDE
- ESP32 Arduino board package
- Adafruit GFX Library
- Adafruit ILI9341 Library
- Adafruit NeoPixel Library
- RTClib
- ESP32 Preferences library
- EEPROM library, if required by the selected sketch

Install the required libraries using Arduino IDE Library Manager and confirm compatibility with the selected ESP32 board package.

## 8. Installation and Commissioning

1. Open the final firmware in Arduino IDE.
2. Install the required libraries.
3. Verify the board model, GPIO assignments, and display configuration.
4. Confirm RTC communication and timekeeping.
5. Test RGB LEDs and the buzzer independently.
6. Test each relay channel with the hazardous loads disconnected.
7. Verify relay polarity and ensure all outputs enter a safe state during startup and reset.
8. Test each stage duration and sequence transition.
9. Test stop behavior, including interruptions during every stage.
10. Validate power integrity, electrical isolation, enclosure protection, and thermal behavior before connecting the complete system.

Commissioning should be documented with test results, identified faults, corrective actions, and approval criteria appropriate to the intended installation.

## 9. Safety Engineering Requirements

The system combines electronics, liquids, electrical switching, and potentially hazardous UV radiation. A production installation requires independent safety provisions.

### UV protection

- Use a fully enclosed and appropriately shielded UV treatment chamber.
- Install a suitable door interlock that prevents UV operation when the enclosure is open.
- Provide independent protection against accidental UV exposure.
- Validate UV wavelength, exposure, material compatibility, and treatment effectiveness for the intended application.

### Electrical and fluid protection

- Use correctly rated relays, protective devices, isolated interfaces, and power supplies.
- Keep low-voltage control electronics protected from water and sanitizer.
- Provide suitable wiring, fusing, strain relief, enclosure protection, and grounding where applicable.
- Verify pump and fan ratings, switching loads, and relay contact ratings.
- Provide an independent emergency disconnect and appropriate hardware safety interlocks.

### Process validation

The configured stage timings alone do not establish sanitization or disinfection efficacy. Validate the complete process through appropriate testing and documented acceptance criteria before making hygiene or disinfection performance claims.

## 10. Current Scope and Limitations

The firmware provides embedded process sequencing, local status indication, relay control, and operator interaction.

The following capabilities should be independently verified or developed before industrial use:

- Independent door-interlock and emergency-stop circuits
- Fault detection for relay outputs and connected equipment
- Detection of pump, fan, or fluid-delivery failures
- Process parameter monitoring and alarm handling
- Power-loss recovery and interrupted-cycle management
- Event logs and traceable cycle records
- Access control and operator authorization
- Verification of treatment effectiveness
- Formal electrical, mechanical, and functional safety assessment

Persistent settings and cycle statistics should not be treated as tamper-proof or audit-grade records without additional design and validation.

## 11. Future Development

Potential engineering improvements include:

- Industrial HMI or touchscreen interface
- Temperature, humidity, and process-condition monitoring
- Fault diagnostics and maintenance alerts
- Cycle history with timestamps
- Network-based monitoring and reporting
- Protected configuration and operator access
- PCB redesign and serviceable enclosure
- Independent safety controller and interlock architecture
- Documented verification and validation procedures

## 12. Project Classification

**Domain:** Embedded Systems and Industrial Automation  
**Controller:** ESP32  
**Programming Environment:** Arduino Framework  
**Control Method:** Sequential relay-based process control  
**Operator Interface:** TFT display and physical button  
**Status:** Embedded control prototype requiring hardware validation and safety qualification

## Author

**Sudhev A Arappuzhakkal**  
Electronics Engineering | Embedded Systems | Industrial Automation | IoT

Developing embedded control systems and practical electronics solutions that integrate hardware, firmware, and automation.

---

*This project demonstrates an approach to automated process control. Industrial suitability, regulatory compliance, and sanitization performance must be established through independent engineering validation.*
