/*
 * SCRITCHY SCRATCHY DSi - VERSION 1.0
 * Nintendo DS / DSi - BlocksDS / libnds
 *
 * Single-file game. The proven display arrangement is intentionally preserved:
 *   Main framebuffer / VRAM A -> bottom touch screen
 *   Sub bitmap BG / VRAM C    -> top information screen
 *
 * CONTROLS
 *   D-PAD UP/DOWN : choose a card or upgrade on the upper screen
 *   A / X         : buy selected item; A opens/closes a card
 *   Y             : toggle STORE / UPGRADES on the upper screen
 *   B             : back / shrink the card / cancel Prestige
 *   Stylus        : expand the ticket, scratch cells, rub dishes, use tools
 *   L             : enter / leave Dishwashing
 *   SELECT        : cycle Store / Statistics / Challenges information
 *   LEFT/RIGHT    : switch RUN / JACK upgrades while on Upgrades
 *   R             : open Prestige confirmation (A confirms, B cancels)
 *   START         : save the game now
 *
 * VERSION 1.0 CONTENTS
 *   - 12 progressive scratch-ticket tiers in a scrolling vertical store
 *   - 3x3 scratch grid, 5 symbols, match-3 / match-4 / match-5+ prizes
 *   - Large-card mode with a left panel showing estimated odds, luck and rules
 *   - Store / Upgrades switch on Y
 *   - 5 run upgrades, 3 permanent Jack upgrades, Prestige and Jack Points
 *   - Dishwashing side activity, Scratch Bot, three challenges
 *   - Persistent save file through the BlocksDS FAT filesystem when available
 *
 * DESIGN NOTE
 *   The design document confirms the 3x3 prototype rules and the five symbols,
 *   but does not define the final original ticket catalogue, exact probabilities,
 *   detailed dishwashing rules, or final upgrade/prestige prices. The 12 ticket
 *   tiers and progression/economy values below are original, adjustable Version
 *   1.0 balancing choices for this port, not claims about the original game.
 */

#include <nds.h>
#include <fat.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define SCREEN_W 256
#define SCREEN_H 192
#define GRID_COUNT 9
#define SYMBOL_COUNT 5
#define TICKET_COUNT 12
#define NORMAL_UPGRADES 5
#define JACK_UPGRADES 3
#define SHOP_VISIBLE 5
#define SAVE_MAGIC 0x53534348u
#define SAVE_VERSION 1u

#define C15(r,g,b) ((u16)(RGB15((r),(g),(b)) | BIT(15)))

/* ------------------------------------------------------------------------- */
/* Display buffers and proven dual-screen setup                              */
/* ------------------------------------------------------------------------- */

static u16 __attribute__((aligned(4))) lowerFB[SCREEN_W * SCREEN_H];
static u16 __attribute__((aligned(4))) upperFB[SCREEN_W * SCREEN_H];
static u16 *drawFB = lowerFB;
static u16 *upperVRAM = 0;

/* Dark navy + blue/cyan + warm ticket colours. */
static const u16 COL_BG       = C15(2, 3, 9);
static const u16 COL_PANEL    = C15(7, 11, 23);
static const u16 COL_PANEL2   = C15(11, 17, 32);
static const u16 COL_WHITE    = C15(31, 31, 31);
static const u16 COL_MUTED    = C15(17, 20, 29);
static const u16 COL_BLUE     = C15(10, 17, 30);
static const u16 COL_HEADER   = C15(9, 16, 30);
static const u16 COL_CYAN     = C15(8, 25, 31);
static const u16 COL_GOLD     = C15(31, 23, 4);
static const u16 COL_GREEN    = C15(9, 28, 13);
static const u16 COL_RED      = C15(30, 7, 10);
static const u16 COL_SILVER   = C15(25, 27, 29);
static const u16 COL_LOCKED   = C15(10, 12, 18);

/* ------------------------------------------------------------------------- */
/* Game definitions                                                           */
/* ------------------------------------------------------------------------- */

typedef struct {
    const char *name;
    int price;
    int basePrize;
    int unlockAfterCards;
    u16 colour;
} TicketType;

static const TicketType tickets[TICKET_COUNT] = {
    {"PAPER",    5,     3,    0, C15(10, 22, 29)},
    {"LUCKY",    12,    7,    0, C15(25, 15, 3)},
    {"GOLD",     25,    15,   3, C15(31, 20, 3)},
    {"DIAMOND",  55,    32,   6, C15(12, 20, 31)},
    {"RUBY",     110,   62,   10, C15(30, 6, 12)},
    {"EMERALD",  220,   125,  16, C15(4, 25, 14)},
    {"ROYAL",    450,   250,  24, C15(22, 10, 29)},
    {"JACKPOT",  900,   510,  35, C15(30, 18, 3)},
    {"COSMIC",   1800,  1000, 50, C15(8, 12, 29)},
    {"LEGEND",   3500,  1950, 70, C15(25, 25, 29)},
    {"MYTHIC",   7000,  3900, 95, C15(25, 7, 22)},
    {"INFINITY", 15000, 8500, 125,C15(16, 24, 31)}
};

typedef struct {
    int symbol;
    int rubs;
    bool revealed;
} ScratchCell;

static const char *normalUpgradeNames[NORMAL_UPGRADES] = {
    "LUCK", "PRIZE BOOST", "SCRATCH SPEED", "DISH SOAP", "SCRATCH BOT"
};
static const char *normalUpgradeDesc[NORMAL_UPGRADES] = {
    "MORE REPEATED SYMBOLS", "BIGGER CASH PRIZES",
    "FEWER STYLUS RUBS", "FASTER DISH WASHING", "AUTO SCRATCH TICKETS"
};
static const int normalUpgradeBaseCost[NORMAL_UPGRADES] = {
    45, 65, 55, 40, 280
};
static const int normalUpgradeMax[NORMAL_UPGRADES] = {5,5,5,5,1};

static const char *jackUpgradeNames[JACK_UPGRADES] = {
    "START CASH", "PERMANENT LUCK", "PERMANENT PRIZE"
};
static const char *jackUpgradeDesc[JACK_UPGRADES] = {
    "+20 CASH PER LEVEL", "+2% LUCK PER LEVEL", "+10% PRIZE PER LEVEL"
};
static const int jackUpgradeCost[JACK_UPGRADES] = {1,2,3};
static const int jackUpgradeMax[JACK_UPGRADES] = {5,5,5};

static const char *symbolNames[SYMBOL_COUNT] = {
    "STAR", "COIN", "GEM", "CROWN", "BELL"
};

static ScratchCell cells[GRID_COUNT];

/* ------------------------------------------------------------------------- */
/* Persistent and runtime state                                                */
/* ------------------------------------------------------------------------- */

static int cash = 20;
static int totalWon = 0;
static int totalSpent = 0;
static int totalCardsPlayed = 0;
static int runCardsPlayed = 0;
static int bestWin = 0;

static int selectedTicket = 0;
static int storeScroll = 0;
static int selectedUpgrade = 0;
static int upgradePage = 0; /* 0 = run upgrades, 1 = permanent Jack upgrades */

static int upgradeLevel[NORMAL_UPGRADES] = {0,0,0,0,0};
static int jackLevel[JACK_UPGRADES] = {0,0,0};

