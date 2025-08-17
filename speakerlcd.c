/********************************/
/*          GUI lab             */
/********************************/

#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <pthread.h>
#include <signal.h>
#include "library.h"

#define LEDPort 0x32 /* LED port */
#define LCDPort 0x33 /* LCD port */
#define KbdPort 0x34 /* keyboard port */
#define SMPort 0x31	 // stepper motor port
#define NumSteps 200
#define PtableLen 4
#define IDLE_TIMEOUT 8.0 // 8 seconds idle timeout
#define BACKGROUNDSOUND "/tmp/background.raw"
#define IDLESOUND "/tmp/idle.raw"
#define BTNSOUND "/tmp/button.raw"
#define SELECTSOUND "/tmp/select.raw"
#define ERRORSOUND "/tmp/error.raw"
#define PAYMENTSOUND "/tmp/payment.raw"
#define DISPENSESOUND "/tmp/dispense.raw"
#define SUCCESSSOUND "/tmp/success.raw"
#define THANKYOUSOUND "/tmp/thankyou.raw"


unsigned char Ptable[] = {0x01, 0x02, 0x04, 0x08};

unsigned char ProcKey();
unsigned char ScanKey();
void StartStepperMotor(int rotations);
void ShowMenu(void);
void ShowSnackPage(int item);
void ManageStock(int item);
void ConfirmPurchase(int item, int qty);
void ShowIdleScreen(void);
void killall_pqiv(void);
void *keypadThread(void *arg);
void *backgroundSoundThread(void *arg);
void *effectSoundThread(void *arg);
void PlaySound(const char *filename);
void PlayEffectSound(const char *filename);
void StopBackgroundSound(void);
void StartBackgroundSound(void);

// Global variables for threading
struct timespec lastInputTime;
pthread_mutex_t keypadLock = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t soundLock = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t dacLock = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t lcdLock = PTHREAD_MUTEX_INITIALIZER;
unsigned char last_char = 0xFF;
volatile int idle_mode = 0;
volatile int exit_program = 0;
volatile int play_background = 1;
volatile int effect_sound_playing = 0;

// Sound queue for effects
char effect_sound_queue[256];
volatile int has_effect_sound = 0;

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
double getElapsedTime(void);
void resetIdleTimer(void);
unsigned char getLastKey(void);
void clearLastKey(void);

// ---- snack data ----
const char *snackNames[6] = {"KitKat", "Pringles", "Skittles", "M&M's", "Oreos", "Yupi"};
const char *pqivCommands[6] = {
	"DISPLAY=:0.0 pqiv -f /tmp/kitkat.jpg &",
	"DISPLAY=:0.0 pqiv -f /tmp/pringles.jpg &",
	"DISPLAY=:0.0 pqiv -f /tmp/skittles.jpg &",
	"DISPLAY=:0.0 pqiv -f /tmp/mms.jpg &",
	"DISPLAY=:0.0 pqiv -f /tmp/oreos.jpg &",
	"DISPLAY=:0.0 pqiv -f /tmp/yupi.jpg &"};
float snackPrices[6] = {1.5, 2.0, 1.8, 2.0, 1.2, 1.5};
int stock[6] = {9, 9, 9, 9, 9, 9}; // initial stock set to 9

int main(int argc, char *argv[])
{
	system("killall pqiv");
	CM3DeviceInit();
	CM3PortInit(5); // Initialize DAC port
	initlcd();

	// Initialize idle timer
	resetIdleTimer();

	// Create threads
	pthread_t keypad_thread, background_sound_thread, effect_sound_thread;

	if (pthread_create(&keypad_thread, NULL, keypadThread, NULL) != 0)
	{
		printf("Failed to create keypad thread\n");
		return -1;
	}

	if (pthread_create(&background_sound_thread, NULL, backgroundSoundThread, NULL) != 0)
	{
		printf("Failed to create background sound thread\n");
		return -1;
	}

	if (pthread_create(&effect_sound_thread, NULL, effectSoundThread, NULL) != 0)
	{
		printf("Failed to create effect sound thread\n");
		return -1;
	}

	ShowMenu();

	while (!exit_program)
	{
		unsigned char key = getLastKey();

		if (key != 0xFF)
		{
			clearLastKey();
			resetIdleTimer();		   // Reset idle timer on any key press
			PlayEffectSound(BTNSOUND); // Play button sound on any key press

			// LED display logic
			unsigned char i = key;
			if (i > 0x39)
			{
				i -= 0x37;
			}
			else
			{
				i -= 0x30;
			}
			CM3_outport(LEDPort, Bin2LED[i]);

			// item selection 1-6
			if (key >= '1' && key <= '6')
			{
				int item = key - '1';
				PlayEffectSound(SELECTSOUND);
				ShowSnackPage(item);
			}
			else if (key == '#')
			{
				ShowMenu();
			}
		}

		// Check for idle timeout
		if (!idle_mode && getElapsedTime() > IDLE_TIMEOUT)
		{
			idle_mode = 1;
			PlayEffectSound(IDLESOUND);
			ShowIdleScreen();
			idle_mode = 0;
			resetIdleTimer();
			ShowMenu(); // Return to menu after idle screen
		}

		usleep(100000); // 100ms main loop
	}

	// Cleanup
	exit_program = 1;
	play_background = 0;
	pthread_join(keypad_thread, NULL);
	pthread_join(background_sound_thread, NULL);
	pthread_join(effect_sound_thread, NULL);
	CM3DeviceDeInit();
	return 0;
}

