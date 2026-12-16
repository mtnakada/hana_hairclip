#include <Arduino.h>
#include <TFT_eSPI.h>
#include <SPI.h>
#include "WiFi.h"
#include <Wire.h>
#include "Button2.h"
#include <esp_adc_cal.h>
#include "bmp.h"

#include "driver/rtc_io.h"



// TFT Pins has been set in the TFT_eSPI library in the User Setup file TTGO_T_Display.h
// #define TFT_MOSI            19
// #define TFT_SCLK            18
// #define TFT_CS              5
// #define TFT_DC              16
// #define TFT_RST             23
// #define TFT_BL              4   // Display backlight control pin


#define ADC_EN              14  //ADC_EN is the ADC detection enable port
#define ADC_PIN             34
#define BUTTON_1            35
#define BUTTON_2            0

TFT_eSPI tft = TFT_eSPI(135, 240); // Invoke custom library
Button2 btn1(BUTTON_1);
Button2 btn2(BUTTON_2);

char buff[512];
int vref = 1100;
int btnCick = false;

//! Long time delay, it is recommended to use shallow sleep, which can effectively reduce the current consumption
void espDelay(int ms)
{
    esp_sleep_enable_timer_wakeup(ms * 1000);
    esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
    esp_light_sleep_start();
}

void 
showVoltage()
{
    static uint64_t timeStamp = 0;
    if (millis() - timeStamp > 1000) {
        timeStamp = millis();
        uint16_t v = analogRead(ADC_PIN);
        float battery_voltage = ((float)v / 4095.0) * 2.0 * 3.3 * (vref / 1000.0);
        String voltage = "Voltage :" + String(battery_voltage) + "V";
        Serial.println(voltage);
        tft.fillScreen(TFT_BLACK);
        tft.setTextDatum(MC_DATUM);
        tft.setTextColor(TFT_WHITE, TFT_BLACK);
        tft.setTextSize(2);
        tft.drawString(voltage,  tft.width() / 2, tft.height() / 2 );
    }
}

struct DisplayMode {
    const char* text;
    bool animated;
    uint8_t rotation;     // 0 & 2 = Portrait (135x240), 1 & 3 = Landscape (240x135)
    uint8_t datum;        // Text datum for positioning text on the screen
    uint16_t textColor;
    uint16_t bgColor;
    uint8_t textSize;     // Integer scale factor (1, 2, 3, 4...)
    uint16_t textLocX;

};

const DisplayMode modes[] = {
    // text,        animated, rotation, datum,      textColor,    bgColor,    textSize,   textLocX
    { "thinking",   true,     3,        ML_DATUM,    TFT_BLACK,    TFT_PINK,  3,        0},
    { ":3",         false,    4,        MC_DATUM,    TFT_BLACK,    TFT_PINK,  7,        static_cast<uint16_t>(tft.width() / 2)},
    { "gotta fart", false,    3,        MC_DATUM,    TFT_BLACK,    TFT_PINK,  3,        static_cast<uint16_t>(tft.height() / 2)},
    { "meow",       false,    3,        MC_DATUM,    TFT_BLACK,    TFT_PINK,  7,        static_cast<uint16_t>(tft.height() / 2)},
};

const uint8_t NUM_MODES = sizeof(modes) / sizeof(modes[0]);
uint8_t currentMode = 0;
bool modeChanged = true;