static int revealedCount = 0;
static int lastPrize = 0;
static int lastResult = 0; /* 0 none, 1 win, 2 no win */
static int lastMatchCount = 0;
static int cardBoost = 0;
static bool cardActive = false;
static bool cardFinished = false;
static bool cardExpanded = false;

static int topMode = 0; /* 0 = store/upgrades, 1 = stats, 2 = challenges, 3 = prestige */
static int upperPanel = 0; /* 0 = STORE, 1 = UPGRADES */
static int lowerMode = 0; /* 0 = ticket, 1 = dishwashing */
static int washProgress = 0;
static int washRewardFlash = 0;

static int challengeProgress[3] = {0,0,0};
static bool challengeClaimed[3] = {false,false,false};
static const int challengeTarget[3] = {5, 27, 250};
static const int challengeReward[3] = {50, 45, 100};
static const char *challengeName[3] = {
    "PLAY 5 CARDS", "REVEAL 27 CELLS", "WIN 250 CASH"
};

static int prestigeCount = 0;
static int jackPoints = 0;
static bool prestigeConfirm = false;

static int frameCounter = 0;
static int touchCooldown = 0;
static int botFrame = 0;
static bool botEnabled = true;
static bool saveAvailable = false;
static int saveFlash = 0;
static char savePath[128] = "fat:/ScritchyScratchy.sav";
static uint32_t rngState = 0x91A72BCDu;

/* ------------------------------------------------------------------------- */
/* Save data                                                                   */
/* ------------------------------------------------------------------------- */

typedef struct {
    uint32_t magic;
    uint32_t version;
    int32_t cash;
    int32_t totalWon;
    int32_t totalSpent;
    int32_t totalCardsPlayed;
    int32_t runCardsPlayed;
    int32_t bestWin;
    int32_t selectedTicket;
    int32_t upgradeLevel[NORMAL_UPGRADES];
    int32_t jackLevel[JACK_UPGRADES];
    int32_t challengeProgress[3];
    int32_t challengeClaimed[3];
    int32_t prestigeCount;
    int32_t jackPoints;
    int32_t cardActive;
    int32_t cardFinished;
    int32_t cardExpanded;
    int32_t revealedCount;
    int32_t lastPrize;
    int32_t lastResult;
    int32_t lastMatchCount;
    int32_t cardBoost;
    int32_t cellSymbol[GRID_COUNT];
    int32_t cellRubs[GRID_COUNT];
    int32_t cellRevealed[GRID_COUNT];
    uint32_t rngState;
} SaveData;

static void saveGame(void);
static void loadGame(void);

static void initStorage(void) {
    if (fatInitDefault()) {
        const char *drive = fatGetDefaultDrive();
        if (drive && drive[0]) {
            snprintf(savePath, sizeof(savePath), "%s%s",
                     drive, "ScritchyScratchy.sav");
        }
        saveAvailable = true;
        loadGame();
    } else {
        /* Emulators without a DLDI/FAT device still run normally. */
        saveAvailable = false;
    }
}

static void saveGame(void) {
    SaveData s;
    FILE *f;
    int i;

    if (!saveAvailable) {
        saveFlash = 45;
        return;
    }

    memset(&s, 0, sizeof(s));
    s.magic = SAVE_MAGIC;
    s.version = SAVE_VERSION;
    s.cash = cash;
    s.totalWon = totalWon;
    s.totalSpent = totalSpent;
    s.totalCardsPlayed = totalCardsPlayed;
    s.runCardsPlayed = runCardsPlayed;
    s.bestWin = bestWin;
    s.selectedTicket = selectedTicket;

    for (i=0; i<NORMAL_UPGRADES; i++) s.upgradeLevel[i] = upgradeLevel[i];
    for (i=0; i<JACK_UPGRADES; i++) s.jackLevel[i] = jackLevel[i];
    for (i=0; i<3; i++) {
        s.challengeProgress[i] = challengeProgress[i];
        s.challengeClaimed[i] = challengeClaimed[i] ? 1 : 0;
    }

    s.prestigeCount = prestigeCount;
    s.jackPoints = jackPoints;
    s.cardActive = cardActive ? 1 : 0;
    s.cardFinished = cardFinished ? 1 : 0;
    s.cardExpanded = cardExpanded ? 1 : 0;
    s.revealedCount = revealedCount;
    s.lastPrize = lastPrize;
    s.lastResult = lastResult;
    s.lastMatchCount = lastMatchCount;
    s.cardBoost = cardBoost;
    s.rngState = rngState;

    for (i=0; i<GRID_COUNT; i++) {
        s.cellSymbol[i] = cells[i].symbol;
        s.cellRubs[i] = cells[i].rubs;
        s.cellRevealed[i] = cells[i].revealed ? 1 : 0;
    }

    f = fopen(savePath, "wb");
    if (f) {
        if (fwrite(&s, sizeof(s), 1, f) == 1) {
            fflush(f);
            saveFlash = 90;
        }
        fclose(f);
    } else {
        saveFlash = 45;
    }
}

static void loadGame(void) {
    SaveData s;
    FILE *f;
    int i;

    if (!saveAvailable) return;
    f = fopen(savePath, "rb");
    if (!f) return;

    if (fread(&s, sizeof(s), 1, f) != 1) {
        fclose(f);
        return;
    }
    fclose(f);

    if (s.magic != SAVE_MAGIC || s.version != SAVE_VERSION) return;
    if (s.cash < 0 || s.cash > 2000000000) return;
    if (s.selectedTicket < 0 || s.selectedTicket >= TICKET_COUNT) return;

    cash = s.cash;
    totalWon = s.totalWon < 0 ? 0 : s.totalWon;
    totalSpent = s.totalSpent < 0 ? 0 : s.totalSpent;
    totalCardsPlayed = s.totalCardsPlayed < 0 ? 0 : s.totalCardsPlayed;
    runCardsPlayed = s.runCardsPlayed < 0 ? 0 : s.runCardsPlayed;
    bestWin = s.bestWin < 0 ? 0 : s.bestWin;
    selectedTicket = s.selectedTicket;

    for (i=0; i<NORMAL_UPGRADES; i++) {
        int v = s.upgradeLevel[i];
        if (v < 0) v = 0;
        if (v > normalUpgradeMax[i]) v = normalUpgradeMax[i];
        upgradeLevel[i] = v;
    }
    for (i=0; i<JACK_UPGRADES; i++) {
        int v = s.jackLevel[i];
        if (v < 0) v = 0;
        if (v > jackUpgradeMax[i]) v = jackUpgradeMax[i];
        jackLevel[i] = v;
    }
    for (i=0; i<3; i++) {
        challengeProgress[i] = s.challengeProgress[i] < 0 ? 0 : s.challengeProgress[i];
        challengeClaimed[i] = s.challengeClaimed[i] ? true : false;
    }

    prestigeCount = s.prestigeCount < 0 ? 0 : s.prestigeCount;
    jackPoints = s.jackPoints < 0 ? 0 : s.jackPoints;
    cardActive = s.cardActive ? true : false;
    cardFinished = s.cardFinished ? true : false;
    cardExpanded = s.cardExpanded ? true : false;
    revealedCount = s.revealedCount;
    if (revealedCount < 0 || revealedCount > GRID_COUNT) revealedCount = 0;
    lastPrize = s.lastPrize < 0 ? 0 : s.lastPrize;
    lastResult = (s.lastResult >= 0 && s.lastResult <= 2) ? s.lastResult : 0;
    lastMatchCount = s.lastMatchCount;
    cardBoost = s.cardBoost ? 1 : 0;
    rngState = s.rngState ? s.rngState : 0x91A72BCDu;

    for (i=0; i<GRID_COUNT; i++) {
        cells[i].symbol = (s.cellSymbol[i] >= 0 && s.cellSymbol[i] < SYMBOL_COUNT)
                          ? s.cellSymbol[i] : 0;
        cells[i].rubs = s.cellRubs[i] < 0 ? 0 : s.cellRubs[i];
        if (cells[i].rubs > 8) cells[i].rubs = 8;
        cells[i].revealed = s.cellRevealed[i] ? true : false;
    }
}

