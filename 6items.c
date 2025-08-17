/********************************/
/*          GUI lab             */
/********************************/

#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include "library.h"

#define LEDPort 0x32 /* LED port */
#define LCDPort 0x33 /* LCD port */
#define KbdPort 0x34 /* keyboard port */
#define SMPort 0x31	 // stepper motor port
#define NumSteps 200
#define PtableLen 4
unsigned char Ptable[] = {0x01, 0x02, 0x04, 0x08};

unsigned char ProcKey();
unsigned char ScanKey();
void StartStepperMotor(int rotations);
void ShowMenu(void);
void ShowSnackPage(int item);
void ManageStock(int item);
void ConfirmPurchase(int item, int qty);

const unsigned char ScanTable[12] =
	{
		0xB7, 0x7E, 0xBE, 0xDE,
		0x7D, 0xBD, 0xDD, 0x7B,
		0xBB, 0xDB, 0x77, 0xD7};

const unsigned char Bin2LED[] =
	{0x40, 0x79, 0x24, 0x30, 0x19, 0x12, 0x02, 0x78, 0x00, 0x18, 0x08, 0x03};

unsigned char ScanCode;

#define Col7Lo 0xF7
#define Col6Lo 0xFB
#define Col5Lo 0xFD
#define Col4Lo 0xFE

static void initlcd();
static void lcd_writecmd(char cmd);
static void LCDprint(char *sptr);
static void lcddata(unsigned char cmd);

// ---- snack data ----
const char *snackNames[6] = {"KitKat", "Pringles", "Skittles", "m&m's", "Oreos", "Yupi"};
float snackPrices[6] = {1.5, 2.0, 1.8, 2.0, 1.2, 1.5};
int stock[6] = {9, 9, 9, 9, 9, 9}; // initial stock set to 9

int main(int argc, char *argv[])
{
	CM3DeviceInit();
	unsigned char key = 0xFF;
	initlcd();
	ShowMenu();

	while (1)
	{
		unsigned char i = ScanKey();
		if (i != 0xFF)
		{
			key = i;
			if (i > 0x39)
			{
				i -= 0x37;
			}
			else
			{
				i -= 0x30;
			}
			CM3_outport(LEDPort, Bin2LED[i]);
		}

		// item selection 1-3
		if (key >= '1' && key <= '6')
		{
			int item = key - '1';
			ShowSnackPage(item);
			key = 0xFF;
		}
		if (key == '#')
		{
			ShowMenu();
			key = 0xFF;
		}

		usleep(300000);
	}
	CM3DeviceDeInit();
}

//----------- LCD Functions --------------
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
	usleep(200);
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
	usleep(200);
	data = (cmd & 0x0f) << 4;
	CM3_outport(LCDPort, data | 0x05);
	usleep(10);
	CM3_outport(LCDPort, data);
	usleep(2000);
}

//----------- Keypad Functions ----------------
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
	for (j = 0; j <= 12; j++)
		if (ScanCode == ScanTable[j])
		{
			if (j > 9)
				j += 0x37;
			else
				j += 0x30;
			return j;
		}
	if (j == 12)
		return 0xFF;
	return 0;
}

//----------- Menu Logic ----------------
void ShowMenu(void)
{
	lcd_writecmd(0x01);
	lcd_writecmd(0x80);
	LCDprint("Select snack 1-3");
	lcd_writecmd(0xC0);
	LCDprint("#:Back");
}

void ShowSnackPage(int item)
{
	lcd_writecmd(0x01);
	lcd_writecmd(0x80);
	char msg[17];
	sprintf(msg, "%s $%.2f", snackNames[item], snackPrices[item]);
	LCDprint(msg);
	lcd_writecmd(0xC0);
	LCDprint("0:Select #:Back");

	while (1)
	{
		unsigned char k = ScanKey();
		if (k == '0')
		{
			// choose quantity here
			lcd_writecmd(0x01);
			lcd_writecmd(0x80);
			LCDprint("Enter qty 1-9");
			lcd_writecmd(0xC0);
			LCDprint("#:Back 0:Stock");
			int qty = 0;
			while (1)
			{
				unsigned char q = ScanKey();
				if (q >= '1' && q <= '9')
				{
					qty = q - '0';
					if (qty > stock[item])
					{
						lcd_writecmd(0x01);
						LCDprint("No stock!");
						usleep(2000000);
						ShowMenu();
						return;
					}
					ConfirmPurchase(item, qty);
					return;
				}
				else if (q == '0')
				{
					ManageStock(item);
					return;
				}
				else if (q == '#')
				{
					ShowSnackPage(item);
					return;
				}
				usleep(300000);
			}
		}
		else if (k == '#')
		{
			ShowMenu();
			return;
		}
		else if (k == '*')
		{
			ManageStock(item);
			return;
		} // hidden shortcut to manage stock
		usleep(300000);
	}
}

void ManageStock(int item)
{
	int refresh = 1;
	while (1)
	{
		if (refresh)
		{
			lcd_writecmd(0x01);
			lcd_writecmd(0x80);
			char msg[17];
			sprintf(msg, "%s Stock:%d", snackNames[item], stock[item]);
			LCDprint(msg);
			lcd_writecmd(0xC0);
			LCDprint("*:Restock #:Back");
			refresh = 0;
		}
		unsigned char k = ScanKey();
		if (k == '*')
		{
			stock[item] = 9;
			refresh = 1;
		}
		else if (k == '#')
		{
			ShowSnackPage(item);
			return;
		}
		usleep(300000);
	}
}

void ConfirmPurchase(int item, int qty)
{
	static float accumulatedTotal = 0.0;
	static int accumulatedQty = 0;

	// Add current item cost and qty to accumulated
	accumulatedTotal += qty * snackPrices[item];
	accumulatedQty += qty;

	lcd_writecmd(0x01);
	lcd_writecmd(0x80);
	char line1[17];
	sprintf(line1, "Total:$%.2f", accumulatedTotal);
	LCDprint(line1);
	lcd_writecmd(0xC0);
	LCDprint("*:Pay 0:More #:X");

	while (1)
	{
		unsigned char k = ScanKey();
		if (k == '*')
		{
			// Deduct stock and dispense all accumulated items
			stock[item] -= qty; // deduct for current item
			lcd_writecmd(0x01);
			LCDprint("Dispensing...");
			StartStepperMotor(accumulatedQty); // dispense total
			usleep(2000000);

			// Reset totals after payment
			accumulatedTotal = 0.0;
			accumulatedQty = 0;
			ShowMenu();
			return;
		}
		else if (k == '0')
		{
			// Continue ordering: go back to main menu without dispensing
			ShowMenu();
			return;
		}
		else if (k == '#')
		{
			// Cancel transaction and reset totals
			accumulatedTotal = 0.0;
			accumulatedQty = 0;
			ShowMenu();
			return;
		}
		usleep(300000);
	}
}

//----------- Stepper Motor ----------------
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
