/********************************/
/*    Simple Single-Thread Lab  */
/********************************/

#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <signal.h>
#include "library.h"

#define LEDPort 0x32 /* LED port */
#define LCDPort 0x33 /* LCD port */
#define KbdPort 0x34 /* keyboard port */
#define SMPort 0x31  // stepper motor port
#define NumSteps 200
#define PtableLen 4

// Simple state machine
typedef enum
{
    STATE_MENU,
    STATE_SNACK_PAGE
} AppState;

typedef struct
{
    AppState currentState;
    int selectedItem;
    float accumulatedTotal;
    int accumulatedQty;
} AppContext;

unsigned char Ptable[] = {0x01, 0x02, 0x04, 0x08};

// Function prototypes
unsigned char ProcKey();
unsigned char ScanKey();
unsigned char GetKeyWithDebounce();
void StartStepperMotor(int rotations);
void ShowMenu(void);
void ShowSnackPage(int item);
void ManageStock(int item);
void ConfirmPurchase(int item, int qty);
void HandleSnackPageInput(unsigned char key);
void ProcessPayment(int item, int qty);
void ShowImage(const char *path);
void LCDClearAndPrint(const char *line1, const char *line2);
void PlaySimpleSound(const char *filename);
void resetTransaction(void);
static void initlcd();
static void lcd_writecmd(char cmd);
static void LCDprint(char *sptr);
static void lcddata(unsigned char cmd);

// Global variables (simplified)
AppContext appContext = {STATE_MENU, 0, 0.0, 0};
volatile int exit_program = 0;

// Snack data
const char *snackNames[6] = {"KitKat", "Pringles", "Skittles", "M&M's", "Oreos", "Yupi"};
const char *imageFiles[6] = {
    "/tmp/kitkat.jpg", "/tmp/pringles.jpg", "/tmp/skittles.jpg",
    "/tmp/mms.jpg", "/tmp/oreos.jpg", "/tmp/yupi.jpg"};
float snackPrices[6] = {1.5, 2.0, 1.8, 2.0, 1.2, 1.5};
int stock[6] = {9, 9, 9, 9, 9, 9};

// Keypad tables
const unsigned char ScanTable[12] = {
    0xB7, 0x7E, 0xBE, 0xDE,
    0x7D, 0xBD, 0xDD, 0x7B,
    0xBB, 0xDB, 0x77, 0xD7};

const unsigned char Bin2LED[] = {
    0x40, 0x79, 0x24, 0x30, 0x19, 0x12, 0x02, 0x78, 0x00, 0x18, 0x08, 0x03};

unsigned char ScanCode;

#define Col7Lo 0xF7
#define Col6Lo 0xFB
#define Col5Lo 0xFD
#define Col4Lo 0xFE

int main(int argc, char *argv[])
{
    system("killall pqiv");

    // Initialize hardware
    CM3DeviceInit();
    CM3PortInit(5);
    usleep(100000);

    // Initialize LCD
    initlcd();
    usleep(100000);

    // Test display
    LCDClearAndPrint("System Ready", "Starting...");
    usleep(1000000);

    ShowMenu();

    // Main loop - completely single threaded
    while (!exit_program)
    {
        // Get key input with debouncing
        unsigned char key = GetKeyWithDebounce();

        if (key != 0xFF)
        {
            PlaySimpleSound("/tmp/button.raw");

            // Update LED display
            unsigned char i = key;
            if (i > 0x39)
                i -= 0x37;
            else
                i -= 0x30;
            if (i < 12)
                CM3_outport(LEDPort, Bin2LED[i]);

            // Handle key based on current state
            switch (appContext.currentState)
            {
            case STATE_MENU:
                if (key >= '1' && key <= '6')
                {
                    int item = key - '1';
                    appContext.selectedItem = item;
                    appContext.currentState = STATE_SNACK_PAGE;
                    PlaySimpleSound("/tmp/select.raw");
                    ShowSnackPage(item);
                }
                else if (key == '#')
                {
                    resetTransaction();
                    ShowMenu();
                }
                break;

            case STATE_SNACK_PAGE:
                HandleSnackPageInput(key);
                break;
            }
        }

        usleep(50000); // 50ms main loop delay
    }

    // Cleanup
    CM3DeviceDeInit();
    return 0;
}

void HandleSnackPageInput(unsigned char key)
{
    int item = appContext.selectedItem;

    if (key >= '1' && key <= '9') // Direct quantity entry
    {
        int qty = key - '0';
        if (qty > stock[item])
        {
            PlaySimpleSound("/tmp/error.raw");
            LCDClearAndPrint("No stock!", "Press any key");
            while (GetKeyWithDebounce() == 0xFF)
            {
                usleep(100000);
            }
            ShowMenu();
            appContext.currentState = STATE_MENU;
            return;
        }
        PlaySimpleSound("/tmp/select.raw");
        ConfirmPurchase(item, qty);
    }
    else if (key == '0') // Check/manage stock directly
    {
        PlaySimpleSound("/tmp/select.raw");
        ManageStock(item);
    }
    else if (key == '#') // Go back
    {
        appContext.currentState = STATE_MENU;
        ShowMenu();
    }
    else if (key == '*') // Hidden stock management
    {
        PlaySimpleSound("/tmp/select.raw");
        ManageStock(item);
    }
}