void button_init()
{
    btn1.setLongClickHandler([](Button2 & b) {
        btnCick = false;
        int r = digitalRead(TFT_BL);
        tft.fillScreen(TFT_BLACK);
        tft.setTextColor(TFT_GREEN, TFT_BLACK);
        tft.setTextDatum(MC_DATUM);
        tft.setTextSize(1);
        tft.drawString("Press again to wake up",  tft.width() / 2, tft.height() / 2 );
        espDelay(3000);
        digitalWrite(TFT_BL, !r);

        tft.writecommand(TFT_DISPOFF);
        tft.writecommand(TFT_SLPIN);
        //After using light sleep, you need to disable timer wake, because here use external IO port to wake up
        esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_TIMER);
        // esp_sleep_enable_ext1_wakeup(GPIO_SEL_35, ESP_EXT1_WAKEUP_ALL_LOW);
        rtc_gpio_init(GPIO_NUM_14);
        rtc_gpio_set_direction(GPIO_NUM_14, RTC_GPIO_MODE_OUTPUT_ONLY);
        rtc_gpio_set_level(GPIO_NUM_14, 1);
        delay(500); 
        esp_sleep_enable_ext0_wakeup(GPIO_NUM_35, 0);
        delay(200);
        esp_deep_sleep_start();
    });
    btn1.setPressedHandler([](Button2 & b) {
        Serial.println("Detect Voltage..");
        btnCick = true;
    });

    btn2.setPressedHandler([](Button2 & b) {
        btnCick = false;
        currentMode = (currentMode + 1) % NUM_MODES;
        modeChanged = true;
        Serial.printf("Switched to mode %d: %s\n", currentMode, modes[currentMode].text);
    });
}

void button_loop()
{
    btn1.loop();
    btn2.loop();
}

void setup()
{
    Serial.begin(115200);
    Serial.println("Start");

    /*
    ADC_EN is the ADC detection enable port
    If the USB port is used for power supply, it is turned on by default.
    If it is powered by battery, it needs to be set to high level
    */
    pinMode(ADC_EN, OUTPUT);
    digitalWrite(ADC_EN, HIGH);

    tft.init();
    
    /*
    if (TFT_BL > 0) {                           // TFT_BL has been set in the TFT_eSPI library in the User Setup file TTGO_T_Display.h
        pinMode(TFT_BL, OUTPUT);                // Set backlight pin to output mode
        digitalWrite(TFT_BL, TFT_BACKLIGHT_ON); // Turn backlight on. TFT_BACKLIGHT_ON has been set in the TFT_eSPI library in the User Setup file TTGO_T_Display.h
    }
    */

    tft.setSwapBytes(true);

    button_init();

    esp_adc_cal_characteristics_t adc_chars;
    esp_adc_cal_value_t val_type = esp_adc_cal_characterize(ADC_UNIT_1, ADC_ATTEN_DB_11, ADC_WIDTH_BIT_12, 1100, &adc_chars);    //Check type of calibration value used to characterize ADC
    if (val_type == ESP_ADC_CAL_VAL_EFUSE_VREF) {
        Serial.printf("eFuse Vref:%u mV", adc_chars.vref);
        vref = adc_chars.vref;
    } else if (val_type == ESP_ADC_CAL_VAL_EFUSE_TP) {
        Serial.printf("Two Point --> coeff_a:%umV coeff_b:%umV\n", adc_chars.coeff_a, adc_chars.coeff_b);
    } else {
        Serial.println("Default Vref: 1100mV");
    }

    tft.fillScreen(TFT_PINK);
    tft.setTextDatum(ML_DATUM);
    tft.setRotation(3);
    tft.setTextSize(3);
    tft.setTextColor(TFT_BLACK, TFT_PINK);
}

void loop()
{
    button_loop();

    if (btnCick) {
        showVoltage();
        modeChanged = true; // Re-apply active mode's rotation & colors when returning
        return;
    }

    static unsigned long lastAnimTime = 0;
    static uint8_t animStep = 0;

    const DisplayMode& m = modes[currentMode];

    // Apply layout, colors, and full-screen clear only when switching modes
    if (modeChanged) {
        animStep = 0;
        tft.setRotation(m.rotation);
        tft.setTextDatum(m.datum);
        tft.setTextSize(m.textSize);
        tft.setTextColor(m.textColor, m.bgColor);
        tft.fillScreen(m.bgColor);
    }

    // Redraw immediately on mode change, or every 1000ms if animated
    if (modeChanged || (m.animated && (millis() - lastAnimTime >= 1000))) {
        modeChanged = false;
        lastAnimTime = millis();

        tft.setTextPadding(tft.width());

        String textToDraw = m.text;

        if (m.animated) {
            if (animStep == 0) textToDraw += ".";
            else if (animStep == 1) textToDraw += ". .";
            else if (animStep == 2) textToDraw += ". . .";

            animStep = (animStep + 1) % 3;
        }

        tft.drawString(textToDraw, m.textLocX, tft.height() / 2);
    }
}