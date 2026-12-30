#include <Arduino.h>

constexpr uint8_t MODE = 1;

// Налаштування
constexpr uint8_t BUTTON = 16;
constexpr uint32_t DEBOUNCE_MS = 50;
constexpr uint32_t STABLE_MS = 20;
constexpr uint32_t POLL_MS = 5;

// Лічильники
volatile uint32_t irqCounter = 0;
uint32_t pressCounter = 0;

volatile bool buttonEvent = false;

portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

// Черга часових міток для завдання 2
volatile uint32_t timestamps[128];
volatile uint8_t head = 0;
volatile uint8_t tail = 0;
volatile uint32_t lost = 0;

// Машина станів
enum class ButtonState {
    Released,
    CheckPress,
    Pressed,
    CheckRelease
};

ButtonState state = ButtonState::Released;

uint32_t stateTime = 0;
uint32_t lastPoll = 0;

// ========================================
// ОБРОБНИК ПЕРЕРИВАННЯ
// ========================================

void IRAM_ATTR onButton() {

    portENTER_CRITICAL_ISR(&mux);

    if (MODE == 3) {
        buttonEvent = true;
    }
    else {
        irqCounter++;

        if (MODE == 2) {

            uint8_t next = (head + 1) % 128;

            if (next != tail) {
                timestamps[head] = micros();
                head = next;
            }
            else {
                lost++;
            }
        }
    }

    portEXIT_CRITICAL_ISR(&mux);
}

// ========================================
// ЗАВДАННЯ 1 — БЕЗ DEBOUNCE
// ========================================

void task1() {

    portENTER_CRITICAL(&mux);
    pressCounter = irqCounter;
    portEXIT_CRITICAL(&mux);
}

// ========================================
// ЗАВДАННЯ 2 — TIME-BASED
// ========================================

void task2() {

    static uint32_t lastInterrupt = 0;
    static bool firstInterrupt = true;

    while (true) {

        portENTER_CRITICAL(&mux);

        if (head == tail) {
            portEXIT_CRITICAL(&mux);
            break;
        }

        uint32_t current = timestamps[tail];
        tail = (tail + 1) % 128;

        portEXIT_CRITICAL(&mux);

        if (firstInterrupt ||
            current - lastInterrupt >= DEBOUNCE_MS * 1000UL) {

            pressCounter++;
        }

        lastInterrupt = current;
        firstInterrupt = false;
    }
}

// ========================================
// МАШИНА СТАНІВ ДЛЯ ЗАВДАНЬ 3 І 4
// ========================================

void updateButton(uint32_t now) {

    bool pressed = digitalRead(BUTTON) == LOW;

    switch (state) {

        case ButtonState::Released:

            if (pressed) {
                state = ButtonState::CheckPress;
                stateTime = now;
            }
            break;

        case ButtonState::CheckPress:

            if (!pressed) {
                state = ButtonState::Released;
            }
            else if (now - stateTime >= STABLE_MS) {

                pressCounter++;
                state = ButtonState::Pressed;
            }
            break;

        case ButtonState::Pressed:

            if (!pressed) {
                state = ButtonState::CheckRelease;
                stateTime = now;
            }
            break;

        case ButtonState::CheckRelease:

            if (pressed) {
                state = ButtonState::Pressed;
            }
            else if (now - stateTime >= STABLE_MS) {

                state = ButtonState::Released;
            }
            break;
    }
}

// ========================================
// ЗАВДАННЯ 3 — STATE-BASED
// ========================================

void task3(uint32_t now) {

    portENTER_CRITICAL(&mux);

    bool event = buttonEvent;
    buttonEvent = false;

    portEXIT_CRITICAL(&mux);

    if (event || state != ButtonState::Released) {

        updateButton(now);
    }
}

// ========================================
// ЗАВДАННЯ 4 — POLLING
// ========================================

void task4(uint32_t now) {

    if (now - lastPoll >= POLL_MS) {

        lastPoll = now;

        updateButton(now);
    }
}

// ========================================
// ВИВЕДЕННЯ РЕЗУЛЬТАТУ
// ========================================

void printResult(uint32_t now) {

    static uint32_t lastPrint = 0;

    if (now - lastPrint < 250) {
        return;
    }

    lastPrint = now;

    portENTER_CRITICAL(&mux);

    uint32_t irq = irqCounter;
    uint32_t dropped = lost;

    portEXIT_CRITICAL(&mux);

    Serial.print("MODE: ");
    Serial.print(MODE);

    Serial.print(" | BUTTON: ");
    Serial.print(digitalRead(BUTTON) == LOW
                 ? "PRESSED" : "RELEASED");

    if (MODE == 1 || MODE == 2) {

        Serial.print(" | IRQ: ");
        Serial.print(irq);
    }

    Serial.print(" | COUNT: ");
    Serial.print(pressCounter);

    if (MODE == 2) {

        Serial.print(" | LOST: ");
        Serial.print(dropped);
    }

    Serial.println();
}

// ========================================
// ІНІЦІАЛІЗАЦІЯ
// ========================================

void setup() {

    Serial.begin(115200);

    // Зовнішній резистор Pull-up 10 кОм
    pinMode(BUTTON, INPUT);

    // У режимі Polling переривання відсутні
    if (MODE != 4) {

        attachInterrupt(
            digitalPinToInterrupt(BUTTON),
            onButton,
            FALLING
        );
    }

    Serial.println("================================");
    Serial.println(" ESP32-S3 BUTTON DEBOUNCE TEST ");
    Serial.println("================================");
    Serial.print("MODE: ");
    Serial.println(MODE);
}

// ========================================
// ГОЛОВНИЙ ЦИКЛ SUPERLOOP
// ========================================

void loop() {

    uint32_t now = millis();

    switch (MODE) {

        case 1:
            task1();
            break;

        case 2:
            task2();
            break;

        case 3:
            task3(now);
            break;

        case 4:
            task4(now);
            break;
    }

    printResult(now);
}
