#include <stdio.h>
#include <unistd.h>
#include "library.h"
#define SMPort 0x31 /* stepper motor port */
#define NumSteps 200 /* number of steps to move */
#define PtableLen 4 /* number of entries in Phase table */
unsigned char Ptable []={0x01,0x02,0x04,0x08};
/********** MAIN PROGRAM *************/
int main(int args, char *argv[])
{
int i,j;
CM3DeviceInit();
printf("starting_stepper_motor\n");
i=0;
for (j=NumSteps;j>0;j--)
{
CM3_outport(SMPort, Ptable[i]); /* output to stepper motor */
usleep(10000); /* delay */
i++; /* pointer to phase table */
if (i>=PtableLen) i=0; /* recycle at end of table */
}
CM3DeviceDeInit();
}