unsigned char GetKeyWithDebounce()
{
    static unsigned char lastKey = 0xFF;
    static clock_t lastKeyTime = 0;

    unsigned char key = ScanKey();

    if (key != 0xFF && key != lastKey)
    {
        clock_t now = clock();

        // Simple debounce - require 100ms between different key presses
        if (now - lastKeyTime > CLOCKS_PER_SEC / 10)
        {
            lastKey = key;
            lastKeyTime = now;
            return key;
        }
    }
    else if (key == 0xFF)
    {
        lastKey = 0xFF;
    }

    return 0xFF; // No valid key
}

void resetTransaction(void)
{
    appContext.accumulatedTotal = 0.0;
    appContext.accumulatedQty = 0;
    appContext.currentState = STATE_MENU;
}

void PlaySimpleSound(const char *filename)
{
    // Simplified sound - just play file once without threading
    FILE *ptr = fopen(filename, "rb");
    if (ptr != NULL)
    {
        unsigned char buffer;
        int count = 0;
        // Play only a portion to avoid blocking too long
        while (fread(&buffer, 1, 1, ptr) > 0 && count < 1000)
        {
            CM3PortWrite(5, buffer);
            usleep(125);
            count++;
        }
        fclose(ptr);
    }
}

void LCDClearAndPrint(const char *line1, const char *line2)
{
    lcd_writecmd(0x01); // Clear
    usleep(5000);       // Longer delay after clear
    lcd_writecmd(0x80); // First line
    usleep(100);
    LCDprint((char *)line1);
    if (line2)
    {
        lcd_writecmd(0xC0); // Second line
        usleep(100);
        LCDprint((char *)line2);
    }
}
void ShowMenu(void)
{
    killall_pqiv();
    ShowImage("/tmp/menu.jpg");
    LCDClearAndPrint("Select snack 1-6", "#:Back");
}

void ShowImage(const char *path)
{
    char cmd[256];
    const char *ext = strrchr(path, '.');

    if (ext && (strcasecmp(ext, ".gif") == 0)) {
        // For GIFs - play for 5 seconds then kill
        snprintf(cmd, sizeof(cmd), "DISPLAY=:0.0 pqiv -f %s &", path);
        system(cmd);
        sleep(5);
        system("killall pqiv");
    } else {
        // For static images - normal pqiv
        snprintf(cmd, sizeof(cmd), "DISPLAY=:0.0 pqiv -f %s &", path);
        system(cmd);
    }
}

void ShowSnackPage(int item)
{
    ShowImage(imageFiles[item]);

    char msg[17];
    sprintf(msg, "%s $%.2f", snackNames[item], snackPrices[item]);
    LCDClearAndPrint(msg, "1-9:Qty 0:Stock #:X");
}

void ManageStock(int item)
{
    ShowImage("/tmp/stock.jpg");

    while (1)
    {
        char msg[17];
        sprintf(msg, "%s Stock:%d", snackNames[item], stock[item]);
        LCDClearAndPrint(msg, "*:Restock #:Back");

        unsigned char k = 0xFF;
        while (k == 0xFF)
        {
            k = GetKeyWithDebounce();
            if (k != 0xFF)
            {
                PlaySimpleSound("/tmp/button.raw");
            }
            usleep(100000);
        }

        if (k == '*')
        {
            PlaySimpleSound("/tmp/select.raw");
            stock[item] = 9;
        }
        else if (k == '#')
        {
            ShowSnackPage(item);
            return;
        }
    }
}

void ConfirmPurchase(int item, int qty)
{
    ShowImage("/tmp/payment.jpg");

    // Add to accumulated totals
    appContext.accumulatedTotal += qty * snackPrices[item];
    appContext.accumulatedQty += qty;

    char line1[17];
    sprintf(line1, "Total:$%.2f", appContext.accumulatedTotal);
    LCDClearAndPrint(line1, "*:Pay 0:More #:X");

    while (1)
    {
        unsigned char k = GetKeyWithDebounce();
        if (k != 0xFF)
        {
            PlaySimpleSound("/tmp/button.raw");
        }

        if (k == '*') // Proceed to payment
        {
            PlaySimpleSound("/tmp/payment.raw");
            ProcessPayment(item, qty);
            return;
        }
        else if (k == '0') // Continue ordering
        {
            PlaySimpleSound("/tmp/select.raw");
            ShowMenu();
            return;
        }
        else if (k == '#') // Cancel
        {
            PlaySimpleSound("/tmp/button.raw");
            resetTransaction();
            ShowMenu();
            return;
        }

        usleep(100000);
    }
}

