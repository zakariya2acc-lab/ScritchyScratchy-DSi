
#include <nds.h>

int main(void)
{
    // Enable bitmap background layer 3 on both screens
    videoSetMode(MODE_5_2D | DISPLAY_BG3_ACTIVE);
    videoSetModeSub(MODE_5_2D | DISPLAY_BG3_ACTIVE);

    // Map video memory
    vramSetBankA(VRAM_A_MAIN_BG_0x06000000);
    vramSetBankC(VRAM_C_SUB_BG_0x06200000);

    // Initialize BG3 on both screens
    int mainBG = bgInit(
        3, BgType_Bmp16, BgSize_B16_256x256, 0, 0
    );

    int subBG = bgInitSub(
        3, BgType_Bmp16, BgSize_B16_256x256, 0, 0
    );

    // Get screen memory
    u16* mainPixels = (u16*)bgGetGfxPtr(mainBG);
    u16* subPixels  = (u16*)bgGetGfxPtr(subBG);

    // Paint the complete bitmap memory
    for (int i = 0; i < 256 * 256; i++)
    {
        mainPixels[i] = RGB15(31, 0, 0) | BIT(15);
        subPixels[i]  = RGB15(0, 0, 31) | BIT(15);
    }

    bgShow(mainBG);
    bgShow(subBG);

    while (1)
    {
        swiWaitForVBlank();
    }

    return 0;
}
