
#include <nds.h>
#include <stdio.h>

int main(void)
{
    consoleDemoInit();

    iprintf("\x1b[2J");
    iprintf("\n\n");
    iprintf("  SCRITCHY SCRATCHY\n");
    iprintf("  -----------------\n\n");
    iprintf("  DSi DISPLAY TEST\n\n");
    iprintf("  ARM9: RUNNING\n");
    iprintf("  LIBNDS: RUNNING\n\n");
    iprintf("  PRESS START\n");

    while (1)
    {
        swiWaitForVBlank();
        scanKeys();

        if (keysDown() & KEY_START)
        {
            iprintf("\n  BUTTON WORKS!");
        }
    }

    return 0;
}