void ProcessPayment(int item, int qty)
{
    ShowImage("/tmp/paymentselection.jpg");
    LCDClearAndPrint("Select Payment:", "1:Card 2:QR");

    while (1)
    {
        unsigned char p = GetKeyWithDebounce();
        if (p != 0xFF)
        {
            PlaySimpleSound("/tmp/button.raw");
        }

        if (p == '1' || p == '2') // Card or QR Payment
        {
            PlaySimpleSound("/tmp/payment.raw");

            if (p == '2') // QR Payment
            {
                ShowImage("/tmp/qrcode.jpg");
                LCDClearAndPrint("QR Code Shown", "0:Scanned #:Cancel");

                while (1)
                {
                    unsigned char scan_key = GetKeyWithDebounce();
                    if (scan_key != 0xFF)
                    {
                        PlaySimpleSound("/tmp/button.raw");
                    }

                    if (scan_key == '0')
                    {
                        PlaySimpleSound("/tmp/select.raw");
                        break;
                    }
                    else if (scan_key == '#')
                    {
                        resetTransaction();
                        ShowMenu();
                        return;
                    }

                    usleep(100000);
                }
            }

            // Payment processing
            ShowImage("/tmp/processing.gif");
            LCDClearAndPrint("Processing", "Payment...");
            sleep(3);

            ShowImage("/tmp/complete.jpg");
            LCDClearAndPrint("Payment OK", NULL);
            PlaySimpleSound("/tmp/success.raw");
            sleep(1);

            // Dispense
            PlaySimpleSound("/tmp/dispense.raw");
            ShowImage("/tmp/dispense.gif");
            stock[item] -= qty;
            LCDClearAndPrint("Dispensing...", NULL);

            StartStepperMotor(appContext.accumulatedQty);
            sleep(5);

            PlaySimpleSound("/tmp/thankyou.raw");
            ShowImage("/tmp/thankyou.jpg");
            sleep(3);

            // Complete transaction
            system("killall pqiv >/dev/null 2>&1");
            resetTransaction();
            ShowMenu();
            return;
        }
        else if (p == '#') // Cancel payment
        {
            PlaySimpleSound("/tmp/button.raw");
            resetTransaction();
            ShowMenu();
            return;
        }

        usleep(100000);
    }
}

void StartStepperMotor(int rotations)
{
    int i, j, k;
    printf("Dispensing %d item(s)\n", rotations);
    for (k = 0; k < rotations; k++)
    {
        i = 0;
        for (j = NumSteps; j > 0; j--)
        {
            CM3_outport(SMPort, Ptable[i]);
            usleep(10000);
            i++;
            if (i >= PtableLen)
                i = 0;
        }
    }
}

// LCD Functions - simplified without mutexes
static void initlcd(void)
{
    usleep(20000);
    lcd_writecmd(0x30);
    usleep(20000);
    lcd_writecmd(0x30);
    usleep(20000);
    lcd_writecmd(0x30);
    lcd_writecmd(0x02);
    lcd_writecmd(0x28);
    lcd_writecmd(0x01);
    lcd_writecmd(0x0c);
    lcd_writecmd(0x06);
    lcd_writecmd(0x80);
}

static void lcd_writecmd(char cmd)
{
    char data;
    data = (cmd & 0xf0);
    CM3_outport(LCDPort, data | 0x04);
    usleep(10);
    CM3_outport(LCDPort, data);
    usleep(500); // Increased delay for stability
    data = (cmd & 0x0f) << 4;
    CM3_outport(LCDPort, data | 0x04);
    usleep(10);
    CM3_outport(LCDPort, data);
    usleep(2000);
}

static void LCDprint(char *sptr)
{
    int count = 0;
    while (*sptr != 0 && count < 16)
    {
        lcddata(*sptr);
        ++sptr;
        count++;
    }
}

static void lcddata(unsigned char cmd)
{
    char data;
    data = (cmd & 0xf0);
    CM3_outport(LCDPort, data | 0x05);
    usleep(10);
    CM3_outport(LCDPort, data);
    usleep(500); // Increased delay for stability
    data = (cmd & 0x0f) << 4;
    CM3_outport(LCDPort, data | 0x05);
    usleep(10);
    CM3_outport(LCDPort, data);
    usleep(2000);
}

// Menu display function
void ShowMenu(void)
{
    ShowImage("/tmp/menu.jpg");
    LCDClearAndPrint("1:KitKat 2:Pringles", "3:Skittles 4:M&M's");
    usleep(100000);
    LCDClearAndPrint("5:Oreos 6:Yupi", "#:Reset");
}

// Keypad Functions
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
    if (ScanCode == 0x77)
        return '*';
    if (ScanCode == 0xD7)
        return '#';

    unsigned char j;
    for (j = 0; j < 12; j++)
        if (ScanCode == ScanTable[j])
        {
            if (j > 9)
                j += 0x37;
            else
                j += 0x30;
            return j;
        }
    return 0xFF;
}