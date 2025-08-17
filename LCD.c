#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include "library.h"

#define LEDPort ____
#define KbdPort ____
#define LCDPort ____

unsigned char ProcKey();
unsigned char ScanKey();

const unsigned char ScanTable[12] =
{
    /* 0 1 2 3 */
    0x__, 0x__, 0x__, 0x__,
    /* 4 5 6 7 */
    0x__, 0x__, 0x__, 0x__,
    /* 8 9 * # */
    0x__, 0x__, 0x__, 0x__
};

const unsigned char Bin2LED[] =
{
    /* 0 1 2 3 */
    0x__, 0x__, 0x__, 0x__,
    /* 4 5 6 7*/
    0x__, 0x__, 0x__, 0x__,
    /* 8 9 A B*/
    0x__, 0x__, 0x__, 0x__
};

unsigned char ScanCode;

#define Col7Lo ____ // column 7 scan
#define Col6Lo ____ // column 6 scan
#define Col5Lo ____ // column 5 scan
#define Col4Lo ____ // column 4 scan

static void initlcd();
static void lcd_writecmd(char cmd);
static void LCDprint(char *sptr);
static void lcddata(unsigned char cmd);

int main(int argc, char *argv[])
{
    CM3DeviceInit();
    initlcd();

    lcd_writecmd(0x80);
    LCDprint("LCD Lab");
    lcd_writecmd(0xC0);
    LCDprint("12345678");

    while (1)
    {
        unsigned char i, ii;
        i = ScanKey();
        if (i != 0xFF)
        {
            if (i > 0x39)
                ii = i - 0x37;
            else
                ii = i - 0x30;

            lcddata(i);
            CM3_outport(LEDPort, Bin2LED[ii]);
            usleep(300000);
        }
    }

    CM3DeviceDeInit();
}

static void initlcd(void)
{
    usleep(20000);
    lcd_writecmd(0x30);
    usleep(20000);
    lcd_writecmd(0x30);
    usleep(20000);
    lcd_writecmd(0x30);
    lcd_writecmd(0x__); // 4 bit mode
    lcd_writecmd(0x__); // 2 line 5*7 dots
    lcd_writecmd(0x__); // clear screen
    lcd_writecmd(0x__); // display on, cursor off
    lcd_writecmd(0x__); // increment cursor
    lcd_writecmd(0x80);
}

static void lcd_writecmd(char cmd)
{
    char data;

    data = (cmd & 0xF0);
    CM3_outport(LCDPort, data | 0x04);
    usleep(10);
    CM3_outport(LCDPort, data);
    usleep(200);

    data = (cmd & 0x0F) << 4;
    CM3_outport(LCDPort, data | 0x04);
    usleep(10);
    CM3_outport(LCDPort, data);
    usleep(2000);
}

static void LCDprint(char *sptr)
{
    while (*sptr != 0)
    {
        lcddata(*sptr);
        ++sptr;
    }
}

static void lcddata(unsigned char cmd)
{
    char data;

    data = (cmd & 0xF0);
    CM3_outport(LCDPort, data | 0x05);
    usleep(10);
    CM3_outport(LCDPort, data);
    usleep(200);

    data = (cmd & 0x0F) << 4;
    CM3_outport(LCDPort, data | 0x05);
    usleep(10);
    CM3_outport(LCDPort, data);
    usleep(2000);
}

/*----------- Keypad Functions --------------*/
unsigned char ScanKey()
{
    CM3_outport(KbdPort, Col7Lo);
    ScanCode = CM3_inport(KbdPort);
    ScanCode |= 0x0F;
    ScanCode &= Col7Lo;
    if (ScanCode != Col7Lo)
        return ProcKey();

    CM3_outport(KbdPort, Col6Lo);
    ScanCode = CM3_inport(KbdPort);
    ScanCode |= 0x0F;
    ScanCode &= Col6Lo;
    if (ScanCode != Col6Lo)
        return ProcKey();

    CM3_outport(KbdPort, Col5Lo);
    ScanCode = CM3_inport(KbdPort);
    ScanCode |= 0x0F;
    ScanCode &= Col5Lo;
    if (ScanCode != Col5Lo)
        return ProcKey();

    CM3_outport(KbdPort, Col4Lo);
    ScanCode = CM3_inport(KbdPort);
    ScanCode |= 0x0F;
    ScanCode &= Col4Lo;
    if (ScanCode != Col4Lo)
        return ProcKey();

    return 0xFF;
}

unsigned char ProcKey()
{
    unsigned char j;
    for (j = 0; j <= 12; j++)
    {
        if (ScanCode == ScanTable[j])
        {
            if (j > 9)
                j = j + 0x37;
            else
                j = j + 0x30;
            return j;
        }
    }

    if (j == 12)
        return 0xFF;

    return 0;
}
