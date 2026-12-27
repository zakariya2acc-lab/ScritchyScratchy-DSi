
#include <nds.h>
#include <stdio.h>

int main(void)
{
    consoleDemoInit();

    iprintf("\x1b[5;5H");
    iprintf("SCRITCHY SCRATCHY");

    iprintf("\x1b[8;5H");
    iprintf("ARM9 IS RUNNING!");

    iprintf("\x1b[12;5H");
    iprintf("HELLO NINTENDO DS!");

    while (1)
    {
        swiWaitForVBlank();
    }

    return 0;
}