void *backgroundSoundThread(void *arg)
{
	FILE *ptr;
	unsigned char buffer[1];
	int fileend;

	while (!exit_program && play_background)
	{
		// Only play background if no effect sound is playing
		if (!effect_sound_playing)
		{
			pthread_mutex_lock(&dacLock);

			ptr = fopen(BACKGROUNDSOUND, "rb");
			if (ptr != NULL)
			{
				while ((fileend = fgetc(ptr)) != EOF && play_background && !effect_sound_playing && !exit_program)
				{
					fread(buffer, sizeof(buffer), 1, ptr);
					CM3PortWrite(5, buffer[0]);
					usleep(125); // Adjust timing for audio sample rate
				}
				fclose(ptr);
			}

			pthread_mutex_unlock(&dacLock);
		}
		usleep(1000); // Small delay to prevent CPU hogging
	}
	return NULL;
}

void *effectSoundThread(void *arg)
{
	FILE *ptr;
	unsigned char buffer[1];
	int fileend;

	while (!exit_program)
	{
		pthread_mutex_lock(&soundLock);
		if (has_effect_sound)
		{
			effect_sound_playing = 1;
			char filename[256];
			strcpy(filename, effect_sound_queue);
			has_effect_sound = 0;
			pthread_mutex_unlock(&soundLock);

			pthread_mutex_lock(&dacLock);

			ptr = fopen(filename, "rb");
			if (ptr != NULL)
			{
				while ((fileend = fgetc(ptr)) != EOF && !exit_program)
				{
					fread(buffer, sizeof(buffer), 1, ptr);
					CM3PortWrite(5, buffer[0]);
					usleep(125); // Adjust timing for audio sample rate
				}
				fclose(ptr);
			}

			pthread_mutex_unlock(&dacLock);
			effect_sound_playing = 0;
		}
		else
		{
			pthread_mutex_unlock(&soundLock);
		}
		usleep(10000); // 10ms check interval
	}
	return NULL;
}

void PlayEffectSound(const char *filename)
{
	pthread_mutex_lock(&soundLock);
	strcpy(effect_sound_queue, filename);
	has_effect_sound = 1;
	pthread_mutex_unlock(&soundLock);
}

void StopBackgroundSound(void)
{
	play_background = 0;
}

void StartBackgroundSound(void)
{
	play_background = 1;
}

//----------- Background Keypad Thread ----------------
void *keypadThread(void *arg)
{
	while (!exit_program)
	{
		unsigned char key = ScanKey();
		if (key != 0xFF)
		{
			pthread_mutex_lock(&keypadLock);
			last_char = key;
			pthread_mutex_unlock(&keypadLock);
			resetIdleTimer();
		}
		usleep(50000); // 50ms keypad polling
	}
	return NULL;
}

//----------- Thread-Safe Key Functions ----------------
unsigned char getLastKey(void)
{
	unsigned char key;
	pthread_mutex_lock(&keypadLock);
	key = last_char;
	pthread_mutex_unlock(&keypadLock);
	return key;
}

void clearLastKey(void)
{
	pthread_mutex_lock(&keypadLock);
	last_char = 0xFF;
	pthread_mutex_unlock(&keypadLock);
}

//----------- Timer Functions --------------
void resetIdleTimer(void)
{
	clock_gettime(CLOCK_MONOTONIC, &lastInputTime);
}

double getElapsedTime(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (now.tv_sec - lastInputTime.tv_sec) + (now.tv_nsec - lastInputTime.tv_nsec) / 1e9;
}

void killall_pqiv(void)
{
	system("killall pqiv >/dev/null 2>&1");
}

