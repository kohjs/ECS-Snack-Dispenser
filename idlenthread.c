/********************************/
/*          GUI lab             */
/********************************/

#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <pthread.h>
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
void ProcessSelection(char key);

const unsigned char ScanTable[12] =
	{
		// 0     1     2     3
		0xB7, 0x7E, 0xBE, 0xDE,
		// 4     5     6     7
		0x7D, 0xBD, 0xDD, 0x7B,
		// 8     9     *     #
		0xBB, 0xDB, 0x77, 0xD7};

const unsigned char Bin2LED[] =
	/*  0     1     2    3 */
	{0x40, 0x79, 0x24, 0x30,
	 /*  4     5     6    7*/
	 0x19, 0x12, 0x02, 0x78,
	 /*  8     9     A    B*/
	 0x00, 0x18, 0x08, 0x03};

unsigned char ScanCode;
volatile unsigned char key = 0xFF; // Shared between threads
pthread_mutex_t key_mutex = PTHREAD_MUTEX_INITIALIZER;

#define Col7Lo 0xF7 // column 7 scan
#define Col6Lo 0xFB // column 6 scan
#define Col5Lo 0xFD // column 5 scan
#define Col4Lo 0xFE // column 4 scan

static void initlcd();
static void lcd_writecmd(char cmd);
static void LCDprint(char *sptr);
static void lcddata(unsigned char cmd);

void *keypad_thread(void *arg)
{
	while (1)
	{
		unsigned char i = ScanKey();
		if (i != 0xFF)
		{
			pthread_mutex_lock(&key_mutex);
			key = i;
			pthread_mutex_unlock(&key_mutex);
		}
		usleep(100000); // 100ms delay between scans
	}
	return NULL;
}

