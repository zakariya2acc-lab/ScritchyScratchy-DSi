
#include <nds.h>
#include <string.h>

#define W 256
#define H 192

#define C15(r,g,b) (RGB15(r,g,b) | BIT(15))

static u16 __attribute__((aligned(4))) mainFB[W * H];
static u16 __attribute__((aligned(4))) topFB[W * H];

static void copyFB(u16 *dst, const u16 *src)
{
    u32 *d = (u32 *)dst;
    const u32 *s = (const u32 *)src;

    for (int i = 0; i < (W * H) / 2; i++)
        d[i] = s[i];
}

int main(void)
{
    videoSetMode(MODE_FB0);
    vramSetBankA(VRAM_A_LCD);

    videoSetModeSub(MODE_5_2D);
    vramSetBankC(VRAM_C_SUB_BG);

    int bg = bgInitSub(
        3,
        BgType_Bmp16,
        BgSize_B16_256x256,
        0,
        0
    );

    bgUpdate();

    u16 *topVRAM = bgGetGfxPtr(bg);

    for (int i = 0; i < W * H; i++)
    {
        mainFB[i] = C15(31, 0, 0);
        topFB[i] = C15(0, 31, 0);
    }

    lcdMainOnBottom();

    while (1)
    {
        swiWaitForVBlank();

        copyFB(VRAM_A, mainFB);
        copyFB(topVRAM, topFB);
    }

    return 0;
}