//----------- Idle Screen Function ----------------
void ShowIdleScreen(void)
{
	const char *slides[] = {
		"/tmp/idle1.jpg",
		"/tmp/idle2.jpg",
		"/tmp/idle3.jpg"};
	int slideCount = 3;
	int currentSlide = 0;

	lcd_writecmd(0x01);
	lcd_writecmd(0x80);
	LCDprint("Idle Mode");
	lcd_writecmd(0xC0);
	LCDprint("Press any key...");

	while (idle_mode && !exit_program)
	{
		// Show current slide
		char cmd[256];
		snprintf(cmd, sizeof(cmd), "killall pqiv >/dev/null 2>&1; DISPLAY=:0.0 pqiv -f %s &", slides[currentSlide]);
		system(cmd);

		// Wait 2 seconds or until key press
		struct timespec slideStart;
		clock_gettime(CLOCK_MONOTONIC, &slideStart);

		while (idle_mode && !exit_program)
		{
			struct timespec now;
			clock_gettime(CLOCK_MONOTONIC, &now);
			double slideElapsed = (now.tv_sec - slideStart.tv_sec) + (now.tv_nsec - slideStart.tv_nsec) / 1e9;

			// Check for key press
			pthread_mutex_lock(&keypadLock);
			if (last_char != 0xFF)
			{
				pthread_mutex_unlock(&keypadLock);
				killall_pqiv();
				return; // Exit idle screen
			}
			pthread_mutex_unlock(&keypadLock);

			// Move to next slide after 2 seconds
			if (slideElapsed > 2.0)
			{
				currentSlide = (currentSlide + 1) % slideCount;
				break;
			}

			usleep(100000); // 100ms check interval
		}
	}
}

//----------- LCD Functions --------------
static void initlcd(void)
{
	pthread_mutex_lock(&lcdLock);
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
	pthread_mutex_unlock(&lcdLock);
}

static void lcd_writecmd(char cmd)
{
	pthread_mutex_lock(&lcdLock);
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
	pthread_mutex_unlock(&lcdLock);
}

static void LCDprint(char *sptr)
{
	pthread_mutex_lock(&lcdLock);
	int count = 0;
	while (*sptr != 0 && count < 16)
	{
		lcddata(*sptr);
		++sptr;
		count++;
	}
	pthread_mutex_unlock(&lcdLock);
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
	system("killall pqiv");
	system("DISPLAY=:0.0 pqiv -f /tmp/menu.jpg &");
	lcd_writecmd(0x01);
	lcd_writecmd(0x80);
	LCDprint("Select snack 1-6");
	lcd_writecmd(0xC0);
	LCDprint("#:Back");
}

void ShowSnackPage(int item)
{
	system("killall pqiv");
	system(pqivCommands[item]);
	lcd_writecmd(0x01);
	lcd_writecmd(0x80);
	char msg[17];
	sprintf(msg, "%s $%.2f", snackNames[item], snackPrices[item]);
	LCDprint(msg);
	lcd_writecmd(0xC0);
	LCDprint("0:Select #:Back");

	while (!idle_mode && !exit_program)
	{
		unsigned char k = getLastKey();
		if (k != 0xFF)
		{
			clearLastKey();
			resetIdleTimer(); // Reset timer on key press
			PlayEffectSound(BTNSOUND);
		}

		if (k == '0')
		{
			PlayEffectSound(SELECTSOUND);
			// choose quantity here
			lcd_writecmd(0x01);
			lcd_writecmd(0x80);
			LCDprint("Enter qty 1-9");
			lcd_writecmd(0xC0);
			LCDprint("#:Back 0:Stock");
			int qty = 0;
			while (!idle_mode && !exit_program)
			{
				unsigned char q = getLastKey();
				if (q != 0xFF)
				{
					clearLastKey();
					resetIdleTimer(); // Reset timer on key press
					PlayEffectSound(BTNSOUND);
				}

				if (q >= '1' && q <= '9')
				{
					qty = q - '0';
					if (qty > stock[item])
					{
						PlayEffectSound(ERRORSOUND);
						lcd_writecmd(0x01);
						LCDprint("No stock!");
						usleep(2000000);
						ShowMenu();
						return;
					}
					PlayEffectSound(SELECTSOUND);
					ConfirmPurchase(item, qty);
					return;
				}
				else if (q == '0')
				{
					PlayEffectSound(SELECTSOUND);
					ManageStock(item);
					return;
				}
				else if (q == '#')
				{
					ShowSnackPage(item);
					return;
				}
				usleep(100000);
			}
		}
		else if (k == '#')
		{
			ShowMenu();
			return;
		}
		else if (k == '*')
		{
			PlayEffectSound(SELECTSOUND);
			ManageStock(item);
			return;
		} // hidden shortcut to manage stock
		usleep(100000);
	}
}

