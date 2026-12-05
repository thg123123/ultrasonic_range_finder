//-----------------------------------------------------------------------------
// EEL3926 Junior Design - Range Finder Prototype (Lab 8, Step 3.13)
// MSP430G2553 on MSP-EXP430G2ET + breadboard
//
// Pin map (from schematic):
//   P1.0  ADC input   (potentiometer wiper, INCH_0)
//   P1.1  ADC LED     (PWM dimmable LED, 10k bias)
//   P1.6  I2C SCL     (LCD)   <-- remove dev-board P1.6 LED jumper
//   P1.7  I2C SDA     (LCD)
//   P2.0  FETGATE     (BS170 gate -> blink LED)
//   P2.1  Echo        (HC-SR04 echo through 510R/1k divider)
//   P1.2  Trigger     (HC-SR04 trig; pulsed by Trigger_P1_2() below because
//                      the library's Ultrasonic_Trigger() only drives Port 2)
//
// Remove the dev-board P1.0 and P1.6 LED jumpers.
//
// Every 500 ms:
//   * blink LED toggles (500 ms on / 500 ms off)
//   * pot read with ADC_Read(), Duty = 0..100 -> PWM LED brightness
//   * LCD line 1: "Junior Design"
//   * LCD line 2: distance in mm and inches (1 decimal), Duty % at the end
//-----------------------------------------------------------------------------
#include "msp430.h"
#include "stdio.h"
#include "Junior_Design.h"

#define FET_GATE        BIT0        // Port 2 bit 0 drives the BS170 gate
#define TRIG_PIN        BIT2        // Port 1 bit 2 -> HC-SR04 TRIG

#define LCD_LINE1       0x00
#define LCD_LINE2       0x40
#define DIST_FIELD_LEN  12          // columns 0-11 of line 2: distance
#define LCD_WIDTH       16

// Loop timing: Delay_Timer(DELAYT_100ms) for the sensor + this delay = 500 ms.
// Work done between the two delays (LCD writes) must take < 400 ms.
#define LOOP_REMAINING_DELAY  (4 * DELAYT_100ms)

// Echo counts are 10 us each; HC-SR04 max range ~4 m = ~2350 counts
#define MAX_VALID_COUNTS      2500

static unsigned int  ADC_Result;
static unsigned long d1;            // echo time in 10 us counts
static unsigned long tenths_in;     // distance in 0.1 inch
static int           d_1, d_10;     // integer / first fractional digit (inches)
static int           mm;
static char          Data[]  = "Junior Design    ";   // padded to 16 chars
static char          Data2[32];

// Pad a string with spaces to 'width' characters (and clip to 'width')
// 10 us trigger pulse on P1.2. Does the same bookkeeping as the library's
// Ultrasonic_Trigger() so the echo ISRs in the header work unchanged.
// Interrupts are off during the pulse so the PWM ISR cannot do a
// read-modify-write on P1OUT in the middle of it.
static void Trigger_P1_2(void)
{
    _disable_interrupt();
    P1OUT |= TRIG_PIN;
    Delay(2);                       // ~10 us
    P1OUT &= ~TRIG_PIN;
    Trigger1 = 1;                   // arm rising-edge capture in Port_2 ISR
    State_1  = 0;
    Counter  = 0;
    _enable_interrupt();
}

static void Pad(char *s, int len, int width)
{
    while (len < width) s[len++] = ' ';
    s[width] = '\0';
}

void main(void)
{
    int len;

    Init_HW();                      // clock 8 MHz, I2C, timers, ADC, echo/trigger GPIO
    LCD_Initialize();

    // Init_HW() overwrites P2DIR/P2OUT, so set up the MOSFET pin afterwards
    P2DIR |= FET_GATE;
    P2OUT &= ~FET_GATE;

    // Init_HW() also overwrites P1DIR, so set the trigger pin afterwards
    P1DIR |= TRIG_PIN;
    P1OUT &= ~TRIG_PIN;

    LCD_CLRscreen();

    while (1)
    {
        // ---- start ultrasonic measurement (echo returns while we wait) ----
        Trigger_P1_2();
        Delay_Timer(DELAYT_100ms);              // wait >= 60 ms for the echo

        // ---- blink LED through the MOSFET ----
        P2OUT ^= FET_GATE;

        // ---- potentiometer -> PWM duty cycle (0..100) ----
        ADC_Result = ADC_Read();
        Duty = ((unsigned long)ADC_Result * 100UL) / 1023UL;

        // ---- ultrasonic result ----
        d1 = Ultrasonic_Echo_Read();            // each count = 10 us

        // ---- LCD line 1 ----
        LCD_Cursor_Postion(LCD_LINE1);
        LCD_String(Data);

        // ---- LCD line 2: distance ----
        LCD_Cursor_Postion(LCD_LINE2);
        LCD_Cursor_On_No_Blink();
        if (d1 == 0 || d1 > MAX_VALID_COUNTS)
        {
            len = sprintf(Data2, "Out of range");
        }
        else
        {
            mm        = (int)((d1 * 17UL) / 10UL);          // 1.7 mm per count
            tenths_in = (d1 * 66929UL) / 100000UL;          // 0.066929 in/count, x10
            d_1       = (int)(tenths_in / 10UL);
            d_10      = (int)(tenths_in % 10UL);
            len = sprintf(Data2, "%dmm %d.%din", mm, d_1, d_10);
        }
        Pad(Data2, len, DIST_FIELD_LEN);
        LCD_String(Data2);

        // ---- LCD line 2: duty cycle in a fixed 4-character field (cols 12-15) ----
        // Always rewrite all 4 columns so leftover digits from "100%" are erased.
        len = sprintf(Data2, "%d%%", (int)Duty);
        {
            char Duty_Str[5] = "    ";
            int i;
            for (i = 0; i < len; i++)
                Duty_Str[4 - len + i] = Data2[i];   // right-align
            LCD_Cursor_Postion(LCD_LINE2 + (LCD_WIDTH - 4));
            LCD_String(Duty_Str);
        }

        // ---- finish the 500 ms loop ----
        Delay_Timer(LOOP_REMAINING_DELAY);
    }
}