/* ------------------------------------------------------------------------- */
/* Pixel drawing                                                               */
/* ------------------------------------------------------------------------- */

/* 5x7 font: space, A-Z, 0-9. */
static const uint8_t font[37][7] = {
    {0,0,0,0,0,0,0},
    {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30},
    {14,17,16,16,16,17,14}, {30,17,17,17,17,17,30},
    {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
    {14,17,16,23,17,17,15}, {17,17,17,31,17,17,17},
    {31,4,4,4,4,4,31}, {7,2,2,2,18,18,12},
    {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
    {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17},
    {14,17,17,17,17,17,14}, {30,17,17,30,16,16,16},
    {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},
    {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4},
    {17,17,17,17,17,17,14}, {17,17,17,17,17,10,4},
    {17,17,17,21,21,21,10}, {17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31},
    {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14},
    {14,17,1,2,4,8,31}, {30,1,1,14,1,1,30},
    {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30},
    {14,16,16,30,17,17,14}, {31,1,2,4,8,8,8},
    {14,17,17,14,17,17,14}, {14,17,17,15,1,1,14}
};

static int glyphIndex(char c) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    if (c == ' ') return 0;
    if (c >= 'A' && c <= 'Z') return 1 + (c - 'A');
    if (c >= '0' && c <= '9') return 27 + (c - '0');
    return 0;
}

static void putPixel(int x, int y, u16 colour) {
    if ((unsigned)x < SCREEN_W && (unsigned)y < SCREEN_H)
        drawFB[y * SCREEN_W + x] = colour;
}

static void fillRect(int x, int y, int w, int h, u16 colour) {
    int xx, yy;
    if (w <= 0 || h <= 0) return;
    for (yy=y; yy<y+h; yy++)
        for (xx=x; xx<x+w; xx++)
            putPixel(xx, yy, colour);
}

static void drawRect(int x, int y, int w, int h, u16 colour) {
    int i;
    if (w <= 0 || h <= 0) return;
    for (i=0; i<w; i++) {
        putPixel(x+i, y, colour);
        putPixel(x+i, y+h-1, colour);
    }
    for (i=0; i<h; i++) {
        putPixel(x, y+i, colour);
        putPixel(x+w-1, y+i, colour);
    }
}

static void drawLine(int x0, int y0, int x1, int y1, u16 colour) {
    int dx=x1-x0, dy=y1-y0;
    int steps=(dx<0 ? -dx : dx), sy=(dy<0 ? -dy : dy), i;
    if (sy > steps) steps=sy;
    if (steps == 0) { putPixel(x0,y0,colour); return; }
    for (i=0; i<=steps; i++)
        putPixel(x0 + dx*i/steps, y0 + dy*i/steps, colour);
}

static void drawText(int x, int y, const char *text, u16 colour, int scale) {
    int i, row, col;
    for (i=0; text[i]; i++) {
        int g = glyphIndex(text[i]);
        for (row=0; row<7; row++) {
            uint8_t bits = font[g][row];
            for (col=0; col<5; col++)
                if (bits & (1 << (4-col)))
                    fillRect(x+col*scale, y+row*scale, scale, scale, colour);
        }
        x += 6*scale;
    }
}

static void drawNumber(int x, int y, int value, u16 colour, int scale) {
    char buffer[20];
    snprintf(buffer, sizeof(buffer), "%d", value);
    drawText(x, y, buffer, colour, scale);
}

static void drawCircle(int cx, int cy, int radius, u16 colour) {
    int x,y;
    for (y=-radius; y<=radius; y++)
        for (x=-radius; x<=radius; x++)
            if (x*x+y*y <= radius*radius) putPixel(cx+x,cy+y,colour);
}

static void drawSymbol(int symbol, int cx, int cy, int size) {
    u16 gold=COL_GOLD, cyan=COL_CYAN, pink=C15(31,8,20);
    int r=size;
    switch (symbol) {
        case 0: /* STAR */
            drawLine(cx,cy-r,cx+r/3,cy-r/4,gold);
            drawLine(cx+r/3,cy-r/4,cx+r,cy-r/4,gold);
            drawLine(cx+r,cy-r/4,cx+r/3,cy+r/3,gold);
            drawLine(cx+r/3,cy+r/3,cx+r/2,cy+r,gold);
            drawLine(cx+r/2,cy+r,cx,cy+r/2,gold);
            drawLine(cx,cy+r/2,cx-r/2,cy+r,gold);
            drawLine(cx-r/2,cy+r,cx-r/3,cy+r/3,gold);
            drawLine(cx-r/3,cy+r/3,cx-r,cy-r/4,gold);
            drawLine(cx-r,cy-r/4,cx-r/3,cy-r/4,gold);
            drawLine(cx-r/3,cy-r/4,cx,cy-r,gold);
            break;
        case 1: /* COIN */
            drawCircle(cx,cy,r,gold);
            drawCircle(cx,cy,r-3,C15(18,11,1));
            drawText(cx-2,cy-3,"1",COL_WHITE,1);
            break;
        case 2: /* GEM */
            drawLine(cx-r,cy-r/3,cx-r/2,cy-r,cyan);
            drawLine(cx-r/2,cy-r,cx+r/2,cy-r,cyan);
            drawLine(cx+r/2,cy-r,cx+r,cy-r/3,cyan);
            drawLine(cx+r,cy-r/3,cx,cy+r,cyan);
            drawLine(cx,cy+r,cx-r,cy-r/3,cyan);
            drawLine(cx-r,cy-r/3,cx+r,cy-r/3,cyan);
            drawLine(cx-r/2,cy-r,cx,cy+r, COL_WHITE);
            break;
        case 3: /* CROWN */
            drawLine(cx-r,cy+r/2,cx-r,cy-r/2,gold);
            drawLine(cx-r,cy-r/2,cx-r/3,cy+r/5,gold);
            drawLine(cx-r/3,cy+r/5,cx,cy-r,gold);
            drawLine(cx,cy-r,cx+r/3,cy+r/5,gold);
            drawLine(cx+r/3,cy+r/5,cx+r,cy-r/2,gold);
            drawLine(cx+r,cy-r/2,cx+r,cy+r/2,gold);
            drawLine(cx-r,cy+r/2,cx+r,cy+r/2,gold);
            break;
        default: /* BELL */
            drawCircle(cx,cy-2,r-2,pink);
            fillRect(cx-r+2,cy-2,2*r-4,r,pink);
            fillRect(cx-r-1,cy+r-2,2*r+2,3,COL_WHITE);
            drawCircle(cx,cy+r+4,2,gold);
            break;
    }
}

static void drawPanel(int x,int y,int w,int h) {
    fillRect(x,y,w,h,COL_PANEL);
    drawRect(x,y,w,h,COL_MUTED);
}

static void drawProgressBar(int x,int y,int w,int h,int value,int max,u16 colour) {
    int inner;
    fillRect(x,y,w,h,COL_BG);
    drawRect(x,y,w,h,COL_MUTED);
    inner = max > 0 ? (w-2)*value/max : 0;
    if (inner < 0) inner=0;
    if (inner > w-2) inner=w-2;
    fillRect(x+1,y+1,inner,h-2,colour);
}

/* ------------------------------------------------------------------------- */
/* Game rules and economy                                                      */
/* ------------------------------------------------------------------------- */

static uint32_t random32(void) {
    rngState ^= rngState << 13;
    rngState ^= rngState >> 17;
    rngState ^= rngState << 5;
    return rngState;
}

static int randomRange(int maxExclusive) {
    if (maxExclusive <= 0) return 0;
    return (int)(random32() % (uint32_t)maxExclusive);
}

static int currentLuckChance(void) {
    int chance = upgradeLevel[0]*3 + jackLevel[1]*2;
    if (chance > 25) chance = 25;
    return chance;
}

static int estimatedOdds(void) {
    /* Rounded estimate for the five-symbol weighted draw used by this build. */
    return (9420 + currentLuckChance()*16 + 50) / 100;
}

static int scratchRubsNeeded(void) {
    int value = 6 - upgradeLevel[2] - cardBoost;
    if (value < 2) value = 2;
    return value;
}

static int unlockAt(int ticketIndex) {
    return tickets[ticketIndex].unlockAfterCards;
}

static bool ticketUnlocked(int ticketIndex) {
    return runCardsPlayed >= unlockAt(ticketIndex);
}

static int prizeBase(void) {
    int percent = 100 + upgradeLevel[1]*8 + jackLevel[2]*10;
    return tickets[selectedTicket].basePrize * percent / 100;
}

static void addEarnings(int amount) {
    if (amount <= 0) return;
    cash += amount;
    totalWon += amount;
    challengeProgress[2] += amount;
    if (!challengeClaimed[2] && challengeProgress[2] >= challengeTarget[2]) {
        challengeClaimed[2] = true;
        cash += challengeReward[2];
        totalWon += challengeReward[2];
    }
}

static void updateChallenge(int which, int amount) {
    if (which < 0 || which >= 3 || amount <= 0 || challengeClaimed[which]) return;
    challengeProgress[which] += amount;
    if (challengeProgress[which] >= challengeTarget[which]) {
        challengeClaimed[which] = true;
        cash += challengeReward[which];
        totalWon += challengeReward[which];
    }
}

static void createTicket(void) {
    int i;
    int luck = currentLuckChance();

    for (i=0; i<GRID_COUNT; i++) {
        if (i > 0 && randomRange(100) < luck) {
            int previous = randomRange(i);
            cells[i].symbol = cells[previous].symbol;
        } else {
            cells[i].symbol = randomRange(SYMBOL_COUNT);
        }
        cells[i].rubs = 0;
        cells[i].revealed = false;
    }

    revealedCount = 0;
    lastPrize = 0;
    lastResult = 0;
    lastMatchCount = 0;
    cardBoost = 0;
    cardActive = true;
    cardFinished = false;
    cardExpanded = false;
}

static int bestSymbolCount(void) {
    int counts[SYMBOL_COUNT] = {0,0,0,0,0};
    int i, best=0;
    for (i=0; i<GRID_COUNT; i++) counts[cells[i].symbol]++;
    for (i=0; i<SYMBOL_COUNT; i++) if (counts[i] > best) best=counts[i];
    return best;
}

static int calculatePrize(void) {
    int matches = bestSymbolCount();
    int base = prizeBase();

    lastMatchCount = matches;
    if (matches < 3) return 0;
    if (matches == 3) return base;
    if (matches == 4) return base*2;
    return base*5;
}

static void finishTicket(void) {
    int prize;

    prize = calculatePrize();
    cardActive = false;
    cardFinished = true;
    totalCardsPlayed++;
    runCardsPlayed++;
    updateChallenge(0,1);

    lastPrize = prize;
    if (prize > 0) {
        addEarnings(prize);
        lastResult = 1;
        if (prize > bestWin) bestWin=prize;
    } else {
        lastResult = 2;
    }

    saveGame();
}

static bool buyTicket(int index) {
    if (index < 0 || index >= TICKET_COUNT) return false;
    if (cardActive) return false;
    if (!ticketUnlocked(index) || cash < tickets[index].price) return false;

    selectedTicket = index;
    cash -= tickets[index].price;
    totalSpent += tickets[index].price;
    createTicket();
    saveGame();
    return true;
}

static void scratchCell(int index) {
    if (!cardActive || index < 0 || index >= GRID_COUNT) return;
    if (cells[index].revealed) return;

    cells[index].rubs++;
    if (cells[index].rubs >= scratchRubsNeeded()) {
        cells[index].revealed = true;
        revealedCount++;
        updateChallenge(1,1);
        if (revealedCount >= GRID_COUNT) finishTicket();
        else saveGame();
    }
}

static int normalUpgradeCost(int index) {
    return normalUpgradeBaseCost[index] * (upgradeLevel[index] + 1);
}

static void purchaseNormalUpgrade(int index) {
    int cost;
    if (index < 0 || index >= NORMAL_UPGRADES) return;
    if (upgradeLevel[index] >= normalUpgradeMax[index]) return;
    cost = normalUpgradeCost(index);
    if (cash < cost) return;

    cash -= cost;
    totalSpent += cost;
    upgradeLevel[index]++;
    saveGame();
}

static void purchaseJackUpgrade(int index) {
    if (index < 0 || index >= JACK_UPGRADES) return;
    if (jackLevel[index] >= jackUpgradeMax[index]) return;
    if (jackPoints < jackUpgradeCost[index]) return;

    jackPoints -= jackUpgradeCost[index];
    jackLevel[index]++;
    saveGame();
}

static void performPrestige(void) {
    int i;
    if (cash < 1500 || cardActive) return;

    prestigeCount++;
    jackPoints++;
    cash = 20 + jackLevel[0]*20;
    runCardsPlayed = 0;
    selectedTicket = 0;
    storeScroll = 0;
    cardFinished = false;
    cardExpanded = false;
    cardActive = false;
    revealedCount = 0;
    lastPrize = 0;
    lastResult = 0;
    lastMatchCount = 0;
    cardBoost = 0;
    challengeProgress[0] = challengeProgress[1] = challengeProgress[2] = 0;
    challengeClaimed[0] = challengeClaimed[1] = challengeClaimed[2] = false;
    for (i=0; i<NORMAL_UPGRADES; i++) upgradeLevel[i]=0;

    prestigeConfirm = false;
    topMode = 0;
    saveGame();
}

static void useBoost(void) {
    int cost;
    if (!cardActive || cardBoost) return;
    cost = tickets[selectedTicket].price / 5;
    if (cost < 1) cost=1;
    if (cash < cost) return;
    cash -= cost;
    totalSpent += cost;
    cardBoost = 1;
    saveGame();
}

static void toggleBot(void) {
    if (upgradeLevel[4] <= 0) return;
    botEnabled = !botEnabled;
}

/* ------------------------------------------------------------------------- */
/* Dishwashing activity                                                       */
/* ------------------------------------------------------------------------- */

static void finishDishwashing(void) {
    int reward = 12 + upgradeLevel[3]*4 + prestigeCount*2;
    washProgress = 0;
    washRewardFlash = 90;
    addEarnings(reward);
    saveGame();
}

static void rubDish(void) {
    int amount = 4 + upgradeLevel[3];
    washProgress += amount;
    if (washProgress >= 100) finishDishwashing();
}

/* ------------------------------------------------------------------------- */
/* Upper screen: Store, upgrades, stats, challenges, Prestige                  */
/* ------------------------------------------------------------------------- */

static void drawHeader(const char *title, const char *rightHint) {
    fillRect(0,0,SCREEN_W,30,COL_HEADER);
    fillRect(0,28,SCREEN_W,2,COL_CYAN);
    drawText(10,8,title,COL_GOLD,2);
    drawText(151,11,rightHint,COL_WHITE,1);
}

static void drawWallet(int x,int y,int w) {
    drawPanel(x,y,w,25);
    drawText(x+6,y+5,"CASH",COL_CYAN,1);
    drawText(x+6,y+14,"$",COL_WHITE,1);
    drawNumber(x+17,y+13,cash,COL_GOLD,1);
}

static void keepStoreSelectionVisible(void) {
    if (selectedTicket < storeScroll) storeScroll=selectedTicket;
    if (selectedTicket >= storeScroll+SHOP_VISIBLE)
        storeScroll=selectedTicket-SHOP_VISIBLE+1;
    if (storeScroll < 0) storeScroll=0;
    if (storeScroll > TICKET_COUNT-SHOP_VISIBLE)
        storeScroll=TICKET_COUNT-SHOP_VISIBLE;
}

static void drawStoreScreen(void) {
    int i, index, y;
    const TicketType *t;

    drawHeader("STORE","Y  UPGRADES");
    drawText(10,34,"TICKETS",COL_CYAN,1);
    drawWallet(164,33,84);

    for (i=0; i<SHOP_VISIBLE; i++) {
        index=storeScroll+i;
        y=48+i*27;
        if (index >= TICKET_COUNT) break;
        t=&tickets[index];

        if (index == selectedTicket) {
            fillRect(8,y,146,23,C15(11,24,31));
            drawRect(8,y,146,23,COL_CYAN);
        } else if (ticketUnlocked(index)) {
            fillRect(8,y,146,23,COL_PANEL2);
            drawRect(8,y,146,23,COL_MUTED);
        } else {
            fillRect(8,y,146,23,COL_LOCKED);
            drawRect(8,y,146,23,COL_MUTED);
        }

        drawText(14,y+7,t->name,
                 ticketUnlocked(index)?COL_WHITE:COL_MUTED,1);
        if (ticketUnlocked(index)) {
            drawText(104,y+7,"$",COL_CYAN,1);
            drawNumber(113,y+7,t->price,COL_GOLD,1);
        } else {
            drawText(103,y+7,"LOCK",COL_MUTED,1);
        }
    }

    t=&tickets[selectedTicket];
    drawPanel(164,62,84,84);
    drawText(170,69,"SELECTED",COL_CYAN,1);
    drawText(170,82,t->name,COL_WHITE,1);
    drawText(170,96,"PRICE",COL_CYAN,1);
    drawNumber(211,96,t->price,COL_GOLD,1);
    drawText(170,109,"BASE WIN",COL_CYAN,1);
    drawNumber(211,109,t->basePrize,COL_WHITE,1);

    if (ticketUnlocked(selectedTicket)) {
        fillRect(164,151,84,25,COL_GREEN);
        drawRect(164,151,84,25,COL_WHITE);
        drawText(186,160,"BUY",COL_WHITE,1);
    } else {
        fillRect(164,151,84,25,COL_LOCKED);
        drawRect(164,151,84,25,COL_MUTED);
        drawText(172,159,"PLAY",COL_MUTED,1);
        drawNumber(198,159,t->unlockAfterCards,COL_MUTED,1);
    }

    drawText(10,187,"UP DOWN PICK   A BUY",COL_WHITE,1);
    if (saveAvailable) drawText(168,187,"SAVE ON",COL_GREEN,1);
    else drawText(174,187,"NO SAVE",COL_GOLD,1);
}

static void drawUpgradesScreen(void) {
    int i, y;

    drawHeader("UPGRADES","Y  STORE");
    drawWallet(164,33,84);

    fillRect(8,33,145,18,COL_PANEL);
    if (upgradePage==0) {
        fillRect(9,34,69,16,COL_BLUE);
        drawText(16,39,"RUN",COL_GOLD,1);
        drawText(88,39,"JACK",COL_CYAN,1);
    } else {
        drawText(16,39,"RUN",COL_CYAN,1);
        fillRect(81,34,69,16,COL_BLUE);
        drawText(88,39,"JACK",COL_GOLD,1);
    }

    if (upgradePage==0) {
        for (i=0; i<NORMAL_UPGRADES; i++) {
            y=55+i*25;
            fillRect(8,y,145,22,i==selectedUpgrade?C15(10,22,30):COL_PANEL2);
            drawRect(8,y,145,22,i==selectedUpgrade?COL_CYAN:COL_MUTED);
            drawText(13,y+3,normalUpgradeNames[i],COL_WHITE,1);
            drawText(13,y+13,normalUpgradeDesc[i],COL_CYAN,1);
            drawNumber(131,y+5,upgradeLevel[i],COL_GOLD,1);
        }
        drawPanel(164,62,84,84);
        drawText(170,69,"LEVEL",COL_CYAN,1);
        drawNumber(211,69,upgradeLevel[selectedUpgrade],COL_GOLD,1);
        drawText(170,84,"COST",COL_CYAN,1);
        if (upgradeLevel[selectedUpgrade] >= normalUpgradeMax[selectedUpgrade]) {
            drawText(170,97,"MAX LEVEL",COL_GREEN,1);
        } else {
            drawNumber(211,84,normalUpgradeCost(selectedUpgrade),COL_WHITE,1);
            drawText(170,104,"MAX",COL_CYAN,1);
            drawNumber(211,104,normalUpgradeMax[selectedUpgrade],COL_WHITE,1);
        }
        fillRect(164,151,84,25,COL_GREEN);
        drawRect(164,151,84,25,COL_WHITE);
        drawText(180,160,"UPGRADE",COL_WHITE,1);
    } else {
        for (i=0; i<JACK_UPGRADES; i++) {
            y=61+i*34;
            fillRect(8,y,145,29,i==selectedUpgrade?C15(20,13,4):COL_PANEL2);
            drawRect(8,y,145,29,i==selectedUpgrade?COL_GOLD:COL_MUTED);
            drawText(13,y+4,jackUpgradeNames[i],COL_WHITE,1);
            drawText(13,y+16,jackUpgradeDesc[i],COL_CYAN,1);
            drawNumber(131,y+6,jackLevel[i],COL_GOLD,1);
        }
        drawPanel(164,62,84,84);
        drawText(170,69,"JACK PTS",COL_CYAN,1);
        drawNumber(220,69,jackPoints,COL_GOLD,1);
        drawText(170,87,"COST",COL_CYAN,1);
        drawNumber(220,87,jackUpgradeCost[selectedUpgrade],COL_WHITE,1);
        drawText(170,105,"LEVEL",COL_CYAN,1);
        drawNumber(220,105,jackLevel[selectedUpgrade],COL_WHITE,1);
        fillRect(164,151,84,25,COL_GREEN);
        drawRect(164,151,84,25,COL_WHITE);
        drawText(180,160,"UPGRADE",COL_WHITE,1);
    }

    drawText(10,187,"UP DOWN PICK  A BUY",COL_WHITE,1);
    drawText(171,187,"LEFT RIGHT TAB",COL_CYAN,1);
}

static void drawStatsScreen(void) {
    drawHeader("STATISTICS","SELECT NEXT");
    drawPanel(10,39,236,139);

    drawText(21,49,"CASH",COL_CYAN,1);
    drawNumber(168,48,cash,COL_GOLD,1);
    drawText(21,68,"TOTAL WON",COL_CYAN,1);
    drawNumber(168,67,totalWon,COL_WHITE,1);
    drawText(21,87,"TOTAL SPENT",COL_CYAN,1);
    drawNumber(168,86,totalSpent,COL_WHITE,1);
    drawText(21,106,"CARDS PLAYED",COL_CYAN,1);
    drawNumber(168,105,totalCardsPlayed,COL_WHITE,1);
    drawText(21,125,"BEST WIN",COL_CYAN,1);
    drawNumber(168,124,bestWin,COL_GOLD,1);
    drawText(21,144,"PRESTIGE",COL_CYAN,1);
    drawNumber(168,143,prestigeCount,COL_WHITE,1);
    drawText(21,163,"JACK POINTS",COL_CYAN,1);
    drawNumber(168,162,jackPoints,COL_GOLD,1);
}

static void drawChallengesScreen(void) {
    int i, y;
    drawHeader("CHALLENGES","SELECT NEXT");
    for (i=0; i<3; i++) {
        y=42+i*47;
        drawPanel(10,y,236,40);
        drawText(18,y+5,challengeName[i],COL_WHITE,1);
        drawNumber(191,y+5,challengeProgress[i],COL_GOLD,1);
        drawText(212,y+5,"/",COL_WHITE,1);
        drawNumber(222,y+5,challengeTarget[i],COL_WHITE,1);
        drawProgressBar(18,y+22,166,9,challengeProgress[i],challengeTarget[i],
                        challengeClaimed[i]?COL_GREEN:COL_CYAN);
        if (challengeClaimed[i]) {
            drawText(192,y+24,"DONE",COL_GREEN,1);
        } else {
            drawText(192,y+24,"REWARD",COL_CYAN,1);
            drawNumber(228,y+24,challengeReward[i],COL_GOLD,1);
        }
    }
    drawText(13,187,"COMPLETE OBJECTIVES FOR CASH",COL_GOLD,1);
}

static void drawPrestigeScreen(void) {
    drawHeader("PRESTIGE","R  OPEN");
    drawPanel(12,40,232,126);
    drawText(27,52,"REQUIRES CASH 1500",COL_GOLD,1);
    drawText(27,73,"RESET RUN UPGRADES",COL_WHITE,1);
    drawText(27,91,"RESET CARD UNLOCKS",COL_WHITE,1);
    drawText(27,109,"KEEP LIFETIME STATS",COL_CYAN,1);
    drawText(27,127,"GAIN 1 JACK POINT",COL_GOLD,1);
    drawText(27,139,"YOUR CASH",COL_CYAN,1);
    drawNumber(104,139,cash,COL_WHITE,1);
    drawText(143,139,"/ 1500",COL_GOLD,1);
    drawProgressBar(27,151,200,7,cash,1500,COL_GOLD);
    if (prestigeConfirm) {
        fillRect(17,163,222,25,COL_GREEN);
        drawRect(17,163,222,25,COL_WHITE);
        drawText(31,172,"A CONFIRM  B CANCEL",COL_WHITE,1);
    } else if (cash >= 1500) {
        drawText(24,174,"PRESS R TO PREPARE",COL_CYAN,1);
    } else {
        drawText(24,174,"EARN MORE CASH FIRST",COL_GOLD,1);
    }
}

static void drawUpperScreen(void) {
    drawFB=upperFB;
    fillRect(0,0,SCREEN_W,SCREEN_H,COL_BG);

    if (topMode==1) drawStatsScreen();
    else if (topMode==2) drawChallengesScreen();
    else if (topMode==3) drawPrestigeScreen();
    else if (upperPanel==0) drawStoreScreen();
    else drawUpgradesScreen();

    if (saveFlash>0) {
        fillRect(184,2,68,15,saveAvailable?COL_GREEN:COL_PANEL2);
        drawText(189,6,saveAvailable?"SAVED":"RAM ONLY",
                 saveAvailable?COL_WHITE:COL_GOLD,1);
    }
}

/* ------------------------------------------------------------------------- */
/* Lower screen: ticket, full-screen scratch mode, tools and dishwashing      */
/* ------------------------------------------------------------------------- */

static void drawMascot(int cx,int cy) {
    /* Small original ticket mascot mark: an ink-pot/spark character. */
    drawCircle(cx,cy,13,COL_GOLD);
    drawCircle(cx,cy,9,COL_PANEL);
    drawCircle(cx-4,cy-2,2,COL_WHITE);
    drawCircle(cx+4,cy-2,2,COL_WHITE);
    drawLine(cx-5,cy+5,cx,cy+8,COL_CYAN);
    drawLine(cx,cy+8,cx+5,cy+5,COL_CYAN);
    drawLine(cx+12,cy-12,cx+20,cy-20,COL_GOLD);
    drawLine(cx+20,cy-20,cx+18,cy-12,COL_GOLD);
    drawLine(cx+18,cy-12,cx+12,cy-12,COL_GOLD);
}

static void drawTinyCell(int index,int x,int y,int w,int h) {
    fillRect(x,y,w,h,COL_BG);
    drawRect(x,y,w,h,COL_SILVER);
    if (cells[index].revealed) {
        drawSymbol(cells[index].symbol,x+w/2,y+h/2,8);
    } else {
        int k;
        for (k=0;k<8;k++) {
            int px=x+3+(k*11+index*3)%(w-6);
            int py=y+3+(k*7+index*5)%(h-6);
            putPixel(px,py,COL_SILVER);
        }
    }
}

static void drawTicketPreview(void) {
    int i,x,y;
    drawFB=lowerFB;
    fillRect(0,0,SCREEN_W,SCREEN_H,COL_BG);
    fillRect(0,0,SCREEN_W,29,COL_HEADER);
    fillRect(0,28,SCREEN_W,2,COL_CYAN);
    drawText(38,8,"SCRITCHY SCRATCHY",COL_WHITE,2);

    if (!cardActive && !cardFinished) {
        drawPanel(30,39,196,112);
        drawMascot(128,69);
        drawText(61,92,"YOUR NEXT TICKET",COL_GOLD,1);
        drawText(58,108,"CHOOSE FROM STORE",COL_WHITE,1);
        drawText(57,125,"PRESS A TO BUY",COL_CYAN,1);
        drawText(14,160,"CASH",COL_CYAN,1);
        drawText(49,159,"$",COL_WHITE,1);
        drawNumber(58,158,cash,COL_GOLD,1);
    } else {
        fillRect(43,34,170,124,COL_PANEL2);
        fillRect(46,37,164,118,tickets[selectedTicket].colour);
        drawRect(43,34,170,124,COL_WHITE);
        drawMascot(128,56);
        drawText(128-(int)strlen(tickets[selectedTicket].name)*3,76,
                 tickets[selectedTicket].name,COL_WHITE,1);

        for (i=0;i<GRID_COUNT;i++) {
            x=61+(i%3)*45;
            y=87+(i/3)*20;
            drawTinyCell(i,x,y,39,16);
        }
        drawText(70,151,cardFinished?"RESULT READY":"TAP CARD TO OPEN",
                 cardFinished?COL_GOLD:COL_CYAN,1);
    }

    /* Tool buttons along the lower edge, matching the reference sketch. */
    fillRect(4,166,78,22,COL_PANEL);
    drawRect(4,166,78,22,COL_CYAN);
    drawText(17,174,"BOOST",COL_GOLD,1);

    fillRect(89,166,78,22,COL_PANEL);
    drawRect(89,166,78,22,COL_CYAN);
    drawText(107,174,"WASH",COL_WHITE,1);

    fillRect(174,166,78,22,COL_PANEL);
    drawRect(174,166,78,22,COL_CYAN);
    drawText(181,174,"BOT",COL_WHITE,1);
    if (upgradeLevel[4] > 0)
        drawText(210,174,botEnabled?"ON":"OFF",botEnabled?COL_GREEN:COL_RED,1);
    else
        drawText(210,174,"LOCK",COL_MUTED,1);
}

static void drawExpandedTicket(void) {
    int i,x,y;
    int odds=estimatedOdds();
    int best=bestSymbolCount();

    drawFB=lowerFB;
    fillRect(0,0,SCREEN_W,SCREEN_H,COL_BG);

    fillRect(0,0,SCREEN_W,27,COL_HEADER);
    fillRect(0,26,SCREEN_W,2,COL_CYAN);
    drawText(9,8,tickets[selectedTicket].name,COL_GOLD,1);
    drawText(132,8,cardActive?"SCRATCH TICKET":"TICKET RESULT",
             COL_CYAN,1);

    /* Left information strip: estimated odds, luck and win rules. */
    fillRect(3,34,55,126,COL_PANEL);
    drawRect(3,34,55,126,COL_MUTED);
    drawText(7,40,"ODDS",COL_CYAN,1);
    drawNumber(7,51,odds,COL_GOLD,1);
    drawText(25,51,"%",COL_WHITE,1);
    drawText(7,66,"LUCK",COL_CYAN,1);
    drawNumber(7,77,currentLuckChance(),COL_GOLD,1);
    drawText(7,94,"3 = 1X",COL_WHITE,1);
    drawText(7,108,"4 = 2X",COL_WHITE,1);
    drawText(7,122,"5+ = 5X",COL_WHITE,1);
    drawText(7,141,"BEST",COL_CYAN,1);
    drawNumber(37,141,best,COL_GOLD,1);

    /* Three-by-three scratch grid takes most of the touch screen. */
    for (i=0;i<GRID_COUNT;i++) {
        x=64+(i%3)*63;
        y=35+(i/3)*40;
        fillRect(x,y,59,36,COL_PANEL);
        drawRect(x,y,59,36,COL_SILVER);
        if (cells[i].revealed) {
            fillRect(x+2,y+2,55,32,COL_BLUE);
            drawSymbol(cells[i].symbol,x+29,y+18,11);
            drawText(x+3,y+27,symbolNames[cells[i].symbol],COL_WHITE,1);
        } else {
            fillRect(x+2,y+2,55,32,C15(22,24,27));
            /* Scratch coating has visible flecks and a shrinking cover. */
            {
                int k, remaining=scratchRubsNeeded()-cells[i].rubs;
                for (k=0;k<18;k++) {
                    if (k<remaining*3) {
                        int px=x+4+(k*13+i*7)%51;
                        int py=y+4+(k*9+i*5)%27;
                        putPixel(px,py,COL_SILVER);
                    }
                }
            }
            drawText(x+26,y+14,"?",COL_BG,1);
        }
    }

    fillRect(3,164,249,24,COL_PANEL);
    drawRect(3,164,249,24,COL_MUTED);
    drawText(9,172,"REVEALED",COL_WHITE,1);
    drawNumber(67,171,revealedCount,COL_GOLD,1);
    drawText(81,172,"/ 9",COL_WHITE,1);

    if (cardActive) {
        drawText(112,172,"RUB WITH STYLUS",COL_CYAN,1);
        if (upgradeLevel[4] && botEnabled) drawText(202,172,"BOT",COL_GREEN,1);
    } else if (lastResult==1) {
        drawText(112,172,"WON",COL_GOLD,1);
        drawNumber(145,171,lastPrize,COL_GOLD,1);
        drawText(196,172,"A NEXT",COL_WHITE,1);
    } else {
        drawText(112,172,"NO MATCH",COL_RED,1);
        drawText(196,172,"A NEXT",COL_WHITE,1);
    }
}

static void drawDishwashing(void) {
    drawFB=lowerFB;
    fillRect(0,0,SCREEN_W,SCREEN_H,COL_BG);
    fillRect(0,0,SCREEN_W,29,COL_HEADER);
    fillRect(0,28,SCREEN_W,2,COL_CYAN);
    drawText(62,8,"DISHWASHING",COL_GOLD,2);

    drawPanel(17,39,222,118);
    drawText(43,49,"RUB THE SPONGE",COL_WHITE,1);

    /* Sponge and plate illustration. */
    drawCircle(128,105,36,COL_SILVER);
    drawCircle(128,105,28,COL_WHITE);
    fillRect(88,91,80,28,C15(27,28,29));
    drawRect(88,91,80,28,COL_GOLD);
    drawText(105,101,"SPONGE",COL_BLUE,1);

    drawProgressBar(26,139,204,10,washProgress,100,COL_CYAN);
    drawText(17,166,"CLEAN",COL_CYAN,1);
    drawNumber(55,165,washProgress,COL_GOLD,1);
    drawText(77,166,"%",COL_WHITE,1);
    if (washRewardFlash>0) {
        drawText(119,166,"CLEAN BONUS!",COL_GREEN,1);
    } else {
        drawText(119,166,"RUB WITH STYLUS",COL_WHITE,1);
    }
    drawText(17,183,"B BACK",COL_WHITE,1);
}

static void copyFB(u16 *dst16, const u16 *src16) {
    u32 *dst = (u32 *)dst16;
    const u32 *src = (const u32 *)src16;
    int i;
    for (i=0; i<(SCREEN_W*SCREEN_H)/2; i++) dst[i]=src[i];
}

static void renderScreens(void) {
    drawTicketPreview();
    if (lowerMode==1) drawDishwashing();
    else if (cardExpanded && (cardActive || cardFinished))
        drawExpandedTicket();

    drawUpperScreen();
    copyFB(VRAM_A,lowerFB);
    copyFB(upperVRAM,upperFB);
}

/* ------------------------------------------------------------------------- */
/* Input and interaction                                                       */
/* ------------------------------------------------------------------------- */

static int expandedCellAt(int x,int y) {
    int col,row;
    if (x<64 || y<35) return -1;
    col=(x-64)/63;
    row=(y-35)/40;
    if (col<0 || col>2 || row<0 || row>2) return -1;
    if (x>=64+col*63+59 || y>=35+row*40+36) return -1;
    return row*3+col;
}

static void selectTicketDelta(int direction) {
    int next=selectedTicket+direction;
    if (next<0) next=0;
    if (next>=TICKET_COUNT) next=TICKET_COUNT-1;
    selectedTicket=next;
    keepStoreSelectionVisible();
}

static void selectUpgradeDelta(int direction) {
    int max=(upgradePage==0)?NORMAL_UPGRADES:JACK_UPGRADES;
    selectedUpgrade+=direction;
    if (selectedUpgrade<0) selectedUpgrade=max-1;
    if (selectedUpgrade>=max) selectedUpgrade=0;
}

static void enterDishwashing(void) {
    lowerMode=1;
    cardExpanded=false;
}

static void leaveDishwashing(void) {
    lowerMode=0;
}

static void handleActionButton(void) {
    if (topMode==3 && prestigeConfirm) {
        performPrestige();
        return;
    }

    if (topMode==0 && upperPanel==1) {
        if (upgradePage==0) purchaseNormalUpgrade(selectedUpgrade);
        else purchaseJackUpgrade(selectedUpgrade);
        return;
    }

    if (topMode!=0 || upperPanel!=0) return;

    if (cardActive) {
        if (!cardExpanded) cardExpanded=true;
        return;
    }
    if (cardFinished) {
        buyTicket(selectedTicket);
        return;
    }
    buyTicket(selectedTicket);
}

static void handleTouch(int x,int y) {
    if (lowerMode==1) {
        if (x>=20 && x<=236 && y>=65 && y<=150) rubDish();
        return;
    }

    if (cardActive || cardFinished) {
        if (!cardExpanded) {
            if (x>=43 && x<=213 && y>=34 && y<=158)
                cardExpanded=true;
        } else if (cardActive) {
            int index=expandedCellAt(x,y);
            if (index>=0) scratchCell(index);
        }

        /* Buttons in the bottom tool strip of the compact ticket view. */
        if (!cardExpanded && y>=166) {
            if (x>=4 && x<83) useBoost();
            else if (x>=89 && x<168) enterDishwashing();
            else if (x>=174 && x<253) toggleBot();
        }
    } else {
        if (y>=166) {
            if (x>=89 && x<168) enterDishwashing();
            else if (x>=174 && x<253) toggleBot();
        }
    }
}

int main(void) {
    touchPosition touch;
    int i;

    /* Storage is optional: absence of an SD/DLDI device must not stop play. */
    initStorage();

    /* Keep this exact dual-screen setup: it is the arrangement already
       confirmed working in the user's BlocksDS build and emulator test. */
    videoSetMode(MODE_FB0);
    vramSetBankA(VRAM_A_LCD);

    videoSetModeSub(MODE_5_2D);
    vramSetBankC(VRAM_C_SUB_BG);
    {
        int bg = bgInitSub(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
        upperVRAM = bgGetGfxPtr(bg);
        for (i=0; i<256*256; i++) upperVRAM[i]=COL_BG;
    }
    bgUpdate();
    lcdMainOnBottom();

    rngState ^= (uint32_t)timerElapsed(0) ^ (uint32_t)REG_VCOUNT;
    if (rngState==0) rngState=0x91A72BCDu;

    if (!cardActive && !cardFinished) {
        for (i=0; i<GRID_COUNT; i++) {
            cells[i].symbol=0;
            cells[i].rubs=0;
            cells[i].revealed=false;
        }
    }

    renderScreens();

    while (1) {
        u32 down, held;
        scanKeys();
        touchRead(&touch);
        down=keysDown();
        held=keysHeld();

        /* START is a safe manual save, not a destructive game reset. */
        if (down & KEY_START) saveGame();

        /* Y always switches the upper panel between Store and Upgrades. */
        if (down & KEY_Y) {
            upperPanel ^= 1;
            topMode=0;
            prestigeConfirm=false;
            selectedUpgrade=0;
        }

        /* SELECT cycles the top information pages. */
        if (down & KEY_SELECT) {
            topMode++;
            if (topMode>2) topMode=0;
            prestigeConfirm=false;
        }

        if (down & KEY_R) {
            if (topMode==3) {
                prestigeConfirm=(cash>=1500)?!prestigeConfirm:false;
            } else if (!cardActive) {
                topMode=3;
                prestigeConfirm=false;
            }
        }

        if (topMode==3) {
            if (prestigeConfirm && (down & KEY_A)) performPrestige();
            if (down & KEY_B) {
                prestigeConfirm=false;
                topMode=0;
            }
        } else if (topMode==0) {
            if (upperPanel==0) {
                if (down & KEY_UP) selectTicketDelta(-1);
                if (down & KEY_DOWN) selectTicketDelta(1);
            } else {
                if (down & KEY_LEFT) { upgradePage=0; selectedUpgrade=0; }
                if (down & KEY_RIGHT) { upgradePage=1; selectedUpgrade=0; }
                if (down & KEY_UP) selectUpgradeDelta(-1);
                if (down & KEY_DOWN) selectUpgradeDelta(1);
            }

            if ((down & KEY_A) || (down & KEY_X)) handleActionButton();
        }

        if (down & KEY_L) {
            if (lowerMode==1) leaveDishwashing();
            else enterDishwashing();
        }

        if (lowerMode==1 && (down & KEY_B)) leaveDishwashing();

        if (lowerMode==0 && (down & KEY_B)) {
            if (cardExpanded) cardExpanded=false;
            else if (topMode==3) { prestigeConfirm=false; topMode=0; }
        }

        /* Touch repeats are deliberately throttled to avoid instant reveals. */
        if (held & KEY_TOUCH) {
            if (touchCooldown>0) touchCooldown--;
            else {
                handleTouch(touch.px,touch.py);
                touchCooldown = (lowerMode==1)?2:3;
            }
        } else {
            touchCooldown=0;
        }

        /* Owned Scratch Bot automatically works on one unrevealed cell at a time. */
        if (cardActive && upgradeLevel[4]>0 && botEnabled) {
            botFrame++;
            if (botFrame>=24) {
                botFrame=0;
                for (i=0;i<GRID_COUNT;i++) {
                    if (!cells[i].revealed) {
                        scratchCell(i);
                        break;
                    }
                }
            }
        } else {
            botFrame=0;
        }

        if (washRewardFlash>0) washRewardFlash--;
        if (saveFlash>0) saveFlash--;

        if ((frameCounter & 1)==0) renderScreens();
        frameCounter++;
        swiWaitForVBlank();
    }

    return 0;
}