void ManageStock(int item)
{
	system("killall pqiv");
	system("DISPLAY=:0.0 pqiv -f /tmp/stock.jpg &");
	int refresh = 1;
	while (!idle_mode && !exit_program)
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
		unsigned char k = getLastKey();
		if (k != 0xFF)
		{
			clearLastKey();
			resetIdleTimer(); // Reset timer on key press
			PlayEffectSound(BTNSOUND);
		}

		if (k == '*')
		{
			PlayEffectSound(SELECTSOUND);
			stock[item] = 9;
			refresh = 1;
		}
		else if (k == '#')
		{
			ShowSnackPage(item);
			return;
		}
		usleep(100000);
	}
}

void ConfirmPurchase(int item, int qty)
{
	system("killall pqiv");
	system("DISPLAY=:0.0 pqiv -f /tmp/payment.jpg &");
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

	while (!idle_mode && !exit_program)
	{
		unsigned char k = getLastKey();
		if (k != 0xFF)
		{
			clearLastKey();
			resetIdleTimer(); // Reset timer on key press
			PlayEffectSound(BTNSOUND);
		}

		if (k == '*') // Proceed to payment selection
		{
			PlayEffectSound(PAYMENTSOUND);
			// Payment selection
			system("DISPLAY=:0.0 pqiv -f /tmp/paymentselection.jpg &");
			lcd_writecmd(0x01);
			lcd_writecmd(0x80);
			LCDprint("Select Payment:");
			lcd_writecmd(0xC0);
			LCDprint("1:Card 2:QR");

			while (!idle_mode && !exit_program)
			{
				unsigned char p = getLastKey();
				if (p != 0xFF)
				{
					clearLastKey();
					resetIdleTimer(); // Reset timer on key press
					PlayEffectSound(BTNSOUND);
				}

				if (p == '1' || p == '2') // Card or QR Payment
				{
					PlayEffectSound(PAYMENTSOUND);

					if (p == '2') // QR Payment
					{
						system("DISPLAY=:0.0 pqiv -f /tmp/qrcode.jpg &");
						lcd_writecmd(0x01);
						lcd_writecmd(0x80);
						LCDprint("QR Code Shown");
						lcd_writecmd(0xC0);
						LCDprint("Please Scan");
						usleep(5000000); // 5 seconds
					}

					system("DISPLAY=:0.0 pqiv -f /tmp/processing.gif &");
					lcd_writecmd(0x01);
					lcd_writecmd(0x80);
					LCDprint("Processing");
					lcd_writecmd(0xC0);
					LCDprint("Payment...");
					usleep(3000000); // 3 seconds

					system("DISPLAY=:0.0 pqiv -f /tmp/complete.jpg &");
					lcd_writecmd(0x01);
					lcd_writecmd(0x80);
					LCDprint("Payment OK");
					PlayEffectSound(SUCCESSSOUND);
					usleep(3000000); // 1 second

					// Deduct stock and dispense
					PlayEffectSound(DISPENSESOUND);
					system("DISPLAY=:0.0 pqiv -f /tmp/dispense.gif &");
					stock[item] -= qty;
					lcd_writecmd(0x01);
					LCDprint("Dispensing...");
					StartStepperMotor(accumulatedQty);
					usleep(6000000);

					PlayEffectSound(THANKYOUSOUND);
					system("DISPLAY=:0.0 pqiv -f /tmp/thankyou.jpg &");
					usleep(3000000);

					// Reset totals
					system("killall pqiv");
					accumulatedTotal = 0.0;
					accumulatedQty = 0;
					resetIdleTimer();
					ShowMenu();
					return;
				}
				else if (p == '#') // Cancel payment
				{
					PlayEffectSound(BTNSOUND);
					accumulatedTotal = 0.0;
					accumulatedQty = 0;
					ShowMenu();
					return;
				}
				usleep(100000);
			}
		}
		else if (k == '0') // Continue ordering
		{
			PlayEffectSound(SELECTSOUND);
			ShowMenu();
			return;
		}
		else if (k == '#') // Cancel transaction
		{
			PlayEffectSound(BTNSOUND);
			accumulatedTotal = 0.0;
			accumulatedQty = 0;
			ShowMenu();
			return;
		}
		usleep(100000);
	}

	// Handle idle timeout during purchase
	if (idle_mode)
	{
		accumulatedTotal = 0.0;
		accumulatedQty = 0;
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