int main(int argc, char *argv[])
{
	// system("killall pqiv");												// close previous instances of PQIV if any
	CM3DeviceInit();
	pthread_t thread_id;
	pthread_create(&thread_id, NULL, keypad_thread, NULL);
	int a, b;
	int numSnacks;

	initlcd();	// initialise LCD
	ShowMenu(); // Display snack menu

	while (1) // loop forever
	{
		unsigned char current_key, ii;

		pthread_mutex_lock(&key_mutex);
		current_key = key;
		key = 0xFF; // Reset after reading
		pthread_mutex_unlock(&key_mutex);

		if (current_key != 0xFF)
		{
			if (current_key > 0x39)
			{ // if numerals pressed output numbers, if * or # pressed output A and B
				ii = current_key - 0x37;
			}
			else
			{
				ii = current_key - 0x30;
			}

			CM3_outport(LEDPort, Bin2LED[ii]); // output keypress to LED
		}
		if (key >= '1' && key <= '3')
		{ // Snack selection
			ProcessSelection(key);
		}
		if (key == '0')
		{						// Quantity selection
			lcd_writecmd(0x01); // Clear display
			lcd_writecmd(0x80);
			LCDprint("Enter quantity:");
			lcd_writecmd(0xC0);
			LCDprint("1-9 then * to pay");

			int quantity = 0;
			float price = 0;
			float total = 0;
			while (1)
			{
				unsigned char qKey = ScanKey();
				if (qKey >= '1' && qKey <= '9')
				{
					quantity = qKey - '0';
					// Get price based on last selected item
					switch(key) {
						case '1': price = 1.50; break;
						case '2': price = 2.00; break;
						case '3': price = 1.80; break;
					}
					total = quantity * price;
					lcd_writecmd(0xC0);
					char qtyMsg[16];
					sprintf(qtyMsg, "Qty:%d $%.2f * pay", quantity, total);
					LCDprint(qtyMsg);
				}
				else if (qKey == '*')
				{
					if (quantity > 0)
					{
						lcd_writecmd(0x01);
						lcd_writecmd(0x80);
						char confirmMsg[16];
						sprintf(confirmMsg, "Total: $%.2f", total);
						LCDprint(confirmMsg);
						lcd_writecmd(0xC0);
						LCDprint("* Confirm # Cancel");
						StartStepperMotor(quantity);
						usleep(2000000);
						lcd_writecmd(0x01);
						ShowMenu();
						key = 0xFF;
						break;
					}
				}
				else if (qKey == '#')
				{
					lcd_writecmd(0x01);
					ShowMenu();
					key = 0xFF;
					break;
				}
				usleep(300000);
			}
		}
		if (key == '*')
		{						// Cashcard payment
			lcd_writecmd(0x01); // Clear display
			lcd_writecmd(0x80);
			LCDprint("Payment OK");
			lcd_writecmd(0xC0);
			LCDprint("Dispensing 1 item...");
			StartStepperMotor(1); // Dispense once
			usleep(2000000);	  // Wait for dispensing
			lcd_writecmd(0x01);	  // Clear display
			ShowMenu();			  // Return to menu
			key = 0xFF;			  // Reset key
		}
		if (key == '#')
		{ // Back button
			ShowMenu();
		}

		if (key == '2') // if key 2 is pressed
		{
		}

		if (key == '3') // if key 3 was pressed
		{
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

	lcd_writecmd(0x02); // 4 bit mode
	lcd_writecmd(0x28); // 2 line  5*7 dots
	lcd_writecmd(0x01); // clear screen
	lcd_writecmd(0x0c); // dis on cur off
	lcd_writecmd(0x06); // inc cur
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
	while (*sptr != 0 && count < 16) // Limit to 16 chars per line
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
	{
		return ProcKey();
	}

	CM3_outport(KbdPort, Col6Lo);
	ScanCode = CM3_inport(KbdPort);
	ScanCode |= 0x0F;
	ScanCode &= Col6Lo;
	if (ScanCode != Col6Lo)
	{
		return ProcKey();
	}

	CM3_outport(KbdPort, Col5Lo);
	ScanCode = CM3_inport(KbdPort);
	ScanCode |= 0x0F;
	ScanCode &= Col5Lo;
	if (ScanCode != Col5Lo)
	{
		return ProcKey();
	}

	CM3_outport(KbdPort, Col4Lo);
	ScanCode = CM3_inport(KbdPort);
	ScanCode |= 0x0F;
	ScanCode &= Col4Lo;
	if (ScanCode != Col4Lo)
	{
		return ProcKey();
	}

	return 0xFF;
}

unsigned char ProcKey()
{
	// Handle special keys first
	if (ScanCode == 0x77)
		return '*'; // Payment
	if (ScanCode == 0xD7)
		return '#'; // Back

	unsigned char j;
	for (j = 0; j <= 12; j++)
		if (ScanCode == ScanTable[j])
		{
			if (j > 9)
			{
				j = j + 0x37;
			}
			else
			{
				j = j + 0x30;
			}
			return j;
		}

	if (j == 12)
	{
		return 0xFF;
	}

	return (0);
}

void ShowMenu(void)
{
	lcd_writecmd(0x80);		  // set LCD to line 1
	LCDprint("1:KitKat $1.50  "); // output string to LCD
	lcd_writecmd(0xC0);		  // set LCD to line 2
	LCDprint("2:Pringles $2.00");
	usleep(1000000);
	lcd_writecmd(0x80);
	LCDprint("3:Skittles $1.80");
	lcd_writecmd(0xC0);
	LCDprint("4:m&ms $2.00");
	usleep(1000000);
	lcd_writecmd(0x80);
	LCDprint("5:oreos $1.20");
	lcd_writecmd(0xC0);
	LCDprint("6:yupi $1.50");
	usleep(1000000);
	lcd_writecmd(0x80);
	LCDprint("0:Select #:Back");
}

void ProcessSelection(char key)
{
	lcd_writecmd(0x80); // Move to line 1
	switch (key)
	{
	case '1':
		LCDprint("1:KitKat $1.50   ");
		break;
	case '2':
		LCDprint("2:Pringles $2.00  ");
		break;
	case '3':
		LCDprint("3:Skittles $1.80  ");
		break;
	case '4':
		LCDprint("4:M&Ms $2.00   ");
		break;
	case '5':
		LCDprint("5:Oreos $1.20   ");
		break;
	case '6':
		LCDprint("6:Yupi $1.50   ");
		break;
	}
	lcd_writecmd(0xC0); // Move to line 2
	LCDprint("*:Pay #:Back");
}

void StartStepperMotor(int rotations)
{
	int i, j, k;

	printf("Dispensing snack with %d rotations\n", rotations);

	for (k = 0; k < rotations; k++)
	{
		i = 0;
		for (j = NumSteps; j > 0; j--)
		{
			CM3_outport(SMPort, Ptable[i]); /* output to stepper motor */
			usleep(10000);					/* delay */
			i++;
			if (i >= PtableLen)
				i = 0;
		}
	}
}