/*
 * SCRITCHY SCRATCHY - NINTENDO DS / DSi
 * Reconstructed single-file port, using the user's gameplay recordings and
 * source-data tables extracted from the supplied Unity APK.
 *
 * DISPLAY: retains the proven BlocksDS arrangement:
 *   VRAM A / MODE_FB0 = lower touchscreen
 *   VRAM C / SUB bitmap BG3 = upper information screen
 *
 * CONTROLS:
 *   Y             STORE <-> UPGRADES on upper screen
 *   UP / DOWN     choose ticket, gadget, upgrade or challenge
 *   LEFT / RIGHT  change upgrade category or store category
 *   A             buy, cash out, claim, confirm
 *   B             back / cash out / close overlay
 *   X             cycle Tickets / Lucky Bags / Shuffle in STORE
 *   L             open / close dishwashing
 *   R             prestige panel
 *   SELECT        statistics / challenges / achievements / phone
 *   START         save now
 *   STYLUS        scratch ticket slots; rub the plate; tap bottom toolbar
 *
 * VISUAL LAYOUT:
 *   Top screen: dark shop sidebar, wooden tabletop preview, symbol-odds panel,
 *               right-side gadget cards, STORE / UPGRADES toggle.
 *   Bottom screen: large themed scratch ticket, odds rail, cash-out area,
 *                  and WASH / MAT / TRASH / PHONE / MACHINE controls.
 *
 * SOURCE DATA:
 *   Main ticket and symbol definitions, ticket prices / luck / hardness /
 *   XP / blocked-slot ranges, all 43 upgrades, 35 perks, 9 challenge rules,
 *   5 Lucky Bags and 5 Shuffle tiers are copied as data from the supplied APK.
 *
 * LIMITS:
 *   The APK is IL2CPP, not a distributable C# source project. This file
 *   reimplements game behaviour in C for libnds. Some Unity-only timings,
 *   animated prefabs and exact RNG internals cannot be recovered from data
 *   alone; DS-friendly equivalents are used where stated in code.
 */

#include <nds.h>
#include <fat.h>
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

/* ------------------------------------------------------------------------- */
/* Screen, colours, display buffers                                            */
/* ------------------------------------------------------------------------- */

#define SCREEN_W 256
#define SCREEN_H 192
#define MAX_CARD_SLOTS 24
#define MAX_TICKETS 25
#define MAX_SYMBOLS 122
#define MAX_UPGRADES 43
#define MAX_PERKS 35
#define MAX_CHALLENGES 9
#define STORE_ROWS 6
#define UPGRADE_ROWS 6
#define SAVE_MAGIC 0x53435254u
#define SAVE_VERSION 8u
#define C15(r,g,b) ((u16)(RGB15((r),(g),(b)) | BIT(15)))

static u16 __attribute__((aligned(4))) bottomFB[SCREEN_W*SCREEN_H];
static u16 __attribute__((aligned(4))) topFB[SCREEN_W*SCREEN_H];
static u16 *drawTarget = bottomFB;
static u16 *topVRAM = 0;

static const u16 BG       = C15(2,3,8);
static const u16 BLACK    = C15(0,0,0);
static const u16 WHITE    = C15(31,31,31);
static const u16 MUTED    = C15(16,19,27);
static const u16 CYAN     = C15(7,25,31);
static const u16 GOLD     = C15(31,22,3);
static const u16 GREEN    = C15(7,27,13);
static const u16 RED      = C15(31,6,9);
static const u16 SILVER   = C15(26,28,30);
static const u16 COATING  = C15(22,24,27);
static const u16 ORANGE   = C15(31,13,2);

typedef struct {
    const char *id;
    const char *description;
    double price;
    int hardness;
    int baseLuck;
    double scratchRatio;
    int xpNeeded;
    double xpIncreaseMult;
    double valueMultIncrease;
    int catalog;
    int blockedMin;
    int blockedMax;
    int symbolStart;
    int symbolCount;
    double unlockMoney;
} TicketDef;

typedef struct {
    const char *id;
    double value;
    int countNeeded;
    int maxCount;
    double chances[7];
    int type; /* -1 bad, 0 dud, 1 small, 2 jackpot, 4 multiplier */
} SymbolDef;

typedef struct {
    const char *id;
    int maxLevel;
    double basePrice;
    double priceIncrease;
    int operatorCode;
    double valueIncrease;
    int panelIndex;
} UpgradeDef;

typedef struct {
    const char *id;
    const char *type;
    const char *description;
    double price;
    double priceIncrease;
    int maxCount;
    double value;
} PerkDef;

typedef struct {
    const char *id;
    const char *description;
    const char *goal;
    const char *rules;
    const char *reward;
} ChallengeDef;

typedef struct {
    const char *id;
    double price;
    int minCount;
    int maxCount;
    int choiceStart;
    int choiceCount;
} LuckyBagDef;

typedef struct {
    int ticketIndex;
    double weight;
} BagChoice;

typedef struct {
    const char *id;
    double price;
    int baseLuck;
    int choiceStart;
    int choiceCount;
} ShuffleTierDef;

/* DATA TABLES: extracted from the uploaded APK package. */
static const TicketDef ticketData[MAX_TICKETS] = {
    {"Day Job", "It's not much but it's honest work", 1.0, 99999, 0, 0.98, 5, 1.5, 1.5, 0, 0, 0, 0, 3, 0.0},
    {"Two Win", "Match 2 to WIN", 10.0, 0, 0, 0.6, 5, 1.2, 1.3, 1, 0, 1, 3, 3, 10.0},
    {"Mini Scratch", "Match 3 to WIN", 100.0, 1, 1, 0.6, 10, 1.2, 1.3, 1, 1, 2, 6, 4, 100.0},
    {"Apple Tree", "Earn $ for each apple you find but watch out for worms!", 2000.0, 2, 3, 0.6, 10, 1.2, 1.3, 1, 0, 4, 10, 7, 2000.0},
    {"Quick Cash", "Match 3 to WIN", 10000.0, 3, 4, 0.6, 10, 1.2, 1.3, 1, 1, 4, 17, 6, 10000.0},
    {"Lucky Cat", "Watch out for fish bones!", 300000.0, 4, 6, 0.6, 10, 1.2, 1.3, 1, 0, 4, 23, 5, 300000.0},
    {"Final Chance", "Chance to win everything!", 50000000.0, 5, 0, 0.6, 999999, 1.0, 1.0, 1, 0, 0, 28, 1, 50000000.0},
    {"Sand Dollars", "Find treasure in the sand. Match 3 to WIN", 20000000.0, 5, 9, 0.6, 10, 1.2, 1.3, 2, 2, 6, 29, 7, 20000000.0},
    {"Scratch My Back", "Feed the turtle. Its favorite food is jellyfish but be careful because plastic bags look similar", 500000000.0, 6, 11, 0.6, 10, 1.2, 1.3, 2, 0, 6, 36, 5, 500000000.0},
    {"Snake Eyes", "Match the amount of eyes with dice of that kind but avoid the ones", 10000000000.0, 7, 13, 0.85, 10, 1.2, 1.3, 2, 0, 1, 41, 6, 10000000000.0},
    {"The Bomb", "Match 2 lights to win!", 200000000000.0, 8, 15, 0.6, 10, 1.2, 1.3, 2, 1, 6, 47, 5, 200000000000.0},
    {"Final Chance_2", "Chance to win everything!", 5000000000000.0, 9, 0, 0.6, 999999, 1.0, 1.0, 2, 0, 0, 52, 1, 5000000000000.0},
    {"Bank Break", "Break into the bank vault to see what's inside", 200000000000000.0, 9, 19, 0.6, 10, 1.2, 1.3, 3, 0, 1, 53, 6, 200000000000000.0},
    {"Xmas Countdown", "24 days till Xmas. Match symbols to win! Have you been good this year?", 10000000000000000.0, 10, 22, 0.6, 10, 1.2, 1.3, 3, 0, 12, 59, 6, 10000000000000000.0},
    {"Thrift Store", "What fashion treasures can you find in the Clothing Club? Don't bring home moths!", 500000000000000000.0, 11, 24, 0.6, 10, 1.2, 1.3, 3, 0, 4, 65, 5, 500000000000000000.0},
    {"Berry Picking", "Pick delicious berries and get multipliers to make your prizes go wild but watch out for worms!", 2e+19, 12, 26, 0.6, 10, 1.2, 1.3, 3, 0, 8, 70, 9, 2e+19},
    {"Final Chance_3", "Chance to win everything!", 1e+21, 13, 0, 0.6, 999999, 1.0, 1.0, 3, 0, 0, 79, 1, 1e+21},
    {"Trick or Treat", "Find the best candy to share. Match 2 to WIN", 6e+22, 14, 31, 0.6, 10, 1.2, 1.3, 4, 0, 1, 80, 4, 1e+23},
    {"Slot Machine", "Match 3 slots to get a prize and match 3 multipliers to make them even better!", 5e+24, 15, 34, 0.6, 10, 1.2, 1.3, 4, 0, 3, 84, 7, 5e+24},
    {"To the Moon", "Time to win the stock market but look out for market crashes", 8e+26, 16, 37, 0.6, 10, 1.2, 1.3, 4, 1, 4, 91, 5, 8e+26},
    {"Booster Pack", "Get the rarest cards and multiply them with shiny cards", 3e+28, 17, 40, 0.6, 10, 1.2, 1.3, 4, 0, 2, 96, 9, 3e+28},
    {"Final Chance_4", "Chance to win everything!", 1e+30, 18, 0, 0.6, 999999, 1.0, 1.0, 4, 0, 0, 105, 1, 1e+30},
    {"Runestone", "An ancient stone brimming with magic. Too hard to scratch by hand or machine", 1e+33, 99999, 45, 0.6, 5, 1.2, 1.3, 5, 0, 0, 106, 5, 1e+30},
    {"Hand of Death", "Play a game with death. Match 2 to win, but an ace will cost you your soul!", 1e+37, 16, 52, 0.6, 10, 1.2, 1.3, 5, 0, 0, 111, 6, 1e+37},
    {"Internal Documents", "Letters from an unknown sender. Some of these look really old", 1e+41, 17, 58, 0.6, 10, 1.2, 1.3, 5, 0, 0, 117, 5, 1e+41},
};

static const SymbolDef symbolData[MAX_SYMBOLS] = {
    {"Clean", 2.0, 1, 1, {850.0, 850.0, 850.0, 850.0, 850.0, 850.0, 850.0}, 1},
    {"Broken", -2.0, 1, 1, {100.0, 100.0, 100.0, 100.0, 100.0, 100.0, 100.0}, -1},
    {"Gold Ring_DJ", 25.0, 1, 1, {50.0, 50.0, 50.0, 50.0, 50.0, 50.0, 50.0}, 2},
    {"Lunch Money", 10.0, 2, 2, {334.0, 334.0, 650.0, 500.0, 100.0, 50.0, 10.0}, 1},
    {"Bill", 25.0, 2, 2, {333.0, 333.0, 300.0, 400.0, 500.0, 400.0, 190.0}, 1},
    {"Money Bag", 50.0, 2, 2, {333.0, 333.0, 50.0, 100.0, 400.0, 550.0, 800.0}, 2},
    {"Pennies", 100.0, 3, 3, {330.0, 330.0, 300.0, 200.0, 100.0, 100.0, 10.0}, 1},
    {"Purse", 200.0, 3, 3, {330.0, 330.0, 300.0, 500.0, 200.0, 200.0, 10.0}, 1},
    {"Two Bills", 500.0, 3, 3, {330.0, 330.0, 300.0, 200.0, 500.0, 200.0, 280.0}, 1},
    {"Coin Stack", 1000.0, 3, 3, {10.0, 10.0, 100.0, 100.0, 200.0, 500.0, 700.0}, 2},
    {"Worm", -2000.0, 1, 0, {500.0, 420.0, 160.0, 160.0, 140.0, 120.0, 50.0}, -1},
    {"Leaf", 0.0, 1, 0, {143.0, 153.0, 190.0, 160.0, 140.0, 120.0, 50.0}, 0},
    {"Bee", 0.0, 1, 0, {143.0, 153.0, 190.0, 160.0, 140.0, 120.0, 50.0}, 0},
    {"Flower", 0.0, 1, 0, {143.0, 153.0, 190.0, 160.0, 140.0, 120.0, 50.0}, 0},
    {"Green Apple", 1000.0, 1, 0, {50.0, 100.0, 155.0, 180.0, 220.0, 220.0, 300.0}, 1},
    {"Red Apple", 2000.0, 1, 0, {20.0, 20.0, 110.0, 170.0, 190.0, 220.0, 300.0}, 1},
    {"Golden Apple", 5000.0, 1, 0, {1.0, 1.0, 5.0, 10.0, 30.0, 80.0, 200.0}, 2},
    {"Pennies_QC", 5000.0, 3, 3, {698.0, 500.0, 250.0, 250.0, 150.0, 10.0, 10.0}, 1},
    {"Lunch Money_QC", 10000.0, 3, 3, {100.0, 300.0, 250.0, 200.0, 150.0, 150.0, 50.0}, 1},
    {"Bill_QC", 25000.0, 3, 3, {100.0, 100.0, 250.0, 250.0, 250.0, 165.0, 150.0}, 1},
    {"Bills", 50000.0, 3, 3, {100.0, 90.0, 230.0, 250.0, 250.0, 250.0, 190.0}, 1},
    {"Coin Stack_QC", 100000.0, 3, 3, {1.0, 9.0, 19.0, 49.0, 190.0, 275.0, 250.0}, 1},
    {"Diamond", 1000000.0, 3, 3, {1.0, 1.0, 1.0, 1.0, 10.0, 150.0, 350.0}, 2},
    {"Fishbone", -500000.0, 1, 0, {889.0, 500.0, 400.0, 250.0, 100.0, 50.0, 5.0}, -1},
    {"Fish", 0.0, 1, 0, {99.0, 389.0, 350.0, 400.0, 390.0, 200.0, 195.0}, 0},
    {"Pink Flower", 100000.0, 1, 0, {10.0, 100.0, 200.0, 250.0, 400.0, 500.0, 200.0}, 1},
    {"Paw Print", 200000.0, 1, 0, {1.0, 10.0, 48.0, 95.0, 100.0, 200.0, 350.0}, 1},
    {"Gold Coin", 5000000.0, 1, 0, {1.0, 1.0, 2.0, 5.0, 10.0, 50.0, 250.0}, 2},
    {"Death", 0.0, 3, 3, {1000.0, 1000.0, 1000.0, 1000.0, 1000.0, 1000.0, 1000.0}, -1},
    {"Shell", 1000000.0, 3, 3, {698.0, 500.0, 250.0, 250.0, 150.0, 10.0, 10.0}, 1},
    {"Pennies_SD", 2000000.0, 3, 3, {698.0, 500.0, 250.0, 250.0, 150.0, 10.0, 10.0}, 1},
    {"Lunch Money_SD", 5000000.0, 3, 3, {100.0, 300.0, 250.0, 200.0, 150.0, 150.0, 50.0}, 1},
    {"Gold Ring", 10000000.0, 3, 3, {100.0, 100.0, 250.0, 250.0, 250.0, 165.0, 150.0}, 1},
    {"Wallet", 25000000.0, 3, 3, {100.0, 90.0, 230.0, 250.0, 250.0, 250.0, 190.0}, 1},
    {"Wrist Watch", 50000000.0, 3, 3, {1.0, 9.0, 19.0, 49.0, 190.0, 275.0, 250.0}, 1},
    {"Diamond Necklace", 100000000.0, 3, 3, {1.0, 1.0, 1.0, 1.0, 10.0, 150.0, 350.0}, 2},
    {"Plastic Bag", -2000000000.0, 1, 0, {500.0, 420.0, 160.0, 130.0, 80.0, 70.0, 50.0}, -1},
    {"Crab", 50000000.0, 3, 3, {330.0, 330.0, 300.0, 130.0, 90.0, 70.0, 50.0}, 1},
    {"Goldfish", 200000000.0, 3, 3, {110.0, 140.0, 270.0, 370.0, 400.0, 330.0, 300.0}, 1},
    {"Coral", 500000000.0, 3, 3, {59.0, 109.0, 265.0, 360.0, 400.0, 450.0, 400.0}, 1},
    {"Jellyfish", 2000000000.0, 1, 1, {1.0, 1.0, 5.0, 10.0, 30.0, 80.0, 200.0}, 2},
    {"One", -2000000000.0, 1, 0, {900.0, 600.0, 200.0, 100.0, 50.0, 1.0, 1.0}, -1},
    {"Two", 1000000000.0, 2, 2, {50.0, 100.0, 350.0, 300.0, 50.0, 9.0, 4.0}, 1},
    {"Three", 2000000000.0, 3, 3, {40.0, 100.0, 250.0, 400.0, 200.0, 10.0, 5.0}, 1},
    {"Four", 8000000000.0, 4, 4, {5.0, 100.0, 100.0, 50.0, 450.0, 30.0, 40.0}, 1},
    {"Five", 40000000000.0, 5, 5, {4.0, 99.0, 50.0, 50.0, 50.0, 750.0, 50.0}, 1},
    {"Six", 200000000000.0, 6, 6, {1.0, 1.0, 50.0, 100.0, 200.0, 200.0, 900.0}, 2},
    {"Explosion", -2000000000000.0, 2, 2, {249.0, 249.0, 190.0, 160.0, 150.0, 90.0, 50.0}, -1},
    {"Nothing", 0.0, 1, 6, {747.0, 600.0, 570.0, 480.0, 450.0, 270.0, 150.0}, 0},
    {"Orange Light", 40000000000.0, 2, 2, {2.0, 100.0, 160.0, 170.0, 150.0, 250.0, 250.0}, 1},
    {"Yellow Light", 600000000000.0, 2, 2, {1.0, 50.0, 75.0, 160.0, 150.0, 250.0, 250.0}, 1},
    {"Green Light", 2000000000000.0, 2, 2, {1.0, 1.0, 5.0, 30.0, 100.0, 140.0, 300.0}, 2},
    {"Death_2", 0.0, 3, 3, {1000.0, 1000.0, 1000.0, 1000.0, 1000.0, 1000.0, 1000.0}, -1},
    {"Paperwork", 0.0, 1, 0, {420.0, 160.0, 140.0, 120.0, 50.0, 50.0, 10.0}, 0},
    {"Money Stack", 5000000000000.0, 1, 0, {153.0, 160.0, 140.0, 120.0, 50.0, 50.0, 10.0}, 1},
    {"Bill Stack", 20000000000000.0, 1, 0, {153.0, 160.0, 140.0, 120.0, 50.0, 50.0, 50.0}, 1},
    {"Money Bag Stack", 100000000000000.0, 1, 0, {100.0, 180.0, 220.0, 210.0, 300.0, 100.0, 80.0}, 1},
    {"Diamond Stack", 200000000000000.0, 1, 0, {20.0, 170.0, 190.0, 210.0, 300.0, 400.0, 500.0}, 1},
    {"Fine Art", 500000000000000.0, 1, 0, {1.0, 10.0, 30.0, 100.0, 200.0, 300.0, 350.0}, 2},
    {"Coal", 0.0, 1, 0, {330.0, 330.0, 300.0, 200.0, 100.0, 100.0, 10.0}, 0},
    {"Snowflake", 100000000000000.0, 3, 3, {330.0, 330.0, 300.0, 200.0, 100.0, 100.0, 10.0}, 1},
    {"Bell", 500000000000000.0, 5, 5, {330.0, 330.0, 300.0, 200.0, 100.0, 100.0, 10.0}, 1},
    {"Sled", 1000000000000000.0, 7, 7, {330.0, 330.0, 300.0, 500.0, 200.0, 200.0, 10.0}, 1},
    {"Mistletoe", 10000000000000000.0, 9, 9, {330.0, 330.0, 300.0, 200.0, 500.0, 200.0, 280.0}, 1},
    {"Present", 50000000000000000.0, 12, 12, {10.0, 10.0, 100.0, 100.0, 200.0, 500.0, 700.0}, 2},
    {"Moths", -500000000000000000.0, 1, 0, {143.0, 153.0, 190.0, 160.0, 140.0, 120.0, 50.0}, -1},
    {"Dirty T-Shirt", 0.0, 1, 0, {143.0, 153.0, 190.0, 160.0, 140.0, 120.0, 50.0}, 0},
    {"Straw Hat", 5000000000000000.0, 1, 0, {50.0, 100.0, 155.0, 180.0, 220.0, 220.0, 300.0}, 1},
    {"Wool Sweater", 200000000000000000.0, 1, 0, {20.0, 20.0, 110.0, 170.0, 190.0, 220.0, 300.0}, 1},
    {"Moon Boots", 1e+18, 1, 0, {1.0, 1.0, 5.0, 10.0, 30.0, 80.0, 200.0}, 2},
    {"Worm_BP", -2e+20, 1, 0, {500.0, 420.0, 160.0, 160.0, 140.0, 120.0, 50.0}, -1},
    {"Bee_BP", 0.0, 1, 0, {143.0, 153.0, 190.0, 160.0, 140.0, 120.0, 50.0}, 0},
    {"Gooseberry", 500000000000000000.0, 1, 0, {143.0, 153.0, 190.0, 160.0, 140.0, 120.0, 50.0}, 1},
    {"Cherry", 1e+18, 1, 0, {50.0, 100.0, 155.0, 180.0, 220.0, 220.0, 300.0}, 1},
    {"Strawberry", 1e+19, 1, 0, {20.0, 20.0, 110.0, 170.0, 190.0, 220.0, 300.0}, 1},
    {"Blueberry", 5e+19, 1, 0, {1.0, 1.0, 5.0, 10.0, 30.0, 80.0, 200.0}, 2},
    {"x1", 1.0, 1, 1, {334.0, 334.0, 334.0, 334.0, 334.0, 334.0, 334.0}, 4},
    {"x2", 2.0, 1, 1, {333.0, 333.0, 333.0, 333.0, 333.0, 333.0, 333.0}, 4},
    {"x3", 3.0, 1, 1, {333.0, 333.0, 333.0, 333.0, 333.0, 333.0, 333.0}, 4},
    {"Death_3", 0.0, 3, 3, {1000.0, 1000.0, 1000.0, 1000.0, 1000.0, 1000.0, 1000.0}, -1},
    {"Raw Potato", 0.0, 1, 0, {334.0, 334.0, 650.0, 500.0, 100.0, 50.0, 10.0}, 0},
    {"Candy Corn", 1e+22, 2, 2, {334.0, 334.0, 650.0, 500.0, 100.0, 50.0, 10.0}, 1},
    {"Caramel", 1e+23, 2, 2, {333.0, 333.0, 300.0, 400.0, 500.0, 400.0, 190.0}, 1},
    {"Chocolate Bar", 3e+23, 2, 2, {333.0, 333.0, 50.0, 100.0, 400.0, 550.0, 800.0}, 2},
    {"Slot Machine Six", -6.66e+26, 3, 3, {698.0, 500.0, 250.0, 250.0, 150.0, 10.0, 10.0}, -1},
    {"Cherry_Slot", 1e+23, 3, 3, {100.0, 300.0, 250.0, 200.0, 150.0, 150.0, 50.0}, 1},
    {"Clover", 5e+23, 3, 3, {100.0, 100.0, 250.0, 250.0, 250.0, 165.0, 150.0}, 1},
    {"Coin Stack_Slot", 3e+24, 3, 3, {100.0, 90.0, 230.0, 250.0, 250.0, 250.0, 190.0}, 1},
    {"Seven", 2.5e+25, 3, 3, {1.0, 1.0, 1.0, 1.0, 10.0, 150.0, 350.0}, 2},
    {"SlotX2", 2.0, 3, 3, {1.0, 9.0, 19.0, 49.0, 190.0, 275.0, 250.0}, 4},
    {"SlotX3", 3.0, 3, 3, {1.0, 9.0, 19.0, 49.0, 190.0, 275.0, 250.0}, 4},
    {"Market Crash", -9.99e+26, 1, 3, {10.0, 10.0, 10.0, 10.0, 10.0, 10.0, 10.0}, -1},
    {"No Growth", 0.0, 3, 3, {330.0, 330.0, 300.0, 200.0, 100.0, 100.0, 10.0}, 0},
    {"Slow Growth", 8e+25, 3, 3, {330.0, 330.0, 300.0, 500.0, 200.0, 200.0, 10.0}, 1},
    {"Good Growth", 8e+26, 3, 3, {330.0, 330.0, 300.0, 200.0, 500.0, 200.0, 280.0}, 1},
    {"Stonks", 2e+27, 1, 3, {10.0, 10.0, 100.0, 100.0, 200.0, 500.0, 700.0}, 2},
    {"Extinction", -1e+29, 1, 0, {500.0, 420.0, 160.0, 160.0, 140.0, 120.0, 50.0}, -1},
    {"Chicken", 0.0, 1, 0, {143.0, 153.0, 190.0, 160.0, 140.0, 120.0, 50.0}, 0},
    {"Dino Egg", 0.0, 1, 0, {143.0, 153.0, 190.0, 160.0, 140.0, 120.0, 50.0}, 0},
    {"Dino Footprint", 0.0, 1, 0, {143.0, 153.0, 190.0, 160.0, 140.0, 120.0, 50.0}, 0},
    {"Triceratops", 1e+27, 1, 0, {143.0, 153.0, 190.0, 160.0, 140.0, 120.0, 50.0}, 1},
    {"Brachiosaurus", 1.5e+28, 1, 0, {50.0, 100.0, 155.0, 180.0, 220.0, 220.0, 300.0}, 1},
    {"T-Rex", 5e+28, 1, 0, {1.0, 1.0, 5.0, 10.0, 30.0, 80.0, 200.0}, 2},
    {"Shiny Footprint", 2.0, 1, 0, {20.0, 20.0, 110.0, 170.0, 190.0, 220.0, 300.0}, 4},
    {"Shiny Egg", 3.0, 1, 0, {20.0, 20.0, 110.0, 170.0, 190.0, 220.0, 300.0}, 4},
    {"Death_4", 0.0, 3, 3, {1000.0, 1000.0, 1000.0, 1000.0, 1000.0, 1000.0, 1000.0}, -1},
    {"Eye", 0.0, 1, 1, {420.0, 160.0, 140.0, 120.0, 50.0, 50.0, 10.0}, 0},
    {"Hex", 0.0, 1, 1, {153.0, 160.0, 140.0, 120.0, 50.0, 50.0, 10.0}, 0},
    {"Row", 2e+31, 1, 1, {153.0, 160.0, 140.0, 120.0, 50.0, 50.0, 50.0}, 1},
    {"Snake", 3e+32, 1, 1, {20.0, 170.0, 190.0, 210.0, 300.0, 400.0, 400.0}, 1},
    {"Wheel", 1e+33, 1, 1, {1.0, 10.0, 30.0, 100.0, 200.0, 270.0, 350.0}, 2},
    {"Ace", -1e+37, 1, 1, {600.0, 200.0, 200.0, 100.0, 40.0, 30.0, 20.0}, -1},
    {"FiveCard", 0.0, 1, 1, {100.0, 200.0, 100.0, 100.0, 80.0, 70.0, 50.0}, 0},
    {"Eight", 0.0, 1, 1, {100.0, 200.0, 100.0, 100.0, 80.0, 70.0, 50.0}, 0},
    {"Jack", 2e+35, 2, 2, {150.0, 200.0, 300.0, 250.0, 90.0, 70.0, 50.0}, 1},
    {"Queen", 3e+36, 2, 2, {40.0, 150.0, 200.0, 300.0, 350.0, 310.0, 330.0}, 1},
    {"King", 1e+37, 2, 2, {10.0, 50.0, 100.0, 200.0, 360.0, 450.0, 500.0}, 2},
    {"Loan", -1e+43, 1, 0, {500.0, 330.0, 250.0, 130.0, 50.0, 50.0, 30.0}, -1},
    {"Redacted", 0.0, 1, 0, {300.0, 330.0, 250.0, 120.0, 50.0, 50.0, 50.0}, 0},
    {"Certificate", 1e+39, 1, 0, {179.0, 235.0, 300.0, 350.0, 300.0, 250.0, 120.0}, 1},
    {"Blueprint", 2.5e+40, 1, 0, {20.0, 100.0, 190.0, 350.0, 400.0, 450.0, 500.0}, 1},
    {"The Map", 0.0, 1, 0, {1.0, 5.0, 10.0, 50.0, 100.0, 200.0, 300.0}, 2},
};

static const UpgradeDef upgradeData[MAX_UPGRADES] = {
    {"The Machine", 1, 1000.0, 1.0, 2, 1.0, 0},
    {"Scratch Luck", 60, 200.0, 5.0, 2, 1.0, 1},
    {"Scratch Size_Base Coin", 2, 25.0, 8.0, 2, 1.0, 1},
    {"Tin Coin", 1, 1000.0, 0.0, 2, 2.0, 1},
    {"Scratch Size_Tin Coin", 2, 5000.0, 4.0, 2, 1.0, 1},
    {"Aluminum Coin", 1, 200000.0, 0.0, 2, 2.0, 1},
    {"Scratch Size_Aluminum Coin", 2, 1000000.0, 4.0, 2, 1.0, 1},
    {"Copper Coin", 1, 100000000.0, 0.0, 2, 2.0, 1},
    {"Scratch Size_Copper Coin", 2, 500000000.0, 4.0, 2, 1.0, 1},
    {"Bronze Coin", 1, 50000000000.0, 0.0, 2, 2.0, 1},
    {"Scratch Size_Bronze Coin", 2, 500000000000.0, 4.0, 2, 1.0, 1},
    {"Iron Coin", 1, 500000000000000.0, 0.0, 2, 2.0, 1},
    {"Scratch Size_Iron Coin", 2, 10000000000000000.0, 5.0, 2, 1.0, 1},
    {"Steel Coin", 1, 5e+19, 0.0, 2, 2.0, 1},
    {"Scratch Size_Steel Coin", 2, 1e+20, 5.0, 2, 1.0, 1},
    {"Titanium Coin", 1, 1e+23, 0.0, 2, 2.0, 1},
    {"Scratch Size_Titanium Coin", 2, 5e+23, 5.0, 2, 1.0, 1},
    {"Tungsten Coin", 1, 1e+27, 0.0, 2, 2.0, 1},
    {"Scratch Size_Tungsten Coin", 2, 1e+28, 10.0, 2, 1.0, 1},
    {"Trash Can", 1, 2.0, 0.0, 2, 1.0, 0},
    {"Scratch Bot", 1, 1000.0, 0.0, 2, 1.0, 0},
    {"Scratch Bot Speed", 30, 5000.0, 5.0, 2, 0.5, 0},
    {"Scratch Bot Capacity", 10, 2500.0, 10.0, 2, 3.0, 0},
    {"Scratch Bot Strength", 20, 2000.0, 20.0, 2, 1.0, 0},
    {"Fan", 1, 50000.0, 0.0, 2, 1.0, 0},
    {"Fan Speed", 5, 250000.0, 5.0, 2, 0.5, 0},
    {"Fan Battery", 5, 100000.0, 4.0, 1, 2.0, 0},
    {"Sticky Mat", 1, 50000.0, 0.0, 2, 1.0, 0},
    {"Badge Collection", 1, 50000000.0, 0.0, 2, 1.0, 0},
    {"Mundo", 1, 2000000000.0, 0.0, 2, 1.0, 0},
    {"Mundo Speed", 10, 10000000000.0, 5.0, 2, 0.5, 0},
    {"Spell Book", 1, 1000000000000000.0, 0.0, 2, 1.0, 0},
    {"Spell Charge Speed", 10, 10000000000000000.0, 5.0, 2, 0.5, 0},
    {"Subscription Bot", 1, 100000000000000000.0, 0.0, 2, 1.0, 0},
    {"Buying Speed", 10, 1e+18, 5.0, 2, 0.5, 0},
    {"Egg Timer", 1, 1e+24, 0.0, 2, 1.0, 0},
    {"Timer Capacity", 10, 5e+24, 5.0, 2, 0.5, 0},
    {"Timer Charge", 10, 1e+25, 5.0, 2, 0.5, 0},
    {"Warp Speed", 3, 1e+27, 1000.0, 2, 0.5, 0},
    {"Combo Time", 5, 5000.0, 5.0, 2, 0.5, 1},
    {"Combo Count", 4, 50000.0, 10.0, 1, 2.0, 1},
    {"Level Up", 9, 2000.0, 10.0, 2, 1.0, 1},
    {"Reset and Multiply", 3, 5000.0, 2.0, 1, 2.0, 1},
};

static const PerkDef perkData[MAX_PERKS] = {
    {"Night Market", "NightMarket", "Spend your tokens at the night market", 5.0, 1.0, 1, 0.0},
    {"Starter Kit", "StarterKit", "Start with Scratch Bot", 1.0, 1.0, 1, 0.0},
    {"Jackpot Power", "JackpotPower", "+1 JP on jackpots", 2.0, 2.0, 5, 1.0},
    {"Tool Belt", "ToolBelt", "Start with {y}", 1.0, 2.0, 5, 1.0},
    {"Self Made Millionaire", "SelfMadeMillionaire", "+20% for manually scratched tickets", 2.0, 2.0, 10, 20.0},
    {"Booster Kit", "BoosterKit", "Scratch Bot starts with more capacity, strength and speed", 2.0, 1.5, 5, 1.0},
    {"Recycling", "Recycling", "Trashing winning tickets gives 3x XP", 1.0, 3.0, 5, 3.0},
    {"Less is More", "LessIsMore", "+30% on tickets without jackpots", 2.0, 1.5, 10, 30.0},
    {"Ignorance is Bliss", "IgnoranceIsBliss", "+10% for each completely unscratched symbol spot", 1.0, 2.0, 5, 10.0},
    {"Big Winner", "BigWinner", "+15% for jackpots", 1.0, 2.0, 7, 15.0},
    {"Completionist", "Completionist", "+20% on fully scratched tickets", 3.0, 1.5, 5, 20.0},
    {"Electric Fan", "ElectricFan", "Adds a battery to your fan to keep it blowing for longer", 8.0, 1.0, 1, 0.0},
    {"Clean Freak", "CleanFreak", "+20% on Day Job for every time it's leveled up", 10.0, 1.5, 10, 20.0},
    {"Smart Investment", "SmartInvestment", "+10% per ticket level", 15.0, 2.0, 5, 10.0},
    {"Learn by Doing", "LearnByDoing", "Manually scratched tickets give 3x XP", 25.0, 2.0, 5, 3.0},
    {"Air Condition", "AirCondition", "Start with Fan", 30.0, 1.0, 1, 0.0},
    {"Pet Lover", "PetLover", "Start with Mundo", 50.0, 1.0, 1, 0.0},
    {"Dishwasher", "Dishwasher", "Scratch Bot can wash plates", 40.0, 1.0, 1, 0.0},
    {"Magic", "Magic", "Start with Spell Book", 35.0, 1.0, 1, 0.0},
    {"Shopping Spree", "ShoppingSpree", "Unlocks bulk buying for tickets", 60.0, 1.0, 1, 0.0},
    {"Refund", "Refund", "5% chance for trashed tickets to be refunded with a new ticket", 10.0, 1.5, 10, 5.0},
    {"Soft Hands", "SoftHands", "20% less chance to break dishes", 5.0, 1.5, 5, 20.0},
    {"Collector", "Collector", "+5% per different type of ticket on the table", 70.0, 1.5, 10, 5.0},
    {"Loan Shark", "LoanShark", "Winnings are multiplied by the amount of loans you have", 150.0, 1.0, 1, 0.0},
    {"Experienced", "Experienced", "Increase ticket max level by 10", 200.0, 1.5, 5, 10.0},
    {"Picky Eater", "PickyEater", "Mundo trashes bad tickets", 250.0, 1.0, 1, 0.0},
    {"Fully Automated", "FullyAutomated", "Start with Subscription Bot", 350.0, 1.0, 1, 0.0},
    {"Fine Dining", "FineDining", "Adds a jackpot and a super jackpot to Day Job", 120.0, 1.0, 1, 0.0},
    {"Built Different", "BuiltDifferent", "15% less XP required to level up tickets", 250.0, 1.0, 5, 15.0},
    {"Hotkeys", "Hotkeys", "Claim reward: {claimButton}\nTrash ticket: {trashButton}\nBulk Buy: {multiBuyButtons}\nUse spell: {spellButton}", 1000.0, 1.0, 1, 0.0},
    {"PlateMaster5000", "PlateMaster5000", "Day job has no level cap and levels up twice as fast", 750.0, 1.0, 1, 2.0},
    {"Muscle Memory", "MuscleMemory", "Permanently unlocked after dying once.\n\n+25% on all tickets", 0.0, 1.0, 1, 25.0},
    {"Allowance", "Allowance", "Permanently unlocked after dying twice.\n\nStart with $100", 0.0, 1.0, 1, 100.0},
    {"Super Lucky", "SuperLucky", "Permanently unlocked after dying three times.\n\nSuper jackpots are less rare ", 0.0, 1.0, 1, 0.0},
    {"Time Travel", "TimeTravel", "Permanently unlocked after dying four times.\n\nStart with Egg Timer", 0.0, 1.0, 1, 0.0},
};

static const ChallengeDef challengeData[MAX_CHALLENGES] = {
    {"Honor System", "Start with 3 really bad loans, no trash can and symbols are hidden until fully scratched", "50K", "StartingMoney: -44999, StartingLoans: 3, LoanValue: 15000, HiddenSymbols, BlockedTrashCan, DebtEndsRun", "JP: 50"},
    {"2048 Mode", "You can only buy plates, but they merge into higher tier tickets", "2T", "Gadget: Sticky Mat, Perk: Shopping Spree, DayJobOnly, BaseLuck: Scratch My Back=10 + Snake Eyes=11 + The Bomb=13, CombineTickets", "BiggerSponge: 1"},
    {"Limited Run", "You can only buy 15 tickets, but you start with $8,000 and everything unlocked up until Apple Tree", "200K", "Gadget: Trash Can, Upgrade: Tin Coin + Aluminum Coin, NoDayJob, MaxTickets: 15, HeadStart: 8000, SpecialUpgrades, NoCoinUpgrades", "TicketStartLevel: 2"},
    {"Lucky Bag", "You can only buy lucky bags which contain a random selection of tickets", "5T", "HeadStart: 5, LuckyBags, BaseLuck: Snake Eyes=12 + The Bomb=13, Perk: Hotkeys + Picky Eater", "JP: 250"},
    {"Print Error", "Tickets are printed by a printer. If the printer is low on ink there might be print errors, and if it runs out of ink it's game over", "50T", "TicketPriceMult: 0.5, IncomeBoost: 3, PrinterInk: 50, StartingInkPrice: 10000, InkPriceIncrease: 40, NoLoans, BaseLuck: Scratch My Back=10 + Snake Eyes=11 + The Bomb=14", "Allowance: 10000"},
    {"Shuffle", "Tickets have random symbols from other tickets", "1T", "Gadget: Trash Can, Shuffled, NoSuperJackpots, LuckPriceIncrease: 50, MaxLuckLevel: 6, Upgrade: Tin Coin + Scratch Size_Tin Coin", "JP: 1000"},
    {"Gadget Only", "Tickets can only be bought, scratched and claimed by gadgets", "1No", "Gadget: Scratch Bot + Fan + Mundo + Egg Timer + Subscription Bot, UnlockGadgetUpgrades, Perk: Dishwasher + Electric Fan + Booster Kit, AutoBuyerOnly, IncomeBoost: 11, NoSuperJackpots, SymbolValue: Worm_BP=-2Qi + Slot Machine Six=-666Sx + Extinction=-10Oc, NoManualScratch, NoTicketHandling, NoTrashCan, DebtEndsRun", "MundoStarterKit: 5"},
    {"Scratcher IRL", "No luck upgrades, but jackpots pay 1000 times more and super jackpots 1,000,000 times more", "5.50No", "NoLuckUpgrades, CustomLuck, JackpotMult: 1K, SuperJackpotMult: 1M", "InfiniteFanBattery"},
    {"Ticket Furnace", "Feed the furnace to stay alive. Use your most expensive unlocked ticket to refuel the furnace to 100%", "1Sx", "Gadget: Trash Can, Perk: Hotkeys, IncomeBoost: 21, TicketFurnace, FuelDepletionMult: 1, StartingFuel: 60", "Catalog: 5, JPMultiplier: 5"},
};

static const LuckyBagDef bagData[5] = {
    {"Brown Bag", 2.0, 1, 2, 0, 2},
    {"Blue Bag", 50.0, 1, 3, 2, 4},
    {"Purple Bag", 5000.0, 1, 3, 6, 5},
    {"Gold Bag", 300000.0, 2, 5, 11, 6},
    {"Diamond Bag", 250000000.0, 3, 6, 17, 7},
};

static const BagChoice bagChoices[24] = {
    {0, 75.0},
    {1, 25.0},
    {0, 10.0},
    {1, 15.0},
    {2, 55.0},
    {3, 20.0},
    {1, 5.0},
    {2, 20.0},
    {3, 50.0},
    {4, 20.0},
    {5, 5.0},
    {2, 10.0},
    {3, 10.0},
    {4, 15.0},
    {5, 40.0},
    {7, 15.0},
    {8, 10.0},
    {3, 10.0},
    {4, 10.0},
    {5, 10.0},
    {7, 25.0},
    {8, 25.0},
    {9, 15.0},
    {10, 5.0},
};

static const ShuffleTierDef shuffleData[5] = {
    {"Tier1", 10.0, 3, 0, 3},
    {"Tier2", 2000.0, 3, 3, 5},
    {"Tier3", 400000.0, 3, 8, 3},
    {"Tier4", 80000000.0, 3, 11, 3},
    {"Tier5", 16000000000.0, 3, 14, 1},
};

static const int shuffleChoices[15] = {
    1,
    17,
    6,
    2,
    3,
    5,
    14,
    19,
    4,
    8,
    10,
    7,
    15,
    18,
    13,
};

#define TICKET_COUNT ((int)(sizeof(ticketData)/sizeof(ticketData[0])))
#define SYMBOL_COUNT ((int)(sizeof(symbolData)/sizeof(symbolData[0])))
#define UPGRADE_COUNT ((int)(sizeof(upgradeData)/sizeof(upgradeData[0])))
#define PERK_COUNT ((int)(sizeof(perkData)/sizeof(perkData[0])))
#define CHALLENGE_COUNT ((int)(sizeof(challengeData)/sizeof(challengeData[0])))


typedef struct {
    double price;
    int paymentCount;
    int souls;
    double bonusIncome;
} MachineTierDef;

typedef struct {
    const char *id;
    const char *name;
    const char *description;
    double tokens;
    int hidden;
} AchievementDef;

typedef struct {
    const char *id;
    const char *description;
    double lowValue;
    double mediumValue;
    double highValue;
} LoanDef;

static const MachineTierDef machineTierData[26] = {
    {5, 5, 1, 1.1},
    {100, 5, 2, 1.2},
    {2000, 8, 4, 1.3},
    {40000, 8, 6, 1.4},
    {800000, 10, 8, 1.5},
    {16000000, 10, 10, 1.6},
    {320000000, 13, 12, 1.7},
    {6400000000, 13, 14, 1.8},
    {128000000000, 15, 16, 1.9},
    {2560000000000, 15, 18, 2},
    {51200000000000, 20, 20, 2.1},
    {1e+15, 20, 22, 2.2},
    {2e+16, 25, 24, 2.3},
    {4e+17, 25, 26, 2.4},
    {8e+18, 30, 28, 2.5},
    {1.6e+20, 30, 30, 2.6},
    {3.2e+21, 35, 32, 2.7},
    {6.4e+22, 35, 34, 2.8},
    {1.28e+24, 40, 36, 2.9},
    {2.56e+25, 40, 38, 3},
    {5.12e+26, 45, 40, 3.1},
    {1e+28, 45, 42, 3.2},
    {2e+29, 50, 44, 3.3},
    {4e+30, 50, 46, 3.4},
    {8e+31, 50, 48, 3.5},
    {1.6e+33, 50, 50, 3.6}
};

static const AchievementDef achievementData[38] = {
    {"Death_1", "Gambling never pays off", "Die", 5, 0},
    {"Death_2", "A losing bet", "Die twice", 5, 0},
    {"Death_3", "Go for broke", "Die three times", 5, 0},
    {"Death_4", "House always wins", "Die four times", 5, 0},
    {"Take Loan", "Don't read the fine print", "Take a loan", 2, 0},
    {"Super Jackpot", "What are the odds?", "Win a super jackpot", 20, 0},
    {"Broken Plates", "Bad luck", "Crack 2 plates in a row", 12, 0},
    {"Jackpot on First Ticket", "Good luck", "Get a jackpot on the first ticket you scratch", 5, 0},
    {"Trash Jackpot", "Why?", "Trash a Jackpot ticket", 3, 0},
    {"Bad kitty", "Bad kitty", "Have mundo bankrupt you", 15, 0},
    {"Lucky cat", "Lucky cat", "Have mundo scratch a super jackpot", 10, 0},
    {"Win your job", "Win your job", "Win a jackpot on Day Job", 5, 0},
    {"One of each please", "One of each please", "Have all different tickets from all 4 catalogues on the table at once", 20, 0},
    {"Winning streak", "Winning streak", "Win a jackpot on all tickets from all 4 catalogues", 35, 0},
    {"Skip a catalogue", "Skip a Catalogue", "Scratch final chance with a catalogue still on the table", 25, 0},
    {"Spend all the worlds money", "Spend all the worlds money", "Buy something more expensive than the global economy", 5, 0},
    {"Nap time", "Nap time", "Make 1Sx while idle for at least 5 min", 10, 0},
    {"Lucky ticket", "Lucky ticket", "Win a prize that is 1000 times larger than the ticket cost", 15, 0},
    {"Big win", "Big win", "Win a prize that is 10.000 times larger than the ticket cost", 25, 0},
    {"High level gambling", "High level gambling", "Win a prize that is 100.000 times larger than the ticket cost", 35, 0},
    {"Clicker minigame", "Clicker minigame", "Have a stack of 100 or more scratched tickets in Scratch Bot", 15, 0},
    {"Idle game", "Idle game", "Start with all automation gadgets unlocked", 8, 0},
    {"Visit the Night Market", "Visit the Night Market", "Buy and equip a cosmetic", 8, 0},
    {"Walk-in-closet", "Walk-in-closet", "Buy all cosmetics", 15, 0},
    {"Honest work", "Honest work", "Have $2000 without buying a scratch-off", 30, 0},
    {"Workaholic", "Workaholic", "Have $20M without buying a scratch-off", 60, 0},
    {"Soul Siphon", "Soul Siphon", "Create an artificial soul", 15, 0},
    {"Wizard", "Wizard", "Use magic to scratch a ticket", 15, 0},
    {"Time machine", "Time machine", "Upgrade Egg Timer to x5 speed", 20, 0},
    {"Scratch Final Chance Without Dying", "Win everything?", "Scratch final chance without dying", 60, 0},
    {"Faithful Servant", "Faithful Servant", "Give the winning Final Chance to the corporation", 75, 0},
    {"Speedrun", "Speedrun", "Reach the ending in 30 min or less after prestige", 20, 0},
    {"Max out skill tree", "Max out skill tree", "Buy all prestige upgrades", 75, 0},
    {"Challenge_1", "Challenge Apprentice", "Complete 1 challenge", 20, 0},
    {"Challenge_5", "Challenge Novice", "Complete 5 challenges", 35, 0},
    {"Challenge_All", "Challenge Master", "Complete all challenges", 50, 0},
    {"Beach Ending", "No more gambling", "Find and scratch the Scritchy Scratchy Headquarters", 75, 0},
    {"Achievement Hunter", "Achievement Hunter", "Get all achievements in the game", 100, 0}
};

static const LoanDef loanData[5] = {
    {"Income reduction", "Your income is reduced by {x}%", 10, 20, 30},
    {"Ticket price increase", "Tickets are {x}% more expensive", 10, 20, 30},
    {"Smaller scratch size", "Your scratch size is reduced by {x}", 1, 2, 3},
    {"Scratch bot slowed", "Scratch Bot speed is reduced by {x}%", 30, 60, 90},
    {"Wrong delivery", "1 in {x} tickets will be different from what you ordered", 20, 10, 5}
};

static const double progressionMoney[33] = {
    3.0, 10.0, 50.0, 100.0, 1000.0, 2000.0, 10000.0, 50000.0,
    100000.0, 300000.0, 50000000.0, 20000000.0, 100000000.0,
    500000000.0, 2000000000.0, 10000000000.0, 200000000000.0,
    5000000000000.0, 200000000000000.0, 1000000000000000.0,
    10000000000000000.0, 100000000000000000.0, 500000000000000000.0,
    2e19, 1e21, 1e23, 1e24, 5e24, 8e26, 3e28, 1e30, 1e37, 1e41
};

static const char *challengeUnlockData[9] = {
    "Act: 1", "Act: 2", "Act: 2", "Act: 2", "Act: 3",
    "Act: 3", "Act: 4", "Act: 4", "Act: 5"
};

#define ACHIEVEMENT_COUNT 38

/* ========================================================================= */
/* Runtime state                                                              */
/* ========================================================================= */

typedef struct {
    int symbolIndex;
    int scratch;
    int revealed;
    int blocked;
} ScratchSlot;

static ScratchSlot slots[MAX_CARD_SLOTS];

static double cash = 5.0;
static double lifetimeEarned = 0.0;
static double totalWon = 0.0;
static double totalSpent = 0.0;
static double bestWin = 0.0;
static double debt = 0.0;
static double resetMultiplier = 1.0;

static int ticketPlayed = 0;
static int selectedTicket = 0;
static int ticketOrder[TICKET_COUNT];
static int storeCursor = 0;
static int selectedUpgrade = 0;
static int selectedPerk = 0;
static int selectedChallenge = 0;
static int selectedBag = 0;
static int selectedShuffle = 0;
static int storePage = 0;
static int upgradePage = 0;
static int upperPage = 0;
static int upperTab = 0;
static int lowerMode = 0;
static int storeScroll = 0;
static int upgradeScroll = 0;
static int perkScroll = 0;
static int challengeScroll = 0;
static int achievementScroll = 0;

static int ticketLevel[TICKET_COUNT];
static double ticketXP[TICKET_COUNT];
static int upgradeLevel[UPGRADE_COUNT];
static int perkLevel[PERK_COUNT];
static int challengeProgress[CHALLENGE_COUNT];
static int challengeCompleted[CHALLENGE_COUNT];
static int achievementEarned[ACHIEVEMENT_COUNT];

static int slotCount = 9;
static int cardSymbolStart = 0;
static int cardSymbolCount = 3;
static int revealedCount = 0;
static int blockedCount = 0;
static int lastMatches = 0;
static int lastResult = 0;       /* 0 none, 1 win, 2 no win, 3 run ended */
static double lastPayout = 0.0;
static int jackpotCount = 0;
static int superJackpotCount = 0;
static int cardActive = 0;
static int cardFinished = 0;
static int cashoutEnabled = 0;
static int cardDropAnimation = 0;
static int freeTicketQueue[4];
static int freeTicketCount = 0, freeTicketPos = 0;
static int comboCount = 0, comboTimer = 0;
static int cardWasManuallyScratched = 0;
static int cardWasMagicScratched = 0;
static int cardHasSpecialResult = 0;

static int stickyMatOn = 0;
static int botOn = 1;
static int fanOn = 1;
static int spellBookOn = 1;
static int trashCanOn = 0;
static int mundoOn = 0;
static int subscriptionOn = 1;
static int dishwasherOn = 1;
static int eggTimerOn = 0;
static int printerInk = 0;
static int printerInkRefills = 0;
static int furnaceFuel = 60;
static int machineTier = 0;
static int machineFeedCount = 0;
static int souls = 0;
static int fanCharge = 0;
static int eggTimerCharge = 0;
static int timerBoostFrames = 0;
static int botFrames = 0;
static int botSlotCursor = 0;
static int autoBuyFrames = 0;
static int fanFrames = 0;
static int mundoFrames = 0;
static int spellFrames = 0;

static int dishProgress = 0;
static int dishDirt = 0;
static int dishBroken = 0;
static int dishRewardFlash = 0;
static int dishPlatesCleaned = 0;
static int platePointerX = 128;
static int platePointerY = 105;

static int prestigeCount = 0;
static int jackPoints = 0;
static int lifetimeJackpots = 0;
static int lifetimeSuperJackpots = 0;
static int activeChallenge = -1;
static int challengeTicketsBought = 0;
static int challengeMaxTickets = 0;
static int runOver = 0;
static int prestigePopup = 0;
static int phoneOpen = 0;
static int phoneLoanSeverity = 0;
static int loanCount = 0;
static int loansSigned = 0;
static int saveNotice = 0;
static int frameCounter = 0;
static int touchDelay = 0;
static int lastTouchSlot = -1;
static int messageFrames = 0;
static char gameMessage[40] = "WELCOME TO SCRITCHY SCRATCHY";
static char savePath[64] = "fat:/SCRITCHY.SAV";
static int fatReady = 0;
static uint32_t randomState = 0x8127A5C3u;

/* Display and game view constants. */
#define LOWER_CARD_X 45
#define LOWER_CARD_Y 29
#define LOWER_CARD_W 166
#define LOWER_CARD_H 132
#define TOOLBAR_Y 166
#define BUTTON_W 50

static const u16 WOOD_DARK = C15(11,6,3);
static const u16 WOOD      = C15(20,11,6);
static const u16 WOOD_LITE = C15(25,15,8);
static const u16 WOOD_LINE = C15(14,8,4);
static const u16 TEAL      = C15(5,19,23);
static const u16 BLUE      = C15(8,15,30);
static const u16 PAPER     = C15(29,27,21);
static const u16 PINK      = C15(28,12,21);
static const u16 PURPLE    = C15(19,10,31);
static const u16 YELLOW    = C15(31,25,3);
static const u16 BROWN     = C15(17,10,5);
static const u16 DIRT      = C15(12,8,5);

/* ========================================================================= */
/* Binary save format                                                         */
/* ========================================================================= */


typedef struct {
    uint32_t magic;
    uint32_t version;
    double cash, lifetimeEarned, totalWon, totalSpent, bestWin, debt;
    double resetMultiplier;
    int32_t ticketPlayed, selectedTicket, storeCursor, selectedUpgrade;
    int32_t selectedPerk, selectedChallenge, selectedBag, selectedShuffle;
    int32_t storePage, upgradePage, upperPage, upperTab, lowerMode;
    int32_t ticketLevel[TICKET_COUNT];
    double ticketXP[TICKET_COUNT];
    int32_t upgradeLevel[UPGRADE_COUNT];
    int32_t perkLevel[PERK_COUNT];
    int32_t challengeProgress[CHALLENGE_COUNT];
    int32_t challengeCompleted[CHALLENGE_COUNT];
    int32_t achievementEarned[ACHIEVEMENT_COUNT];
    int32_t jackpotCount, superJackpotCount, prestigeCount, jackPoints;
    int32_t lifetimeJackpots, lifetimeSuperJackpots;
    int32_t machineTier, machineFeedCount, souls;
    int32_t fanCharge, eggTimerCharge, printerInk, printerInkRefills;
    int32_t furnaceFuel, debtCount, loansSigned;
    int32_t dishProgress, dishDirt, dishBroken, dishPlatesCleaned;
    int32_t stickyMatOn, botOn, fanOn, spellBookOn, trashCanOn;
    int32_t mundoOn, subscriptionOn, dishwasherOn, eggTimerOn;
    int32_t activeChallenge, challengeTicketsBought, challengeMaxTickets;
    int32_t runOver, ticketActive, cardFinished, slotCount, revealedCount;
    int32_t cardSymbolStart, cardSymbolCount;
    int32_t blockedCount, lastResult, cardWasManuallyScratched;
    int32_t cardWasMagicScratched, lastMatches;
    double lastPayout;
    int32_t slotSymbol[MAX_CARD_SLOTS];
    int32_t slotScratch[MAX_CARD_SLOTS];
    int32_t slotRevealed[MAX_CARD_SLOTS];
    int32_t slotBlocked[MAX_CARD_SLOTS];
    uint32_t randomState;
} SaveData;

/* ========================================================================= */
/* Low-level drawing                                                          */
/* ========================================================================= */

static void copyFB(u16 *dst16, const u16 *src16) {
    u32 *dst = (u32 *)dst16;
    const u32 *src = (const u32 *)src16;
    int i;
    for (i = 0; i < (SCREEN_W * SCREEN_H) / 2; i++) dst[i] = src[i];
}

static void pixel(int x, int y, u16 colour) {
    if ((unsigned)x < SCREEN_W && (unsigned)y < SCREEN_H)
        drawTarget[y * SCREEN_W + x] = colour;
}

static void fillRect(int x, int y, int w, int h, u16 colour) {
    int xx, yy;
    if (w <= 0 || h <= 0) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SCREEN_W) w = SCREEN_W - x;
    if (y + h > SCREEN_H) h = SCREEN_H - y;
    if (w <= 0 || h <= 0) return;
    for (yy = y; yy < y + h; yy++) {
        u16 *row = drawTarget + yy * SCREEN_W + x;
        for (xx = 0; xx < w; xx++) row[xx] = colour;
    }
}

static void drawRect(int x, int y, int w, int h, u16 colour) {
    int i;
    if (w <= 0 || h <= 0) return;
    for (i = 0; i < w; i++) {
        pixel(x + i, y, colour);
        pixel(x + i, y + h - 1, colour);
    }
    for (i = 0; i < h; i++) {
        pixel(x, y + i, colour);
        pixel(x + w - 1, y + i, colour);
    }
}

static void drawLine(int x0, int y0, int x1, int y1, u16 colour) {
    int dx = x1 - x0, dy = y1 - y0;
    int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    int steps = ax > ay ? ax : ay;
    int i;
    if (!steps) { pixel(x0, y0, colour); return; }
    for (i = 0; i <= steps; i++)
        pixel(x0 + dx * i / steps, y0 + dy * i / steps, colour);
}

static void drawCircle(int cx, int cy, int r, u16 colour) {
    int x, y;
    if (r <= 0) return;
    for (y = -r; y <= r; y++)
        for (x = -r; x <= r; x++)
            if (x * x + y * y <= r * r) pixel(cx + x, cy + y, colour);
}

static void drawRing(int cx, int cy, int r, u16 colour) {
    int x, y, d = r * r, inner = (r - 2) * (r - 2);
    for (y = -r; y <= r; y++)
        for (x = -r; x <= r; x++) {
            int q = x * x + y * y;
            if (q <= d && q >= inner) pixel(cx + x, cy + y, colour);
        }
}

/* Compact 5x7 bitmap typeface. */
static const uint8_t font5x7[37][7] = {
    {0,0,0,0,0,0,0},
    {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},
    {14,17,16,16,16,17,14},{30,17,17,17,17,17,30},
    {31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
    {14,17,16,23,17,17,15},{17,17,17,31,17,17,17},
    {31,4,4,4,4,4,31},{7,2,2,2,18,18,12},
    {17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
    {17,27,21,21,17,17,17},{17,25,21,19,17,17,17},
    {14,17,17,17,17,17,14},{30,17,17,30,16,16,16},
    {14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
    {15,16,16,14,1,1,30},{31,4,4,4,4,4,4},
    {17,17,17,17,17,17,14},{17,17,17,17,17,10,4},
    {17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
    {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},
    {14,17,1,2,4,8,31},{30,1,1,14,1,1,30},
    {2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
    {14,16,16,30,17,17,14},{31,1,2,4,8,8,8},
    {14,17,17,14,17,17,14},{14,17,17,15,1,1,14}
};

static int glyphIndex(char c) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    if (c == ' ' || c == '_' || c == '-' || c == '.' || c == '/' ||
        c == ':' || c == '$' || c == '%' || c == '+' || c == '?' ||
        c == '!' || c == '\'' || c == ',' || c == '(' || c == ')')
        return 0;
    if (c >= 'A' && c <= 'Z') return 1 + (c - 'A');
    if (c >= '0' && c <= '9') return 27 + (c - '0');
    return 0;
}

static void drawText(int x, int y, const char *s, u16 colour, int scale) {
    int i, r, c;
    if (!s || scale < 1) return;
    for (i = 0; s[i]; i++) {
        int g = glyphIndex(s[i]);
        for (r = 0; r < 7; r++)
            for (c = 0; c < 5; c++)
                if (font5x7[g][r] & (1 << (4 - c)))
                    fillRect(x + c * scale, y + r * scale, scale, scale, colour);
        x += 6 * scale;
        if (x >= SCREEN_W) break;
    }
}

static void drawTextLimit(int x, int y, const char *s, u16 colour,
                          int scale, int maxChars) {
    char tmp[48];
    int i = 0;
    if (!s || maxChars < 1) return;
    if (maxChars > 46) maxChars = 46;
    while (s[i] && i < maxChars) { tmp[i] = s[i]; i++; }
    tmp[i] = 0;
    drawText(x, y, tmp, colour, scale);
}

static void drawNumber(int x, int y, int n, u16 colour, int scale) {
    char b[24];
    snprintf(b, sizeof(b), "%d", n);
    drawText(x, y, b, colour, scale);
}

static void moneyString(double value, char *out, int outSize) {
    static const char *suffix[] = {
        "", "K", "M", "B", "T", "Qa", "Qi", "Sx", "Sp", "Oc",
        "No", "Dc", "Ud", "Dd", "Td", "Qad", "Qid", "Sxd", "Spd",
        "Ocd", "Nod", "Vg", "Uv", "Dv", "Tv", "Qav", "Qiv"
    };
    double v = value;
    int s = 0, whole, tenth;
    char sign[2] = "";
    if (v < 0.0) { sign[0] = '-'; sign[1] = 0; v = -v; }
    if (v < 1000.0) {
        if (v < 10.0) {
            int smallWhole = (int)v;
            int smallTenth = (int)((v - (double)smallWhole) * 10.0);
            snprintf(out, outSize, "%s%d.%d", sign, smallWhole, smallTenth);
        } else snprintf(out, outSize, "%s%d", sign, (int)v);
        return;
    }
    while (v >= 1000.0 && s < (int)(sizeof(suffix)/sizeof(suffix[0])) - 1) {
        v /= 1000.0;
        s++;
    }
    whole = (int)v;
    tenth = (int)((v - (double)whole) * 10.0);
    if (whole >= 100) snprintf(out, outSize, "%s%d%s", sign, whole, suffix[s]);
    else snprintf(out, outSize, "%s%d.%d%s", sign, whole, tenth, suffix[s]);
}

static void moneyText(int x, int y, double value, u16 colour, int scale) {
    char b[32];
    moneyString(value, b, sizeof(b));
    drawText(x, y, b, colour, scale);
}

static void drawProgressBar(int x, int y, int w, int h,
                            double value, double maxValue, u16 colour) {
    int fill = 0;
    fillRect(x, y, w, h, BLUE);
    drawRect(x, y, w, h, MUTED);
    if (maxValue > 0.0) fill = (int)((double)(w - 2) * value / maxValue);
    if (fill < 0) fill = 0;
    if (fill > w - 2) fill = w - 2;
    if (fill > 0) fillRect(x + 1, y + 1, fill, h - 2, colour);
}

static void drawWoodTable(int x, int y, int w, int h) {
    int yy, xx;
    fillRect(x, y, w, h, WOOD);
    fillRect(x, y, w, 4, WOOD_DARK);
    fillRect(x, y + h - 4, w, 4, WOOD_DARK);
    for (yy = y + 10; yy < y + h - 5; yy += 17) {
        drawLine(x + 4, yy, x + w - 4, yy + ((yy / 17) & 1), WOOD_LINE);
        for (xx = x + 14 + (yy & 15); xx < x + w - 8; xx += 37)
            pixel(xx, yy + 2, WOOD_LITE);
    }
    drawRect(x, y, w, h, WOOD_LITE);
}

static void drawPanel(int x, int y, int w, int h, u16 fill, u16 edge) {
    fillRect(x, y, w, h, fill);
    drawRect(x, y, w, h, edge);
}

/* ========================================================================= */
/* General helpers and progression                                            */
/* ========================================================================= */

static int clampInt(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static uint32_t random32(void) {
    randomState ^= randomState << 13;
    randomState ^= randomState >> 17;
    randomState ^= randomState << 5;
    return randomState;
}

static int randomRange(int maxExclusive) {
    if (maxExclusive <= 0) return 0;
    return (int)(random32() % (uint32_t)maxExclusive);
}

static double randomUnit(void) {
    return (double)(random32() % 1000000u) / 1000000.0;
}

static void setMessage(const char *message) {
    if (!message) return;
    snprintf(gameMessage, sizeof(gameMessage), "%s", message);
    messageFrames = 150;
}

static int findUpgrade(const char *id) {
    int i;
    for (i = 0; i < UPGRADE_COUNT; i++)
        if (strcmp(upgradeData[i].id, id) == 0) return i;
    return -1;
}

static int findPerk(const char *id) {
    int i;
    for (i = 0; i < PERK_COUNT; i++)
        if (strcmp(perkData[i].id, id) == 0) return i;
    return -1;
}

static int findTicket(const char *id) {
    int i;
    for (i = 0; i < TICKET_COUNT; i++)
        if (strcmp(ticketData[i].id, id) == 0) return i;
    return -1;
}

static int hasUpgrade(const char *id) {
    int i = findUpgrade(id);
    return (i >= 0 && upgradeLevel[i] > 0);
}

static int hasPerk(const char *id) {
    int i = findPerk(id);
    return (i >= 0 && perkLevel[i] > 0);
}

static double gadgetUnlockMoney(const char *id) {
    if (strcmp(id, "Trash Can") == 0) return 3.0;
    if (strcmp(id, "The Machine") == 0) return 1000.0;
    if (strncmp(id, "Scratch Bot", 11) == 0) return 1000.0;
    if (strcmp(id, "Fan") == 0 || strncmp(id, "Fan ", 4) == 0 ||
        strncmp(id, "Fan Speed", 9) == 0 || strncmp(id, "Fan Battery", 11) == 0) return 50000.0;
    if (strcmp(id, "Sticky Mat") == 0) return 100000.0;
    if (strcmp(id, "Badge Collection") == 0) return 100000000.0;
    if (strcmp(id, "Mundo") == 0 || strcmp(id, "Mundo Speed") == 0) return 2000000000.0;
    if (strcmp(id, "Spell Book") == 0 || strcmp(id, "Spell Charge Speed") == 0) return 1000000000000000.0;
    if (strcmp(id, "Subscription Bot") == 0 || strcmp(id, "Buying Speed") == 0) return 100000000000000000.0;
    if (strcmp(id, "Egg Timer") == 0 || strncmp(id, "Timer ", 6) == 0 ||
        strcmp(id, "Warp Speed") == 0) return 1e24;
    return 50.0;
}

static int ticketUnlocked(int index) {
    if (index < 0 || index >= TICKET_COUNT) return 0;
    if (activeChallenge == 1) return index == 0; /* 2048 Mode: Day Job only. */
    if (activeChallenge == 2)
        return index != 0 && ticketData[index].unlockMoney <= 2000.0;
    if (index == 0) return 1;
    return lifetimeEarned >= ticketData[index].unlockMoney;
}

static int upgradeUnlocked(int index) {
    double threshold;
    if (index < 0 || index >= UPGRADE_COUNT) return 0;
    if (upgradeData[index].panelIndex == 1)
        return lifetimeEarned >= 50.0;
    threshold = gadgetUnlockMoney(upgradeData[index].id);
    return lifetimeEarned >= threshold;
}

static int isFinalChanceTicket(int index) {
    if (index < 0 || index >= TICKET_COUNT) return 0;
    return strncmp(ticketData[index].id, "Final Chance", 12) == 0;
}

static int isMagicOnlyTicket(int index) {
    if (index < 0 || index >= TICKET_COUNT) return 0;
    return ticketData[index].hardness >= 99999 && index != 0;
}

static int getSlotCount(int ticketIndex) {
    const char *id;
    if (ticketIndex < 0 || ticketIndex >= TICKET_COUNT) return 9;
    id = ticketData[ticketIndex].id;
    if (strcmp(id, "Xmas Countdown") == 0) return 24;
    if (strcmp(id, "Snake Eyes") == 0) return 6;
    if (strcmp(id, "Bank Break") == 0) return 6;
    return 9;
}

static void sortTicketOrder(void) {
    int i, j, value;
    for (i = 0; i < TICKET_COUNT; i++) ticketOrder[i] = i;
    for (i = 1; i < TICKET_COUNT; i++) {
        value = ticketOrder[i];
        j = i - 1;
        while (j >= 0 &&
               (ticketData[ticketOrder[j]].unlockMoney > ticketData[value].unlockMoney ||
               (ticketData[ticketOrder[j]].unlockMoney == ticketData[value].unlockMoney &&
                ticketData[ticketOrder[j]].price > ticketData[value].price))) {
            ticketOrder[j + 1] = ticketOrder[j];
            j--;
        }
        ticketOrder[j + 1] = value;
    }
}

static void keepStoreSelectionVisible(void) {
    int ordinal = 0, i;
    for (i = 0; i < TICKET_COUNT; i++) {
        if (ticketOrder[i] == selectedTicket) { ordinal = i; break; }
    }
    if (ordinal < storeScroll) storeScroll = ordinal;
    if (ordinal >= storeScroll + STORE_ROWS) storeScroll = ordinal - STORE_ROWS + 1;
    storeScroll = clampInt(storeScroll, 0, TICKET_COUNT - STORE_ROWS);
}

static void selectStoreTicket(int direction) {
    int ordinal = 0, i;
    for (i = 0; i < TICKET_COUNT; i++)
        if (ticketOrder[i] == selectedTicket) { ordinal = i; break; }
    ordinal = clampInt(ordinal + direction, 0, TICKET_COUNT - 1);
    selectedTicket = ticketOrder[ordinal];
    storeCursor = ordinal;
    keepStoreSelectionVisible();
}

static int upgradeOrdinalToIndex(int panelIndex, int ordinal) {
    int i, n = 0;
    for (i = 0; i < UPGRADE_COUNT; i++) {
        if (upgradeData[i].panelIndex == panelIndex) {
            if (n == ordinal) return i;
            n++;
        }
    }
    return -1;
}

static int countUpgradesForPanel(int panelIndex) {
    int i, n = 0;
    for (i = 0; i < UPGRADE_COUNT; i++)
        if (upgradeData[i].panelIndex == panelIndex) n++;
    return n;
}

static void selectUpgrade(int direction) {
    if (upgradePage == 2) {
        selectedPerk = clampInt(selectedPerk + direction, 0, PERK_COUNT - 1);
        if (selectedPerk < perkScroll) perkScroll = selectedPerk;
        if (selectedPerk >= perkScroll + UPGRADE_ROWS)
            perkScroll = selectedPerk - UPGRADE_ROWS + 1;
    } else {
        int panelIndex = upgradePage == 0 ? 0 : 1;
        int count = countUpgradesForPanel(panelIndex);
        int ordinal = 0, i;
        for (i = 0; i < count; i++)
            if (upgradeOrdinalToIndex(panelIndex, i) == selectedUpgrade) {
                ordinal = i;
                break;
            }
        ordinal = clampInt(ordinal + direction, 0, count - 1);
        selectedUpgrade = upgradeOrdinalToIndex(panelIndex, ordinal);
        if (ordinal < upgradeScroll) upgradeScroll = ordinal;
        if (ordinal >= upgradeScroll + UPGRADE_ROWS)
            upgradeScroll = ordinal - UPGRADE_ROWS + 1;
    }
}

/* ========================================================================= */
/* Odds, symbol generation and ticket logic                                   */
/* ========================================================================= */

static int ticketLuckIndex(void) {
    int value = ticketData[selectedTicket].baseLuck / 10;
    int luckUpgrade = findUpgrade("Scratch Luck");
    value += ticketLevel[selectedTicket];
    if (luckUpgrade >= 0) value += upgradeLevel[luckUpgrade] / 10;
    if (activeChallenge == 7) value = 0; /* Scratcher IRL: no luck upgrades. */
    if (value > 6) value = 6;
    if (value < 0) value = 0;
    return value;
}

static int scratchPower(void) {
    int power = 1, i;
    for (i = 0; i < UPGRADE_COUNT; i++) {
        if (strncmp(upgradeData[i].id, "Scratch Size_", 13) == 0)
            power += upgradeLevel[i];
        else if (strstr(upgradeData[i].id, "Coin") != 0 &&
                 strcmp(upgradeData[i].id, "Scratch Luck") != 0)
            power += upgradeLevel[i] * 2;
    }
    if (hasPerk("Muscle Memory")) power++;
    if (timerBoostFrames > 0) power += 3;
    return power;
}

static int scratchRequired(void) {
    double ratio = ticketData[selectedTicket].scratchRatio;
    int required = 3 + (int)((1.0 - ratio) * 10.0);
    if (stickyMatOn) required--;
    if (required < 2) required = 2;
    if (required > 18) required = 18;
    return required;
}

static double symbolWeight(const SymbolDef *symbol, int luckIndex) {
    int index = clampInt(luckIndex, 0, 6);
    return symbol->chances[index] > 0.0 ? symbol->chances[index] : 0.0;
}

static int chooseSymbolForTicket(int ticketIndex, int *counts) {
    int start = cardSymbolStart;
    int count = cardSymbolCount;
    int luck = ticketLuckIndex();
    int i, selected = -1;
    double total = 0.0, roll;
    (void)ticketIndex;
    for (i = 0; i < count; i++) {
        int symbolIndex = start + i;
        const SymbolDef *symbol = &symbolData[symbolIndex];
        if (symbol->maxCount > 0 && counts[symbolIndex] >= symbol->maxCount)
            continue;
        total += symbolWeight(symbol, luck);
    }
    if (total <= 0.0) return start;
    roll = randomUnit() * total;
    for (i = 0; i < count; i++) {
        int symbolIndex = start + i;
        const SymbolDef *symbol = &symbolData[symbolIndex];
        double weight;
        if (symbol->maxCount > 0 && counts[symbolIndex] >= symbol->maxCount)
            continue;
        weight = symbolWeight(symbol, luck);
        if (roll < weight) { selected = symbolIndex; break; }
        roll -= weight;
    }
    if (selected < 0) selected = start + randomRange(count);
    counts[selected]++;
    return selected;
}

static int countSymbolOnCard(int symbolIndex) {
    int i, count = 0;
    for (i = 0; i < slotCount; i++)
        if (!slots[i].blocked && slots[i].revealed && slots[i].symbolIndex == symbolIndex)
            count++;
    return count;
}

static double currentSymbolPercent(int symbolIndex) {
    const TicketDef *ticket = &ticketData[selectedTicket];
    double total = 0.0, own = 0.0;
    int i, luck = ticketLuckIndex();
    for (i = 0; i < ticket->symbolCount; i++) {
        int index = ticket->symbolStart + i;
        double w = symbolWeight(&symbolData[index], luck);
        total += w;
        if (index == symbolIndex) own = w;
    }
    if (total <= 0.0) return 0.0;
    return own * 100.0 / total;
}

static double upgradePrice(int index) {
    double price, growth;
    int i;
    if (index < 0 || index >= UPGRADE_COUNT) return 0.0;
    price = upgradeData[index].basePrice;
    growth = 1.0 + upgradeData[index].priceIncrease / 100.0;
    if (growth < 1.0) growth = 1.0;
    for (i = 0; i < upgradeLevel[index]; i++) {
        price *= growth;
        if (price > 1.0e300) return 1.0e300;
    }
    return price;
}

static double perkPrice(int index) {
    double price, growth;
    int i;
    if (index < 0 || index >= PERK_COUNT) return 0.0;
    price = perkData[index].price;
    growth = perkData[index].priceIncrease;
    if (growth < 1.0) growth = 1.0;
    for (i = 0; i < perkLevel[index]; i++) {
        price *= growth;
        if (price > 1.0e100) return 1.0e100;
    }
    return price;
}

/* ========================================================================= */
/* Achievement and reward handling                                            */
/* ========================================================================= */

static void unlockAchievement(int index) {
    if (index < 0 || index >= ACHIEVEMENT_COUNT) return;
    if (achievementEarned[index]) return;
    achievementEarned[index] = 1;
    jackPoints += (int)achievementData[index].tokens;
    setMessage("ACHIEVEMENT UNLOCKED");
}

static int findAchievement(const char *id) {
    int i;
    for (i = 0; i < ACHIEVEMENT_COUNT; i++)
        if (strcmp(achievementData[i].id, id) == 0) return i;
    return -1;
}

static void unlockAchievementById(const char *id) {
    unlockAchievement(findAchievement(id));
}

static void checkAchievements(void) {
    if (ticketPlayed >= 1) unlockAchievementById("FirstTicket");
    if (ticketPlayed >= 10) unlockAchievementById("TenTickets");
    if (ticketPlayed >= 100) unlockAchievementById("HundredTickets");
    if (lifetimeJackpots >= 1) unlockAchievementById("Jackpot_1");
    if (lifetimeJackpots >= 10) unlockAchievementById("Jackpot_10");
    if (lifetimeSuperJackpots >= 1) unlockAchievementById("SuperJackpot_1");
    if (prestigeCount >= 1) unlockAchievementById("Prestige_1");
    if (dishPlatesCleaned >= 10) unlockAchievementById("CleanedPlates_10");
}

/* ========================================================================= */
/* Ticket purchase, scratch and result                                        */
/* ========================================================================= */

static void addEarnings(double amount) {
    if (amount <= 0.0) return;
    cash += amount;
    totalWon += amount;
    lifetimeEarned += amount;
}

static void addJackpotPoints(int amount) {
    int perk = findPerk("Jackpot Power");
    if (amount <= 0) return;
    if (perk >= 0 && perkLevel[perk] > 0)
        amount *= (perkLevel[perk] + 1);
    jackPoints += amount;
}

static void addTicketXP(void) {
    const TicketDef *ticket = &ticketData[selectedTicket];
    int level = ticketLevel[selectedTicket];
    int maxLevel = 6 + (hasPerk("Experienced") ? 10 : 0);
    double xpGain = 1.0 + (double)revealedCount * 0.25;
    int need = ticket->xpNeeded;
    int i;
    if (cardWasManuallyScratched) xpGain *= 3.0 * (hasPerk("Learn by Doing") ? 3.0 : 1.0);
    if (hasPerk("Built Different")) xpGain *= 1.15;
    ticketXP[selectedTicket] += xpGain;
    while (level < maxLevel) {
        double req = (double)need;
        for (i = 0; i < level; i++) req *= ticket->xpIncreaseMult;
        if (hasPerk("PlateMaster5000") && selectedTicket == 0) req *= 0.5;
        if (hasPerk("Built Different")) req *= 0.85;
        if (req < 1.0) req = 1.0;
        if (ticketXP[selectedTicket] < req) break;
        ticketXP[selectedTicket] -= req;
        level++;
        ticketLevel[selectedTicket] = level;
        setMessage("TICKET LEVEL UP");
    }
}

static void clearTicketState(void) {
    int i;
    for (i = 0; i < MAX_CARD_SLOTS; i++) {
        slots[i].symbolIndex = 0;
        slots[i].scratch = 0;
        slots[i].revealed = 0;
        slots[i].blocked = 0;
    }
    slotCount = 9;
    cardSymbolStart = ticketData[selectedTicket].symbolStart;
    cardSymbolCount = ticketData[selectedTicket].symbolCount;
    revealedCount = 0;
    blockedCount = 0;
    jackpotCount = 0;
    superJackpotCount = 0;
    lastMatches = 0;
    lastPayout = 0.0;
    lastResult = 0;
    cardActive = 0;
    cardFinished = 0;
    cashoutEnabled = 0;
    cardWasManuallyScratched = 0;
    cardWasMagicScratched = 0;
    cardHasSpecialResult = 0;
    cardDropAnimation = 0;
}

static void endRun(void);

static int newTicket(int ticketIndex, int freePurchase) {
    const TicketDef *ticket;
    int counts[MAX_SYMBOLS];
    int i, blockAmount, tries, printErrorSlot = -1;
    double price;

    if (ticketIndex < 0 || ticketIndex >= TICKET_COUNT) return 0;
    if (cardActive) { setMessage("FINISH THE OPEN TICKET FIRST"); return 0; }
    if (!ticketUnlocked(ticketIndex)) { setMessage("TICKET STILL LOCKED"); return 0; }
    if (activeChallenge == 2 && challengeTicketsBought >= 15) {
        setMessage("LIMITED RUN: 15 TICKETS");
        return 0;
    }
    if (activeChallenge == 1 && ticketIndex != 0) {
        setMessage("2048 MODE: DAY JOB ONLY");
        return 0;
    }
    if (activeChallenge == 3 && freePurchase == 0) {
        setMessage("LUCKY BAG CHALLENGE: BUY A BAG");
        return 0;
    }
    if (activeChallenge == 6 && freePurchase != 2) {
        setMessage("GADGETS ONLY: AUTOMATION MUST BUY");
        return 0;
    }

    ticket = &ticketData[ticketIndex];
    price = ticket->price;
    if (activeChallenge == 0) price *= 1.2;
    if (activeChallenge == 4) price *= 0.5; /* Print Error: half price. */
    if (loanCount > 0) price *= (1.0 + (double)loanCount * 0.10);
    if ((freePurchase == 0 || freePurchase == 2) && cash < price) {
        setMessage("NOT ENOUGH CASH");
        return 0;
    }

    if (freePurchase == 0 || freePurchase == 2) {
        cash -= price;
        totalSpent += price;
    }
    selectedTicket = ticketIndex;
    cardSymbolStart = ticket->symbolStart;
    cardSymbolCount = ticket->symbolCount;
    if (activeChallenge == 5) {
        int sourceTicket = randomRange(TICKET_COUNT - 1);
        if (sourceTicket >= ticketIndex) sourceTicket++;
        cardSymbolStart = ticketData[sourceTicket].symbolStart;
        cardSymbolCount = ticketData[sourceTicket].symbolCount;
        setMessage("SHUFFLED SYMBOL SET");
    }
    slotCount = getSlotCount(ticketIndex);
    if (slotCount > MAX_CARD_SLOTS) slotCount = MAX_CARD_SLOTS;
    memset(counts, 0, sizeof(counts));

    for (i = 0; i < slotCount; i++) {
        slots[i].symbolIndex = chooseSymbolForTicket(ticketIndex, counts);
        slots[i].scratch = 0;
        slots[i].revealed = 0;
        slots[i].blocked = 0;
    }

    if (activeChallenge == 8) {
        int q, mostExpensive = 0;
        for (q = 0; q < TICKET_COUNT; q++) {
            if (ticketUnlocked(q) && ticketData[q].price > ticketData[mostExpensive].price)
                mostExpensive = q;
        }
        if (ticketIndex == mostExpensive) {
            furnaceFuel = 100;
            setMessage("FURNACE REFUELLED");
        }
    }

    if (activeChallenge == 4) {
        int errorChance = printerInk < 10 ? 25 : 5;
        if (printerInk > 0) printerInk--;
        if (randomRange(100) < errorChance) {
            printErrorSlot = randomRange(slotCount);
            slots[printErrorSlot].blocked = 1;
            setMessage("PRINT ERROR - SLOT MISPRINTED");
        }
        if (printerInk <= 0) {
            endRun();
            return 0;
        }
    }

    blockedCount = (printErrorSlot >= 0) ? 1 : 0;
    blockAmount = ticket->blockedMin;
    if (ticket->blockedMax > ticket->blockedMin)
        blockAmount += randomRange(ticket->blockedMax - ticket->blockedMin + 1);
    if (activeChallenge == 0) blockAmount += 1;
    if (blockAmount > slotCount - 1) blockAmount = slotCount - 1;
    for (i = 0; i < blockAmount; i++) {
        for (tries = 0; tries < 100; tries++) {
            int q = randomRange(slotCount);
            if (!slots[q].blocked) {
                slots[q].blocked = 1;
                blockedCount++;
                break;
            }
        }
    }

    revealedCount = 0;
    lastMatches = 0;
    lastPayout = 0.0;
    lastResult = 0;
    jackpotCount = 0;
    superJackpotCount = 0;
    cardActive = 1;
    cardFinished = 0;
    cashoutEnabled = 1;
    cardWasManuallyScratched = 0;
    cardWasMagicScratched = 0;
    cardHasSpecialResult = 0;
    cardDropAnimation = 18;
    challengeTicketsBought++;
    setMessage("TICKET DELIVERED");
    return 1;
}

static void deliverFreeTicket(int ticketIndex) {
    if (ticketIndex < 0 || ticketIndex >= TICKET_COUNT) return;
    newTicket(ticketIndex, 1);
}

static int calculateTicketPayout(double *payoutOut) {
    double payout = 0.0;
    double multiplier = resetMultiplier;
    double penalty = 0.0;
    int i, count, effectiveCount;

    jackpotCount = 0;
    superJackpotCount = 0;
    lastMatches = 0;

    for (i = 0; i < cardSymbolCount; i++) {
        int symbolIndex = cardSymbolStart + i;
        const SymbolDef *symbol = &symbolData[symbolIndex];
        int quantity;
        count = countSymbolOnCard(symbolIndex);
        if (count < symbol->countNeeded) continue;
        effectiveCount = count;
        if (symbol->maxCount > 0 && effectiveCount > symbol->maxCount)
            effectiveCount = symbol->maxCount;
        lastMatches += effectiveCount;
        quantity = (symbol->maxCount == 0) ? effectiveCount : 1;

        if (symbol->type == -1) {
            penalty += (symbol->value < 0.0 ? -symbol->value : symbol->value) * quantity;
            if (strcmp(symbol->id, "Ace") == 0) cardHasSpecialResult = 1;
        } else if (symbol->type == 1) {
            payout += symbol->value * quantity;
        } else if (symbol->type == 2) {
            payout += symbol->value * quantity;
            jackpotCount += quantity;
        } else if (symbol->type == 3) {
            if (activeChallenge != 5 && activeChallenge != 6) {
                payout += symbol->value * quantity;
                superJackpotCount += quantity;
            }
        } else if (symbol->type == 4) {
            if (symbol->value > 0.0) multiplier *= symbol->value;
        }
    }

    if (selectedTicket == 0 && hasPerk("Fine Dining")) {
        payout += 25.0;
        jackpotCount++;
        superJackpotCount++;
    }

    if (hasPerk("Clean Freak") && selectedTicket == 0)
        payout *= 1.0 + 0.20 * (double)ticketLevel[0] * (double)perkLevel[findPerk("Clean Freak")];

    if (hasPerk("Self Made Millionaire") && cardWasManuallyScratched)
        payout *= 1.0 + ((double)perkLevel[findPerk("Self Made Millionaire")] *
                         perkData[findPerk("Self Made Millionaire")].value / 100.0);

    if (hasPerk("Big Winner") && jackpotCount > 0)
        payout *= 1.0 + ((double)perkLevel[findPerk("Big Winner")] *
                         perkData[findPerk("Big Winner")].value / 100.0);

    if (hasPerk("Completionist") && revealedCount >= slotCount - blockedCount)
        payout *= 1.0 + ((double)perkLevel[findPerk("Completionist")] *
                         perkData[findPerk("Completionist")].value / 100.0);

    if (hasPerk("Less is More") && jackpotCount == 0)
        payout *= 1.0 + ((double)perkLevel[findPerk("Less is More")] *
                         perkData[findPerk("Less is More")].value / 100.0);

    if (hasPerk("Ignorance is Bliss")) {
        int unscratched = (slotCount - blockedCount) - revealedCount;
        if (unscratched > 0)
            payout *= 1.0 + ((double)unscratched *
                (double)perkLevel[findPerk("Ignorance is Bliss")] *
                perkData[findPerk("Ignorance is Bliss")].value / 100.0);
    }

    if (hasPerk("Smart Investment"))
        payout *= 1.0 + ((double)ticketLevel[selectedTicket] *
            (double)perkLevel[findPerk("Smart Investment")] *
            perkData[findPerk("Smart Investment")].value / 100.0);

    if (hasPerk("Muscle Memory"))
        payout *= 1.0 + (perkData[findPerk("Muscle Memory")].value / 100.0);

    if (activeChallenge == 7) {
        payout *= (jackpotCount > 0 ? 1000.0 : 1.0);
        if (superJackpotCount > 0) payout *= 1000000.0;
    }

    payout *= multiplier;
    if (penalty > 0.0) payout -= penalty;

    if (activeChallenge == 4 && printerInk <= 0) {
        runOver = 1;
        payout = 0.0;
    }

    *payoutOut = payout;
    return 1;
}

static void markTicketPlayed(void) {
    ticketPlayed++;
    if (activeChallenge >= 0 && activeChallenge < CHALLENGE_COUNT)
        challengeProgress[activeChallenge]++;
}

static void endRun(void) {
    runOver = 1;
    cash = 0.0;
    cardActive = 0;
    cardFinished = 1;
    lastResult = 3;
    setMessage("RUN OVER - PRESS R FOR PRESTIGE");
    checkAchievements();
}

static void addRunJackpot(int jp) {
    lifetimeJackpots += jp;
    addJackpotPoints(jp);
    checkAchievements();
}

static void resolveTicket(void) {
    double payout = 0.0;
    int finalChance;
    if (!cardActive) return;

    calculateTicketPayout(&payout);
    finalChance = isFinalChanceTicket(selectedTicket);

    /* Final Chance tickets are a single high-risk event in the original data. */
    if (finalChance) {
        double winChance = 0.0015 + (double)ticketLevel[selectedTicket] * 0.0001;
        int luck = findUpgrade("Scratch Luck");
        if (luck >= 0) winChance += (double)upgradeLevel[luck] * 0.00005;
        if (hasPerk("Super Lucky")) winChance *= 2.0;
        if (activeChallenge == 7) winChance *= 1000.0;
        if (randomUnit() < winChance) {
            payout = cash * 100.0;
            if (payout < ticketData[selectedTicket].price) payout = ticketData[selectedTicket].price * 100.0;
            superJackpotCount = 1;
            cardHasSpecialResult = 1;
            lastResult = 1;
        } else {
            payout = 0.0;
            lastResult = 3;
        }
    }

    if (!finalChance && cardHasSpecialResult && selectedTicket == 23) {
        endRun();
        markTicketPlayed();
        return;
    }

    if (lastResult != 3) {
        if (payout > 0.0) {
            if (activeChallenge == 0 && debt > 0.0) {
                double payDebt = payout < debt ? payout : debt;
                debt -= payDebt;
                payout -= payDebt;
            }
            if (loanCount > 0 && hasPerk("Loan Shark"))
                payout *= (double)loanCount;
            if (payout > 0.0) addEarnings(payout);
            lastResult = 1;
            if (payout > bestWin) bestWin = payout;
            if (jackpotCount > 0) addRunJackpot(jackpotCount);
            if (superJackpotCount > 0) {
                lifetimeSuperJackpots += superJackpotCount;
                addJackpotPoints(superJackpotCount * 5);
            }
            comboCount++;
            comboTimer = 60 * (5 + upgradeLevel[findUpgrade("Combo Time")]);
            if (comboCount > 1) {
                int combo = findUpgrade("Combo Count");
                if (combo >= 0) {
                    double bonus = 1.0 + (double)comboCount *
                        (double)upgradeData[combo].valueIncrease *
                        (double)upgradeLevel[combo] / 100.0;
                    if (bonus > 1.0) {
                        double extra = payout * (bonus - 1.0);
                        addEarnings(extra);
                        lastPayout += extra;
                    }
                }
            }
        } else if (payout < 0.0) {
            cash += payout;
            if (cash < 0.0) cash = 0.0;
            lastResult = 2;
            comboCount = 0;
            if (hasUpgrade("Mundo") && hasPerk("Picky Eater")) {
                cash -= payout;
                setMessage("MUNDO TRASHED THE BAD TICKET");
            }
        } else {
            lastResult = 2;
            comboCount = 0;
        }
    }

    lastPayout = payout;
    cardActive = 0;
    cardFinished = 1;
    cashoutEnabled = 0;
    markTicketPlayed();
    addTicketXP();
    if (hasUpgrade("Trash Can") && lastResult == 2) {
        int refund = findPerk("Refund");
        if (refund >= 0 && perkLevel[refund] > 0 &&
            randomRange(100) < perkLevel[refund] * 5) {
            setMessage("REFUND: FREE NEW TICKET");
            deliverFreeTicket(selectedTicket);
        }
    }
    if (lastResult == 3) endRun();
    if (activeChallenge == 0 && debt > 0.0 && cash <= 0.01) endRun();
    if (activeChallenge == 2 && challengeTicketsBought >= 15 && lastResult != 3)
        setMessage("LIMITED RUN COMPLETE");
    checkAchievements();
}

static void cashOutTicket(void) {
    if (!cardActive) return;
    if (activeChallenge == 0) {
        setMessage("HONOR SYSTEM: SCRATCH EVERY SLOT");
        return;
    }
    if (activeChallenge == 6) {
        setMessage("GADGETS ONLY: NO MANUAL CASH OUT");
        return;
    }
    resolveTicket();
}

static void revealSlot(int index, int manual) {
    int power, required, strength;
    if (!cardActive || index < 0 || index >= slotCount) return;
    if (activeChallenge == 6 && manual) {
        setMessage("GADGETS ONLY: SCRATCH BOT REQUIRED");
        return;
    }
    if (slots[index].blocked || slots[index].revealed) return;
    if (isMagicOnlyTicket(selectedTicket) && !hasUpgrade("Spell Book")) {
        setMessage("THIS TICKET NEEDS MAGIC");
        return;
    }

    strength = scratchPower();
    if (ticketData[selectedTicket].hardness < 99999 &&
        strength < ticketData[selectedTicket].hardness) {
        setMessage("SCRATCH POWER TOO LOW - BUY A COIN");
        return;
    }

    if (manual) cardWasManuallyScratched = 1;
    power = 1;
    if (hasUpgrade("Scratch Bot")) {
        int strengthIndex = findUpgrade("Scratch Bot Strength");
        if (!manual && strengthIndex >= 0)
            power += upgradeLevel[strengthIndex] / 2;
    }
    if (timerBoostFrames > 0) power += 2;
    if (stickyMatOn) power++;

    required = scratchRequired();
    slots[index].scratch += power;
    if (slots[index].scratch >= required) {
        slots[index].revealed = 1;
        revealedCount++;
        if (manual) cardWasManuallyScratched = 1;
        if (revealedCount >= slotCount - blockedCount)
            resolveTicket();
    }
}

static void trashTicket(void) {
    int refund = findPerk("Refund");
    if (!cardActive && !cardFinished) return;
    if (!hasUpgrade("Trash Can") || activeChallenge == 6 || activeChallenge == 0) {
        setMessage("TRASH CAN IS LOCKED");
        return;
    }
    if (cardActive) {
        cardActive = 0;
        cardFinished = 1;
    }
    if (refund >= 0 && perkLevel[refund] > 0 &&
        randomRange(100) < perkLevel[refund] * 5) {
        cash += ticketData[selectedTicket].price;
        setMessage("TICKET REFUNDED");
    } else {
        setMessage("TICKET TRASHED");
    }
    if (hasPerk("Recycling")) {
        ticketXP[selectedTicket] += 3.0;
    }
    cardFinished = 0;
    clearTicketState();
}

/* ========================================================================= */
/* Gadgets, upgrades, phone loans and side systems                            */
/* ========================================================================= */

static void applyPerkStarts(void) {
    if (hasPerk("Starter Kit")) botOn = 1;
    if (hasPerk("Air Condition")) fanOn = 1;
    if (hasPerk("Pet Lover")) mundoOn = 1;
    if (hasPerk("Magic")) spellBookOn = 1;
    if (hasPerk("Fully Automated")) subscriptionOn = 1;
    if (hasPerk("Time Travel")) eggTimerOn = 1;
}

static void buyUpgrade(int index) {
    double price;
    if (index < 0 || index >= UPGRADE_COUNT) return;
    if (!upgradeUnlocked(index)) { setMessage("UPGRADE NOT UNLOCKED YET"); return; }
    if (upgradeLevel[index] >= upgradeData[index].maxLevel) {
        setMessage("MAX LEVEL");
        return;
    }
    price = upgradePrice(index);
    if (cash < price) { setMessage("NOT ENOUGH CASH"); return; }

    cash -= price;
    totalSpent += price;
    upgradeLevel[index]++;

    if (strcmp(upgradeData[index].id, "Trash Can") == 0) trashCanOn = 1;
    if (strcmp(upgradeData[index].id, "Scratch Bot") == 0) botOn = 1;
    if (strcmp(upgradeData[index].id, "Fan") == 0) fanOn = 1;
    if (strcmp(upgradeData[index].id, "Sticky Mat") == 0) stickyMatOn = 1;
    if (strcmp(upgradeData[index].id, "Mundo") == 0) mundoOn = 1;
    if (strcmp(upgradeData[index].id, "Spell Book") == 0) spellBookOn = 1;
    if (strcmp(upgradeData[index].id, "Subscription Bot") == 0) subscriptionOn = 1;
    if (strcmp(upgradeData[index].id, "Egg Timer") == 0) eggTimerOn = 1;
    if (strcmp(upgradeData[index].id, "Level Up") == 0 &&
        ticketLevel[selectedTicket] < 6 + (hasPerk("Experienced") ? 10 : 0))
        ticketLevel[selectedTicket]++;

    if (strcmp(upgradeData[index].id, "Reset and Multiply") == 0) {
        resetMultiplier *= 1.0 + upgradeData[index].valueIncrease *
            (double)upgradeLevel[index] / 10.0;
    }
    if (strcmp(upgradeData[index].id, "The Machine") == 0)
        setMessage("THE MACHINE IS READY");
    else
        setMessage("UPGRADE PURCHASED");

    applyPerkStarts();
}

static void buyPerk(int index) {
    double price;
    if (index < 0 || index >= PERK_COUNT) return;
    if (perkLevel[index] >= perkData[index].maxCount) {
        setMessage("MAX PERK LEVEL");
        return;
    }
    if (!hasPerk("Night Market") && strcmp(perkData[index].id, "Night Market") != 0 &&
        index < 2) {
        setMessage("UNLOCK NIGHT MARKET FIRST");
        return;
    }
    price = perkPrice(index);
    if ((double)jackPoints < price) { setMessage("NOT ENOUGH JACK POINTS"); return; }

    jackPoints -= (int)price;
    perkLevel[index]++;
    applyPerkStarts();
    setMessage("PERMANENT UPGRADE BOUGHT");
}

static int pickBagTicket(int bagIndex) {
    const LuckyBagDef *bag = &bagData[bagIndex];
    double total = 0.0, roll;
    int i, chosen = 0;
    for (i = 0; i < bag->choiceCount; i++) {
        const BagChoice *choice = &bagChoices[bag->choiceStart + i];
        if (ticketUnlocked(choice->ticketIndex)) total += choice->weight;
    }
    if (total <= 0.0) return 0;
    roll = randomUnit() * total;
    for (i = 0; i < bag->choiceCount; i++) {
        const BagChoice *choice = &bagChoices[bag->choiceStart + i];
        if (!ticketUnlocked(choice->ticketIndex)) continue;
        if (roll < choice->weight) { chosen = choice->ticketIndex; break; }
        roll -= choice->weight;
    }
    return chosen;
}

static int pickShuffleTicket(int tierIndex) {
    const ShuffleTierDef *tier = &shuffleData[tierIndex];
    int tries;
    for (tries = 0; tries < 80; tries++) {
        int pos = tier->choiceStart + randomRange(tier->choiceCount);
        int index = shuffleChoices[pos];
        if (ticketUnlocked(index)) return index;
    }
    return 0;
}

static void buyLuckyBag(int index) {
    const LuckyBagDef *bag;
    int quantity, i, ticket;
    if (index < 0 || index >= 5) return;
    bag = &bagData[index];
    if (cash < bag->price) { setMessage("NOT ENOUGH CASH"); return; }
    cash -= bag->price;
    totalSpent += bag->price;
    quantity = bag->minCount;
    if (bag->maxCount > bag->minCount)
        quantity += randomRange(bag->maxCount - bag->minCount + 1);
    freeTicketCount = 0;
    freeTicketPos = 0;
    for (i = 0; i < quantity && i < 4; i++) {
        ticket = pickBagTicket(index);
        freeTicketQueue[freeTicketCount++] = ticket;
    }
    if (freeTicketCount > 0 && !cardActive)
        deliverFreeTicket(freeTicketQueue[freeTicketPos++]);
    setMessage("LUCKY BAG OPENED");
}

static void buyShuffle(int index) {
    int ticket;
    if (index < 0 || index >= 5) return;
    if (cash < shuffleData[index].price) { setMessage("NOT ENOUGH CASH"); return; }
    cash -= shuffleData[index].price;
    totalSpent += shuffleData[index].price;
    ticket = pickShuffleTicket(index);
    if (!cardActive) deliverFreeTicket(ticket);
    setMessage("SHUFFLE TICKET DELIVERED");
}

static void runPrestige(void) {
    int i;
    double reward;
    if (!prestigePopup) return;
    if (cardActive) { setMessage("CASH OUT FIRST"); return; }
    if (lifetimeEarned < 20000000.0 && !runOver) {
        setMessage("PRESTIGE NEEDS $20M LIFETIME");
        prestigePopup = 0;
        return;
    }

    reward = 1.0;
    if (lifetimeEarned >= 1e23) reward = 100.0;
    else if (lifetimeEarned >= 1e16) reward = 25.0;
    else if (lifetimeEarned >= 1e10) reward = 10.0;
    else if (lifetimeEarned >= 1e7) reward = 2.0;
    if (activeChallenge >= 0 && activeChallenge < CHALLENGE_COUNT)
        reward += 1.0;

    jackPoints += (int)reward;
    prestigeCount++;
    cash = hasPerk("Allowance") ? 100.0 : 5.0;
    if (hasPerk("Muscle Memory")) cash += 25.0;
    debt = 0.0;
    loanCount = 0;
    ticketPlayed = 0;
    challengeTicketsBought = 0;
    activeChallenge = -1;
    runOver = 0;
    comboCount = 0;
    comboTimer = 0;
    resetMultiplier = 1.0;
    totalWon = 0.0;
    totalSpent = 0.0;
    bestWin = 0.0;
    for (i = 0; i < UPGRADE_COUNT; i++) upgradeLevel[i] = 0;
    for (i = 0; i < TICKET_COUNT; i++) {
        ticketLevel[i] = 0;
        ticketXP[i] = 0.0;
    }
    selectedTicket = 0;
    storeCursor = 0;
    selectedChallenge = 0;
    storePage = 0;
    upgradePage = 0;
    upperTab = 0;
    upperPage = 0;
    lowerMode = 0;
    clearTicketState();
    if (hasPerk("Starter Kit")) {
        int bot = findUpgrade("Scratch Bot");
        if (bot >= 0) upgradeLevel[bot] = 1;
        botOn = 1;
    }
    if (hasPerk("Air Condition")) {
        int fan = findUpgrade("Fan");
        if (fan >= 0) upgradeLevel[fan] = 1;
        fanOn = 1;
    }
    if (hasPerk("Pet Lover")) {
        int mundo = findUpgrade("Mundo");
        if (mundo >= 0) upgradeLevel[mundo] = 1;
        mundoOn = 1;
    }
    if (hasPerk("Magic")) {
        int spell = findUpgrade("Spell Book");
        if (spell >= 0) upgradeLevel[spell] = 1;
        spellBookOn = 1;
    }
    prestigePopup = 0;
    setMessage("NEW PRESTIGE RUN STARTED");
    unlockAchievementById("Prestige_1");
}

/* Day Job / dishwasher. Scrubbing a plate is its own tactile action. */
static void startNewPlate(void) {
    dishProgress = 0;
    dishBroken = 0;
    dishDirt = 12 + randomRange(9);
    platePointerX = 128;
    platePointerY = 105;
}

static void scrubPlate(int x, int y) {
    int soft = hasPerk("Soft Hands") ? perkLevel[findPerk("Soft Hands")] : 0;
    if (x < 34 || x > 222 || y < 45 || y > 158) return;
    if (dishBroken) return;
    dishProgress += 2 + (hasUpgrade("Fan") ? 1 : 0);
    if (randomRange(1000) < (8 - soft) * 2) {
        dishBroken = 1;
        dishRewardFlash = 30;
        cash -= 2.0;
        if (cash < 0.0) cash = 0.0;
        setMessage("PLATE BROKE");
        return;
    }
    if (dishProgress >= 100) {
        double reward = 2.0;
        int cleanFreak = findPerk("Clean Freak");
        int dayLevel = ticketLevel[0];
        if (cleanFreak >= 0)
            reward *= 1.0 + ((double)perkLevel[cleanFreak] *
                             perkData[cleanFreak].value / 100.0);
        if (dayLevel > 0) reward *= 1.0 + (double)dayLevel * 0.1;
        addEarnings(reward);
        dishPlatesCleaned++;
        dishRewardFlash = 60;
        unlockAchievementById("CleanedPlates_10");
        setMessage("CLEAN PLATE - CASH EARNED");
        startNewPlate();
    }
}

static void openPhone(void) {
    phoneOpen = 1;
    upperPage = 4;
    lowerMode = 3;
    setMessage("PHONE - LOANS AND CALLS");
}

static void takeLoan(int index) {
    double amount;
    const LoanDef *loan;
    if (index < 0 || index >= 5) return;
    if (activeChallenge == 0 || activeChallenge == 8) {
        setMessage("LOANS BLOCKED IN THIS RUN");
        return;
    }
    loan = &loanData[index];
    if (phoneLoanSeverity == 0) amount = loan->lowValue;
    else if (phoneLoanSeverity == 1) amount = loan->mediumValue;
    else amount = loan->highValue;
    amount *= 100.0;
    cash += amount;
    debt += amount * 1.2;
    loanCount++;
    loansSigned++;
    setMessage("LOAN RECEIVED - REPAY WITH INTEREST");
}

static void repayLoans(void) {
    double payment;
    if (debt <= 0.0) { setMessage("NO ACTIVE DEBT"); return; }
    payment = cash < debt ? cash : debt;
    cash -= payment;
    debt -= payment;
    if (debt < 0.01) {
        debt = 0.0;
        loanCount = 0;
        setMessage("LOAN PAID OFF");
    } else {
        setMessage("PARTIAL LOAN PAYMENT");
    }
}

/* Machine table tiers are data-driven: feeds progress to the next tier. */
static void feedMachine(void) {
    int need;
    if (!hasUpgrade("The Machine")) {
        setMessage("THE MACHINE IS LOCKED");
        return;
    }
    if (machineTier >= 25) {
        setMessage("THE MACHINE IS MAXED");
        return;
    }
    if (!cardFinished && !cardActive) {
        setMessage("BUY A TICKET TO FEED THE MACHINE");
        return;
    }
    if (cardActive) {
        setMessage("FINISH THE TICKET BEFORE FEEDING");
        return;
    }
    need = machineTierData[machineTier].paymentCount;
    machineFeedCount++;
    cardFinished = 0;
    clearTicketState();
    if (machineFeedCount >= need) {
        machineFeedCount = 0;
        machineTier++;
        souls += machineTierData[machineTier].souls;
        setMessage("MACHINE TIER INCREASED");
    } else {
        setMessage("TICKET FED TO THE MACHINE");
    }
}

static void startChallenge(int index) {
    int i;
    if (index < 0 || index >= CHALLENGE_COUNT) return;
    if (index > 0 && lifetimeEarned < 20000000.0) {
        setMessage("CHALLENGE STILL LOCKED");
        return;
    }
    activeChallenge = index;
    selectedTicket = (index == 2) ? 1 : 0;
    clearTicketState();
    challengeTicketsBought = 0;
    challengeMaxTickets = 0;
    runOver = 0;
    if (index == 0) {
        cash = 0.0;
        debt = 45000.0;
        loanCount = 3;
    } else if (index == 2) {
        cash = 8000.0;
        challengeMaxTickets = 15;
        for (i = 0; i < TICKET_COUNT; i++)
            if (ticketData[i].unlockMoney <= 2000.0)
                ticketLevel[i] = 2;
    } else if (index == 3) {
        cash = 5.0;
        storePage = 1;
    } else if (index == 4) {
        cash = 10000.0;
        printerInk = 50;
    } else if (index == 5) {
        cash = 10.0;
    } else if (index == 6) {
        int q;
        cash = 100000.0;
        botOn = fanOn = mundoOn = subscriptionOn = eggTimerOn = 1;
        q = findUpgrade("Scratch Bot"); if (q >= 0) upgradeLevel[q] = 1;
        q = findUpgrade("Fan"); if (q >= 0) upgradeLevel[q] = 1;
        q = findUpgrade("Mundo"); if (q >= 0) upgradeLevel[q] = 1;
        q = findUpgrade("Egg Timer"); if (q >= 0) upgradeLevel[q] = 1;
        q = findUpgrade("Subscription Bot"); if (q >= 0) upgradeLevel[q] = 1;
        q = findPerk("Dishwasher"); if (q >= 0) perkLevel[q] = 1;
        q = findPerk("Electric Fan"); if (q >= 0) perkLevel[q] = 1;
        q = findPerk("Booster Kit"); if (q >= 0) perkLevel[q] = 1;
    } else if (index == 7) {
        cash = 100.0;
    } else if (index == 8) {
        cash = 1e9;
        furnaceFuel = 60;
    }
    upperPage = 0;
    upperTab = 0;
    lowerMode = 0;
    setMessage("CHALLENGE STARTED");
}

/* ========================================================================= */
/* Persistence                                                                */
/* ========================================================================= */

static void saveGame(void) {
    SaveData data;
    FILE *file;
    int i;
    if (!fatReady) { saveNotice = 30; return; }

    memset(&data, 0, sizeof(data));
    data.magic = SAVE_MAGIC;
    data.version = SAVE_VERSION;
    data.cash = cash;
    data.lifetimeEarned = lifetimeEarned;
    data.totalWon = totalWon;
    data.totalSpent = totalSpent;
    data.bestWin = bestWin;
    data.debt = debt;
    data.resetMultiplier = resetMultiplier;
    data.ticketPlayed = ticketPlayed;
    data.selectedTicket = selectedTicket;
    data.storeCursor = storeCursor;
    data.selectedUpgrade = selectedUpgrade;
    data.selectedPerk = selectedPerk;
    data.selectedChallenge = selectedChallenge;
    data.selectedBag = selectedBag;
    data.selectedShuffle = selectedShuffle;
    data.storePage = storePage;
    data.upgradePage = upgradePage;
    data.upperPage = upperPage;
    data.upperTab = upperTab;
    data.lowerMode = lowerMode;
    for (i = 0; i < TICKET_COUNT; i++) {
        data.ticketLevel[i] = ticketLevel[i];
        data.ticketXP[i] = ticketXP[i];
    }
    for (i = 0; i < UPGRADE_COUNT; i++) data.upgradeLevel[i] = upgradeLevel[i];
    for (i = 0; i < PERK_COUNT; i++) data.perkLevel[i] = perkLevel[i];
    for (i = 0; i < CHALLENGE_COUNT; i++) {
        data.challengeProgress[i] = challengeProgress[i];
        data.challengeCompleted[i] = challengeCompleted[i];
    }
    for (i = 0; i < ACHIEVEMENT_COUNT; i++) data.achievementEarned[i] = achievementEarned[i];
    data.jackpotCount = jackpotCount;
    data.superJackpotCount = superJackpotCount;
    data.prestigeCount = prestigeCount;
    data.jackPoints = jackPoints;
    data.lifetimeJackpots = lifetimeJackpots;
    data.lifetimeSuperJackpots = lifetimeSuperJackpots;
    data.machineTier = machineTier;
    data.machineFeedCount = machineFeedCount;
    data.souls = souls;
    data.fanCharge = fanCharge;
    data.eggTimerCharge = eggTimerCharge;
    data.printerInk = printerInk;
    data.printerInkRefills = printerInkRefills;
    data.furnaceFuel = furnaceFuel;
    data.debtCount = loanCount;
    data.loansSigned = loansSigned;
    data.dishProgress = dishProgress;
    data.dishDirt = dishDirt;
    data.dishBroken = dishBroken;
    data.dishPlatesCleaned = dishPlatesCleaned;
    data.stickyMatOn = stickyMatOn;
    data.botOn = botOn;
    data.fanOn = fanOn;
    data.spellBookOn = spellBookOn;
    data.trashCanOn = trashCanOn;
    data.mundoOn = mundoOn;
    data.subscriptionOn = subscriptionOn;
    data.dishwasherOn = dishwasherOn;
    data.eggTimerOn = eggTimerOn;
    data.activeChallenge = activeChallenge;
    data.challengeTicketsBought = challengeTicketsBought;
    data.challengeMaxTickets = challengeMaxTickets;
    data.runOver = runOver;
    data.ticketActive = cardActive;
    data.cardFinished = cardFinished;
    data.slotCount = slotCount;
    data.cardSymbolStart = cardSymbolStart;
    data.cardSymbolCount = cardSymbolCount;
    data.revealedCount = revealedCount;
    data.blockedCount = blockedCount;
    data.lastResult = lastResult;
    data.cardWasManuallyScratched = cardWasManuallyScratched;
    data.cardWasMagicScratched = cardWasMagicScratched;
    data.lastMatches = lastMatches;
    data.lastPayout = lastPayout;
    for (i = 0; i < MAX_CARD_SLOTS; i++) {
        data.slotSymbol[i] = slots[i].symbolIndex;
        data.slotScratch[i] = slots[i].scratch;
        data.slotRevealed[i] = slots[i].revealed;
        data.slotBlocked[i] = slots[i].blocked;
    }
    data.randomState = randomState;

    file = fopen(savePath, "wb");
    if (file) {
        if (fwrite(&data, sizeof(data), 1, file) == 1) {
            saveNotice = 90;
        } else {
            saveNotice = 30;
        }
        fclose(file);
    } else {
        saveNotice = 30;
    }
}

static void loadGame(void) {
    SaveData data;
    FILE *file;
    int i;
    if (!fatReady) return;
    file = fopen(savePath, "rb");
    if (!file) return;
    if (fread(&data, sizeof(data), 1, file) != 1) {
        fclose(file);
        return;
    }
    fclose(file);
    if (data.magic != SAVE_MAGIC || data.version != SAVE_VERSION) return;

    cash = data.cash;
    lifetimeEarned = data.lifetimeEarned;
    totalWon = data.totalWon;
    totalSpent = data.totalSpent;
    bestWin = data.bestWin;
    debt = data.debt;
    resetMultiplier = data.resetMultiplier > 0.0 ? data.resetMultiplier : 1.0;
    ticketPlayed = data.ticketPlayed;
    selectedTicket = clampInt(data.selectedTicket, 0, TICKET_COUNT - 1);
    storeCursor = clampInt(data.storeCursor, 0, TICKET_COUNT - 1);
    selectedUpgrade = clampInt(data.selectedUpgrade, 0, UPGRADE_COUNT - 1);
    selectedPerk = clampInt(data.selectedPerk, 0, PERK_COUNT - 1);
    selectedChallenge = clampInt(data.selectedChallenge, 0, CHALLENGE_COUNT - 1);
    selectedBag = clampInt(data.selectedBag, 0, 4);
    selectedShuffle = clampInt(data.selectedShuffle, 0, 4);
    storePage = clampInt(data.storePage, 0, 2);
    upgradePage = clampInt(data.upgradePage, 0, 2);
    upperPage = clampInt(data.upperPage, 0, 4);
    upperTab = clampInt(data.upperTab, 0, 1);
    lowerMode = clampInt(data.lowerMode, 0, 3);
    for (i = 0; i < TICKET_COUNT; i++) {
        ticketLevel[i] = clampInt(data.ticketLevel[i], 0, 30);
        ticketXP[i] = data.ticketXP[i] < 0.0 ? 0.0 : data.ticketXP[i];
    }
    for (i = 0; i < UPGRADE_COUNT; i++)
        upgradeLevel[i] = clampInt(data.upgradeLevel[i], 0, upgradeData[i].maxLevel);
    for (i = 0; i < PERK_COUNT; i++)
        perkLevel[i] = clampInt(data.perkLevel[i], 0, perkData[i].maxCount);
    for (i = 0; i < CHALLENGE_COUNT; i++) {
        challengeProgress[i] = data.challengeProgress[i] < 0 ? 0 : data.challengeProgress[i];
        challengeCompleted[i] = data.challengeCompleted[i] ? 1 : 0;
    }
    for (i = 0; i < ACHIEVEMENT_COUNT; i++)
        achievementEarned[i] = data.achievementEarned[i] ? 1 : 0;

    jackpotCount = data.jackpotCount;
    superJackpotCount = data.superJackpotCount;
    prestigeCount = data.prestigeCount;
    jackPoints = data.jackPoints < 0 ? 0 : data.jackPoints;
    lifetimeJackpots = data.lifetimeJackpots;
    lifetimeSuperJackpots = data.lifetimeSuperJackpots;
    machineTier = clampInt(data.machineTier, 0, 25);
    machineFeedCount = clampInt(data.machineFeedCount, 0, 100);
    souls = clampInt(data.souls, 0, 1000000);
    fanCharge = clampInt(data.fanCharge, 0, 100000);
    eggTimerCharge = clampInt(data.eggTimerCharge, 0, 100000);
    printerInk = clampInt(data.printerInk, 0, 1000000);
    printerInkRefills = clampInt(data.printerInkRefills, 0, 1000000);
    furnaceFuel = clampInt(data.furnaceFuel, 0, 100);
    loanCount = clampInt(data.debtCount, 0, 999);
    loansSigned = clampInt(data.loansSigned, 0, 1000000);
    dishProgress = clampInt(data.dishProgress, 0, 99);
    dishDirt = clampInt(data.dishDirt, 0, 30);
    dishBroken = data.dishBroken ? 1 : 0;
    dishPlatesCleaned = clampInt(data.dishPlatesCleaned, 0, 10000000);

    stickyMatOn = data.stickyMatOn ? 1 : 0;
    botOn = data.botOn ? 1 : 0;
    fanOn = data.fanOn ? 1 : 0;
    spellBookOn = data.spellBookOn ? 1 : 0;
    trashCanOn = data.trashCanOn ? 1 : 0;
    mundoOn = data.mundoOn ? 1 : 0;
    subscriptionOn = data.subscriptionOn ? 1 : 0;
    dishwasherOn = data.dishwasherOn ? 1 : 0;
    eggTimerOn = data.eggTimerOn ? 1 : 0;
    activeChallenge = (data.activeChallenge >= 0 && data.activeChallenge < CHALLENGE_COUNT)
                      ? data.activeChallenge : -1;
    challengeTicketsBought = data.challengeTicketsBought;
    challengeMaxTickets = data.challengeMaxTickets;
    runOver = data.runOver ? 1 : 0;
    cardActive = data.ticketActive ? 1 : 0;
    cardFinished = data.cardFinished ? 1 : 0;
    slotCount = clampInt(data.slotCount, 1, MAX_CARD_SLOTS);
    cardSymbolStart = clampInt(data.cardSymbolStart, 0, SYMBOL_COUNT - 1);
    cardSymbolCount = clampInt(data.cardSymbolCount, 1, SYMBOL_COUNT - cardSymbolStart);
    revealedCount = clampInt(data.revealedCount, 0, slotCount);
    blockedCount = clampInt(data.blockedCount, 0, slotCount - 1);
    lastResult = clampInt(data.lastResult, 0, 3);
    cardWasManuallyScratched = data.cardWasManuallyScratched ? 1 : 0;
    cardWasMagicScratched = data.cardWasMagicScratched ? 1 : 0;
    lastMatches = data.lastMatches;
    lastPayout = data.lastPayout;
    for (i = 0; i < MAX_CARD_SLOTS; i++) {
        slots[i].symbolIndex = clampInt(data.slotSymbol[i], 0, SYMBOL_COUNT - 1);
        slots[i].scratch = clampInt(data.slotScratch[i], 0, 30);
        slots[i].revealed = data.slotRevealed[i] ? 1 : 0;
        slots[i].blocked = data.slotBlocked[i] ? 1 : 0;
    }
    randomState = data.randomState ? data.randomState : 0x8127A5C3u;
    cashoutEnabled = cardActive;
    applyPerkStarts();
}

static void initStorage(void) {
    fatReady = fatInitDefault() ? 1 : 0;
    if (fatReady) {
        const char *drive = fatGetDefaultDrive();
        if (drive && drive[0])
            snprintf(savePath, sizeof(savePath), "%sSCRITCHY.SAV", drive);
        loadGame();
    }
}

/* ========================================================================= */
/* The original-style store and right-side upgrade panels                     */
/* ========================================================================= */

static void drawHeaderBar(const char *title) {
    fillRect(0, 0, SCREEN_W, 27, BLUE);
    fillRect(0, 26, SCREEN_W, 2, CYAN);
    drawText(7, 7, title, GOLD, 2);
    drawText(144, 10, upperTab == 0 ? "Y UPGRADES" : "Y STORE", WHITE, 1);
}

static void drawLeftTicketList(void) {
    int row, index;
    fillRect(3, 32, 80, 157, C15(3,7,15));
    drawRect(3, 32, 80, 157, C15(11,20,33));

    if (upperTab == 1) {
        static const char *names[3] = {"GADGETS", "TICKETS", "JACK PERKS"};
        drawText(7, 36, "UPGRADES", CYAN, 1);
        for (row = 0; row < 3; row++) {
            int y = 54 + row * 32;
            fillRect(6, y, 74, 27,
                     row == upgradePage ? C15(10,24,34) : C15(6,12,21));
            drawRect(6, y, 74, 27,
                     row == upgradePage ? GOLD : C15(14,23,34));
            drawTextLimit(10, y + 9, names[row], WHITE, 1, 10);
        }
        drawText(8, 160, "L/R CHANGE", CYAN, 1);
        return;
    }

    drawText(7, 36, "TICKETS", CYAN, 1);
    for (row = 0; row < STORE_ROWS; row++) {
        int ordinal = storeScroll + row;
        int y = 48 + row * 22;
        if (ordinal >= TICKET_COUNT) break;
        index = ticketOrder[ordinal];
        if (index == selectedTicket)
            fillRect(6, y, 74, 20, C15(10,24,34));
        else
            fillRect(6, y, 74, 20, ticketUnlocked(index) ? C15(6,12,21) : C15(3,5,9));
        drawRect(6, y, 74, 20, index == selectedTicket ? GOLD : C15(14,23,34));
        if (ticketUnlocked(index)) {
            drawTextLimit(9, y + 3, ticketData[index].id, WHITE, 1, 11);
            moneyText(9, y + 12, ticketData[index].price, GOLD, 1);
        } else {
            drawText(14, y + 6, "LOCKED", MUTED, 1);
        }
    }
}
static void drawStoreDetails(void) {
    const TicketDef *ticket = &ticketData[selectedTicket];
    int i, y, maxRows = 5;
    char title[32];
    drawWoodTable(87, 32, 121, 156);
    drawPanel(92, 37, 111, 29, C15(10,12,19), C15(31,24,11));
    drawTextLimit(98, 43, ticket->id, GOLD, 2, 17);
    drawTextLimit(98, 58, ticket->description, WHITE, 1, 17);

    drawPanel(93, 71, 109, 54, C15(7,10,17), C15(22,17,11));
    drawText(98, 76, "SYMBOL CHANCE", CYAN, 1);
    for (i = 0; i < ticket->symbolCount && i < maxRows; i++) {
        int symbolIndex = ticket->symbolStart + i;
        y = 88 + i * 7;
        drawTextLimit(99, y, symbolData[symbolIndex].id, WHITE, 1, 10);
        {
            double p = currentSymbolPercent(symbolIndex);
            int percent = (int)p;
            drawNumber(174, y, percent, GOLD, 1);
            drawText(187, y, "%", WHITE, 1);
        }
    }

    drawPanel(95, 132, 104, 25, YELLOW, C15(31,31,31));
    drawText(105, 140, "A  BUY TICKET", C15(7,8,9), 1);
    moneyText(160, 140, ticket->price, C15(7,8,9), 1);

    drawText(92, 165, "LUCK", CYAN, 1);
    drawNumber(120, 165, ticket->baseLuck, WHITE, 1);
    drawText(143, 165, "HARD", CYAN, 1);
    drawNumber(180, 165, ticket->hardness, WHITE, 1);
    (void)title;
}

static void drawSmallUpgradeCard(int x, int y, int index) {
    int level;
    if (index < 0 || index >= UPGRADE_COUNT) return;
    level = upgradeLevel[index];
    drawPanel(x, y, 47, 34, C15(5,18,23), C15(12,32,35));
    drawCircle(x + 9, y + 9, 4, level > 0 ? GREEN : MUTED);
    drawTextLimit(x + 16, y + 4, upgradeData[index].id, WHITE, 1, 5);
    drawText(x + 5, y + 19, "LV", CYAN, 1);
    drawNumber(x + 18, y + 19, level, GOLD, 1);
    drawText(x + 5, y + 27, level >= upgradeData[index].maxLevel ? "MAX" : "BUY", level >= upgradeData[index].maxLevel ? GREEN : YELLOW, 1);
}

static void drawRightSidebar(void) {
    int idx1 = findUpgrade("Scratch Luck");
    int idx2 = findUpgrade("Scratch Size_Base Coin");
    int idx3 = findUpgrade("Tin Coin");
    fillRect(211, 32, 42, 157, C15(2,9,13));
    drawRect(211, 32, 42, 157, C15(12,28,32));
    drawText(215, 36, "UPG", CYAN, 1);
    if (upperTab == 0) {
        drawSmallUpgradeCard(214, 49, idx1);
        drawSmallUpgradeCard(214, 87, idx2);
        drawSmallUpgradeCard(214, 125, idx3);
        drawPanel(214, 164, 36, 21, TEAL, CYAN);
        drawText(217, 171, "R JP", WHITE, 1);
    } else if (upgradePage == 2) {
        drawText(215, 51, "JACK", GOLD, 1);
        drawText(215, 60, "POINTS", GOLD, 1);
        moneyText(215, 73, (double)jackPoints, WHITE, 1);
        drawText(215, 95, "PRESTIGE", CYAN, 1);
        drawNumber(215, 107, prestigeCount, WHITE, 1);
        drawText(215, 133, "SOULS", CYAN, 1);
        drawNumber(215, 145, souls, GOLD, 1);
        drawText(215, 171, "R INFO", WHITE, 1);
    } else {
        int panelIndex = upgradePage == 0 ? 0 : 1;
        int first = upgradeOrdinalToIndex(panelIndex, upgradeScroll);
        int second = upgradeOrdinalToIndex(panelIndex, upgradeScroll + 1);
        int third = upgradeOrdinalToIndex(panelIndex, upgradeScroll + 2);
        drawSmallUpgradeCard(214, 49, first);
        drawSmallUpgradeCard(214, 87, second);
        drawSmallUpgradeCard(214, 125, third);
        drawPanel(214, 164, 36, 21, TEAL, CYAN);
        drawText(217, 171, "A BUY", WHITE, 1);
    }
}

static void drawUpgradeList(void) {
    int index, panelIndex, row, y;
    drawWoodTable(87, 32, 121, 156);
    if (upgradePage == 2) {
        drawText(94, 39, "JACK POINT PERKS", GOLD, 1);
        for (row = 0; row < UPGRADE_ROWS; row++) {
            index = perkScroll + row;
            y = 52 + row * 19;
            if (index >= PERK_COUNT) break;
            fillRect(92, y, 110, 17, index == selectedPerk ? C15(23,17,5) : C15(8,9,13));
            drawRect(92, y, 110, 17, index == selectedPerk ? GOLD : C15(21,18,14));
            drawTextLimit(96, y + 5, perkData[index].id, WHITE, 1, 13);
            drawNumber(184, y + 5, perkLevel[index], CYAN, 1);
        }
        drawText(94, 168, "A BUY  R PRESTIGE", GOLD, 1);
    } else {
        panelIndex = upgradePage == 0 ? 0 : 1;
        drawText(94, 39, upgradePage == 0 ? "GADGETS" : "TICKET UPGRADES", GOLD, 1);
        for (row = 0; row < UPGRADE_ROWS; row++) {
            index = upgradeOrdinalToIndex(panelIndex, upgradeScroll + row);
            y = 52 + row * 19;
            if (index < 0) break;
            fillRect(92, y, 110, 17, index == selectedUpgrade ? C15(5,23,26) : C15(8,9,13));
            drawRect(92, y, 110, 17, index == selectedUpgrade ? CYAN : C15(20,18,14));
            drawTextLimit(96, y + 5, upgradeData[index].id, WHITE, 1, 13);
            drawNumber(185, y + 5, upgradeLevel[index], GOLD, 1);
        }
        if (selectedUpgrade >= 0) {
            drawText(94, 169, "A BUY  COST", CYAN, 1);
            moneyText(150, 169, upgradePrice(selectedUpgrade), GOLD, 1);
        }
    }
}

static void drawStatsScreen(void) {
    int y = 38;
    drawWoodTable(5, 33, 246, 156);
    drawText(14, 39, "RUN STATISTICS", GOLD, 2);
    drawText(15, y + 22, "CASH", CYAN, 1); moneyText(150, y + 22, cash, WHITE, 1);
    drawText(15, y + 40, "LIFETIME EARNED", CYAN, 1); moneyText(150, y + 40, lifetimeEarned, WHITE, 1);
    drawText(15, y + 58, "TOTAL WON", CYAN, 1); moneyText(150, y + 58, totalWon, WHITE, 1);
    drawText(15, y + 76, "TOTAL SPENT", CYAN, 1); moneyText(150, y + 76, totalSpent, WHITE, 1);
    drawText(15, y + 94, "TICKETS PLAYED", CYAN, 1); drawNumber(200, y + 94, ticketPlayed, WHITE, 1);
    drawText(15, y + 112, "BEST WIN", CYAN, 1); moneyText(150, y + 112, bestWin, GOLD, 1);
    drawText(15, y + 130, "JACK POINTS", CYAN, 1); drawNumber(200, y + 130, jackPoints, GOLD, 1);
    {
        int goal = -1, i;
        for (i = 0; i < 33; i++) {
            if (lifetimeEarned < progressionMoney[i]) { goal = i; break; }
        }
        drawText(15, 174, "NEXT PROGRESSION", CYAN, 1);
        if (goal >= 0) moneyText(150, 174, progressionMoney[goal], GOLD, 1);
        else drawText(150, 174, "ALL UNLOCKED", GREEN, 1);
    }
}

static void drawChallengesScreen(void) {
    int i, y;
    drawWoodTable(4, 33, 248, 156);
    drawText(11, 39, "CHALLENGES", GOLD, 2);
    for (i = 0; i < CHALLENGE_COUNT; i++) {
        int index = challengeScroll + i;
        y = 58 + i * 14;
        if (index >= CHALLENGE_COUNT || y > 176) break;
        fillRect(9, y, 236, 12, index == selectedChallenge ? C15(13,21,26) : C15(7,10,16));
        drawRect(9, y, 236, 12, index == selectedChallenge ? GOLD : MUTED);
        drawTextLimit(13, y + 3, challengeData[index].id, WHITE, 1, 18);
        drawTextLimit(144, y + 3, challengeData[index].goal, CYAN, 1, 7);
        drawTextLimit(195, y + 3, challengeUnlockData[index], MUTED, 1, 8);
    }
    drawText(11, 179, activeChallenge >= 0 ? "A ABANDON / B BACK" : "A START CHALLENGE", GOLD, 1);
}

static void drawAchievementsScreen(void) {
    int row, index, y;
    drawWoodTable(4, 33, 248, 156);
    drawText(11, 39, "ACHIEVEMENTS", GOLD, 2);
    for (row = 0; row < 8; row++) {
        index = achievementScroll + row;
        y = 57 + row * 15;
        if (index >= ACHIEVEMENT_COUNT) break;
        fillRect(9, y, 236, 13, achievementEarned[index] ? C15(8,22,12) : C15(6,8,13));
        drawRect(9, y, 236, 13, achievementEarned[index] ? GREEN : MUTED);
        drawTextLimit(13, y + 3, achievementData[index].name, WHITE, 1, 15);
        drawTextLimit(146, y + 3, achievementEarned[index] ? "UNLOCKED" : "LOCKED", achievementEarned[index] ? GOLD : MUTED, 1, 9);
    }
}

static void drawPhoneScreen(void) {
    int i, y;
    drawWoodTable(4, 33, 248, 156);
    drawPanel(12, 40, 232, 24, RED, C15(31,22,16));
    drawText(20, 48, "PHONE - BANK", WHITE, 2);
    drawText(15, 73, "ACTIVE LOANS", CYAN, 1);
    drawNumber(122, 73, loanCount, WHITE, 1);
    drawText(15, 89, "DEBT", CYAN, 1);
    moneyText(122, 89, debt, RED, 1);
    drawText(15, 109, "SELECT LOAN SIZE", GOLD, 1);
    for (i = 0; i < 3; i++) {
        y = 122 + i * 17;
        fillRect(14, y, 225, 14, phoneLoanSeverity == i ? C15(24,17,5) : C15(6,11,16));
        drawRect(14, y, 225, 14, phoneLoanSeverity == i ? GOLD : MUTED);
        drawText(20, y + 3, i == 0 ? "SMALL" : (i == 1 ? "MEDIUM" : "LARGE"), WHITE, 1);
        drawNumber(120, y + 3, (int)(loanData[0].lowValue * (i == 0 ? 100 : (i == 1 ? 200 : 300))), CYAN, 1);
    }
    drawText(15, 177, "A TAKE LOAN   X REPAY", GOLD, 1);
}

/* ========================================================================= */
/* Lower screen: wooden work table, ticket art and scratch surface             */
/* ========================================================================= */

static u16 ticketColour(int index) {
    switch (index) {
        case 0: return C15(17,15,10);              /* Day Job */
        case 1: return C15(28,19,3);               /* Two Win */
        case 2: return C15(17,23,26);              /* Mini Scratch */
        case 3: return C15(6,22,9);                /* Apple Tree */
        case 4: return C15(30,13,2);               /* Quick Cash */
        case 5: return C15(24,9,18);               /* Lucky Cat */
        case 6: case 11: case 16: case 21: return C15(19,4,8);
        case 7: return C15(22,19,12);              /* Sand Dollars */
        case 8: return C15(5,18,19);               /* Turtle */
        case 9: return C15(9,23,10);               /* Snake Eyes */
        case 10: return C15(3,5,13);               /* Bomb */
        case 12: return C15(13,13,15);             /* Bank */
        case 13: return C15(23,7,9);                /* Xmas */
        case 14: return C15(18,9,24);               /* Thrift */
        case 15: return C15(6,23,8);                /* Berry */
        case 17: return C15(22,7,20);               /* Trick or Treat */
        case 18: return C15(3,8,20);                /* Slot Machine */
        case 19: return C15(2,8,19);                /* Moon */
        case 20: return C15(11,16,25);              /* Booster */
        case 22: return C15(20,16,11);              /* Runestone */
        case 23: return C15(12,5,8);                /* Hand of Death */
        default: return C15(19,19,17);
    }
}

static void drawAppleTreeArt(int x, int y) {
    int i;
    drawCircle(x + 50, y + 19, 18, C15(4,16,6));
    drawCircle(x + 34, y + 24, 13, C15(5,20,7));
    drawCircle(x + 66, y + 24, 14, C15(4,18,5));
    fillRect(x + 47, y + 32, 8, 25, C15(15,8,4));
    for (i = 0; i < 4; i++) drawCircle(x + 27 + i * 18, y + 28 + (i & 1) * 8, 4, i == 3 ? GOLD : RED);
}

static void drawCardArt(int index, int x, int y, int w, int h) {
    int cx = x + w / 2;
    int cy = y + h / 2;
    int i;
    u16 colour = ticketColour(index);
    fillRect(x, y, w, h, colour);
    drawRect(x, y, w, h, WHITE);
    switch (index) {
        case 3: /* Apple Tree */
            drawAppleTreeArt(x + 7, y + 1);
            break;
        case 4: /* Quick Cash */
            fillRect(x + 10, y + 12, w - 20, 14, C15(28,26,20));
            drawRect(x + 10, y + 12, w - 20, 14, GOLD);
            drawText(x + 17, y + 16, "CASH", C15(18,10,4), 1);
            drawCircle(x + w - 23, y + 19, 7, YELLOW);
            drawText(x + w - 25, y + 16, "*", RED, 1);
            break;
        case 5: /* Lucky Cat */
            drawCircle(cx, cy + 5, 18, PAPER);
            drawLine(cx - 12, cy - 7, cx - 19, cy - 23, PAPER);
            drawLine(cx + 12, cy - 7, cx + 19, cy - 23, PAPER);
            drawCircle(cx - 7, cy + 2, 2, BLACK);
            drawCircle(cx + 7, cy + 2, 2, BLACK);
            drawLine(cx - 5, cy + 11, cx + 5, cy + 11, RED);
            break;
        case 7: /* Sand Dollars */
            fillRect(x + 2, y + 3, w - 4, h / 3, C15(14,21,30));
            fillRect(x + 2, y + h / 3 + 3, w - 4, h / 3, C15(25,19,10));
            drawLine(x + 4, y + h / 3, x + w - 4, y + h / 3, CYAN);
            for (i = 0; i < 3; i++) drawCircle(x + 20 + i * 30, y + h - 12, 5, i == 1 ? GOLD : SILVER);
            break;
        case 8: /* Turtle */
            drawCircle(cx, cy, 18, C15(9,17,7));
            drawCircle(cx, cy, 11, C15(15,22,9));
            drawCircle(cx, cy - 20, 7, C15(12,21,10));
            drawLine(cx - 14, cy - 10, cx - 25, cy - 19, GREEN);
            drawLine(cx + 14, cy - 10, cx + 25, cy - 19, GREEN);
            drawLine(cx - 14, cy + 10, cx - 25, cy + 19, GREEN);
            drawLine(cx + 14, cy + 10, cx + 25, cy + 19, GREEN);
            break;
        case 9: /* Snake Eyes dice */
            for (i = 0; i < 2; i++) {
                int dx = cx - 23 + i * 35;
                fillRect(dx - 13, cy - 13, 26, 26, PAPER);
                drawRect(dx - 13, cy - 13, 26, 26, C15(10,15,12));
                drawCircle(dx, cy, 3, RED);
                drawCircle(dx - 7, cy - 7, 2, BROWN);
                drawCircle(dx + 7, cy + 7, 2, BROWN);
            }
            break;
        case 10: /* Bomb */
            drawCircle(cx, cy + 4, 18, BLACK);
            drawLine(cx + 8, cy - 11, cx + 18, cy - 21, GOLD);
            drawLine(cx + 18, cy - 21, cx + 25, cy - 17, ORANGE);
            drawCircle(cx + 25, cy - 18, 3, YELLOW);
            break;
        case 12: /* Bank Break */
            drawCircle(cx, cy + 2, 25, SILVER);
            drawRing(cx, cy + 2, 21, C15(8,10,14));
            drawCircle(cx, cy + 2, 8, WOOD_DARK);
            for (i = 0; i < 4; i++) {
                drawLine(cx - 17 + (i & 1) * 34, cy - 17 + (i / 2) * 34,
                         cx + 17 - (i & 1) * 34, cy + 17 - (i / 2) * 34, GOLD);
            }
            break;
        case 13: /* Xmas */
            fillRect(x + 3, y + 3, w - 6, 9, WHITE);
            fillRect(x + 3, y + 12, w - 6, h - 15, RED);
            for (i = 0; i < 4; i++) drawLine(x + 7 + i * 30, y + 15, x + 7 + i * 30, y + h - 4, WHITE);
            drawLine(x + 4, y + 24, x + w - 4, y + 24, WHITE);
            drawLine(x + 4, y + 37, x + w - 4, y + 37, WHITE);
            break;
        case 14: /* Thrift Store */
            fillRect(cx - 8, y + 8, 16, h - 16, C15(26,26,23));
            drawLine(cx - 8, y + 14, cx - 20, y + 21, CYAN);
            drawLine(cx + 8, y + 14, cx + 20, y + 21, CYAN);
            drawText(cx - 9, y + h - 14, "T", GOLD, 2);
            break;
        case 15: /* Berry Picking */
            drawCircle(cx, cy, 23, C15(5,19,7));
            for (i = 0; i < 6; i++)
                drawCircle(x + 14 + (i % 3) * 25, y + 13 + (i / 3) * 18, 4, i & 1 ? RED : PINK);
            break;
        case 17: /* Trick or Treat */
            drawCircle(cx - 13, cy, 10, ORANGE);
            drawLine(cx - 23, cy - 4, cx - 23, cy - 17, GOLD);
            drawCircle(cx + 18, cy + 2, 8, PURPLE);
            drawLine(cx + 9, cy + 2, cx + 4, cy + 2, WHITE);
            break;
        case 18: /* Slot machine */
            for (i = 0; i < 3; i++) {
                fillRect(x + 7 + i * 29, y + 9, 24, h - 18, C15(4,6,14));
                drawRect(x + 7 + i * 29, y + 9, 24, h - 18, GOLD);
                drawText(x + 12 + i * 29, cy - 3, i == 0 ? "7" : (i == 1 ? "X" : "3"), YELLOW, 2);
            }
            break;
        case 19: /* To the Moon */
            drawCircle(cx + 10, cy - 5, 16, C15(26,27,29));
            drawCircle(cx + 16, cy - 11, 15, colour);
            drawLine(x + 9, y + h - 9, x + 25, y + h - 25, CYAN);
            drawLine(x + 25, y + h - 25, x + 39, y + h - 19, GREEN);
            drawLine(x + 39, y + h - 19, x + 53, y + 5, GOLD);
            break;
        case 20: /* Booster pack */
            fillRect(cx - 18, y + 5, 36, h - 10, C15(10,19,29));
            drawRect(cx - 18, y + 5, 36, h - 10, CYAN);
            drawLine(cx - 17, cy, cx + 17, cy, GOLD);
            drawText(cx - 8, cy - 4, "CARD", WHITE, 1);
            break;
        case 22: /* Runestone */
            drawLine(cx, y + 5, cx + 23, cy, C15(24,20,31));
            drawLine(cx + 23, cy, cx, y + h - 5, PURPLE);
            drawLine(cx, y + h - 5, cx - 23, cy, C15(24,20,31));
            drawLine(cx - 23, cy, cx, y + 5, PURPLE);
            drawText(cx - 5, cy - 4, "R", GOLD, 1);
            break;
        case 23: /* Hand of Death */
            drawRect(cx - 23, cy - 18, 28, 39, SILVER);
            drawRect(cx - 2, cy - 11, 28, 39, PAPER);
            drawText(cx - 17, cy - 11, "A", RED, 2);
            drawText(cx + 4, cy - 4, "K", BLACK, 2);
            break;
        default:
            drawText(cx - 20, cy - 5, ticketData[index].id, WHITE, 1);
            break;
    }
}

static void drawSymbol(int symbolIndex, int cx, int cy, int size) {
    const char *id;
    int r = size / 2;
    if (symbolIndex < 0 || symbolIndex >= SYMBOL_COUNT) return;
    id = symbolData[symbolIndex].id;

    if (symbolData[symbolIndex].type == -1) {
        drawCircle(cx, cy, r, C15(27,7,7));
        drawLine(cx - r + 2, cy - r + 2, cx + r - 2, cy + r - 2, WHITE);
        drawLine(cx + r - 2, cy - r + 2, cx - r + 2, cy + r - 2, WHITE);
    } else if (symbolData[symbolIndex].type == 3) {
        drawCircle(cx, cy, r, CYAN);
        drawCircle(cx, cy, r / 2, WHITE);
    } else if (symbolData[symbolIndex].type == 2) {
        drawCircle(cx, cy, r, GOLD);
        drawText(cx - 3, cy - 3, "J", BROWN, 1);
    } else if (symbolData[symbolIndex].type == 4) {
        drawCircle(cx, cy, r, PURPLE);
        drawText(cx - 5, cy - 3, "X", YELLOW, 1);
    } else if (symbolData[symbolIndex].type == 1) {
        drawCircle(cx, cy, r, GREEN);
        drawCircle(cx, cy, r / 2, C15(17,26,10));
    } else {
        drawCircle(cx, cy, r, MUTED);
        drawText(cx - 3, cy - 3, "?", WHITE, 1);
    }

    if (size >= 19) {
        char abbreviation[3] = {0,0,0};
        int i = 0;
        while (id[i] && id[i] != '_' && i < 2) {
            abbreviation[i] = id[i];
            i++;
        }
        drawText(cx - 5, cy + r + 1, abbreviation, WHITE, 1);
    }
}

static void slotRect(int index, int *x, int *y, int *w, int *h) {
    int cols, rows, col, row;
    int gx, gy, gw, gh;
    if (slotCount > 12) { cols = 6; rows = 4; }
    else if (slotCount == 6) { cols = 3; rows = 2; }
    else { cols = 3; rows = 3; }

    gx = LOWER_CARD_X + 9;
    gy = LOWER_CARD_Y + 65;
    gw = LOWER_CARD_W - 18;
    gh = LOWER_CARD_H - 92;
    col = index % cols;
    row = index / cols;
    *w = gw / cols - 2;
    *h = gh / rows - 2;
    *x = gx + col * (gw / cols) + 1;
    *y = gy + row * (gh / rows) + 1;
}

static int slotAt(int x, int y) {
    int i, sx, sy, sw, sh;
    for (i = 0; i < slotCount; i++) {
        slotRect(i, &sx, &sy, &sw, &sh);
        if (x >= sx && x < sx + sw && y >= sy && y < sy + sh) return i;
    }
    return -1;
}

static void drawScratchSlot(int index) {
    int x, y, w, h, i;
    slotRect(index, &x, &y, &w, &h);
    if (slots[index].blocked) {
        fillRect(x, y, w, h, C15(7,7,9));
        drawRect(x, y, w, h, C15(24,18,12));
        drawLine(x + 3, y + 3, x + w - 4, y + h - 4, RED);
        drawLine(x + w - 4, y + 3, x + 3, y + h - 4, RED);
        return;
    }
    if (slots[index].revealed) {
        fillRect(x, y, w, h, C15(22,23,24));
        drawRect(x, y, w, h, WHITE);
        if (activeChallenge == 0 && cardActive)
            drawText(x + w / 2 - 3, y + h / 2 - 3, "?", WHITE, 1);
        else
            drawSymbol(slots[index].symbolIndex, x + w / 2, y + h / 2 - 2, w < 30 ? 11 : 17);
        return;
    }

    fillRect(x, y, w, h, COATING);
    drawRect(x, y, w, h, SILVER);
    for (i = 0; i < (w * h) / 14; i++) {
        int px = x + 2 + randomRange(w > 4 ? w - 4 : 1);
        int py = y + 2 + randomRange(h > 4 ? h - 4 : 1);
        pixel(px, py, i & 1 ? WHITE : C15(16,18,20));
    }
    if (slots[index].scratch > 0) {
        int left = slots[index].scratch;
        while (left-- > 0) {
            int sx = x + 2 + randomRange(w > 5 ? w - 5 : 1);
            int sy = y + 2 + randomRange(h > 5 ? h - 5 : 1);
            drawLine(sx, sy, sx + 4, sy + 2, C15(13,14,15));
        }
    }
    drawText(x + w / 2 - 2, y + h / 2 - 3, "?", BG, 1);
}

static void drawLowerOddsRail(void) {
    const TicketDef *ticket = &ticketData[selectedTicket];
    drawPanel(2, 31, 39, 131, C15(4,10,15), C15(15,27,31));
    drawText(7, 37, "ODDS", CYAN, 1);
    drawText(7, 52, "LUCK", MUTED, 1);
    drawNumber(8, 63, ticketLuckIndex(), GOLD, 1);
    drawText(7, 78, "LEVEL", MUTED, 1);
    drawNumber(8, 89, ticketLevel[selectedTicket], WHITE, 1);
    drawText(7, 104, "OPEN", MUTED, 1);
    drawNumber(8, 115, revealedCount, GOLD, 1);
    drawText(7, 130, "BLK", MUTED, 1);
    drawNumber(27, 130, blockedCount, WHITE, 1);
    if (ticket->hardness < 99999 && scratchPower() < ticket->hardness)
        drawText(5, 148, "TOO HARD", RED, 1);
    else
        drawText(5, 148, "READY", GREEN, 1);
}

static void drawLowerTicketScreen(void) {
    int i;
    u16 cardColour = ticketColour(selectedTicket);
    drawTarget = bottomFB;
    fillRect(0, 0, SCREEN_W, SCREEN_H, C15(5,8,13));
    drawWoodTable(0, 17, SCREEN_W, 145);
    fillRect(0, 0, SCREEN_W, 25, BLUE);
    fillRect(0, 24, SCREEN_W, 2, CYAN);
    drawText(7, 7, "SCRITCHY SCRATCHY", WHITE, 2);
    drawText(180, 9, cardActive ? "SCRATCH" : "TICKET", GOLD, 1);

    if (!cardActive && !cardFinished) {
        drawPanel(45, 47, 166, 88, C15(8,10,16), GOLD);
        drawCircle(128, 71, 13, RED);
        drawCircle(128, 71, 7, C15(20,8,4));
        drawText(76, 94, "CHOOSE A TICKET", GOLD, 1);
        drawText(70, 110, "FROM THE STORE", WHITE, 1);
    } else {
        drawPanel(LOWER_CARD_X, LOWER_CARD_Y, LOWER_CARD_W, LOWER_CARD_H, cardColour, WHITE);
        fillRect(LOWER_CARD_X + 2, LOWER_CARD_Y + 2, LOWER_CARD_W - 4, 21, C15(5,7,12));
        drawTextLimit(LOWER_CARD_X + 7, LOWER_CARD_Y + 8,
                      ticketData[selectedTicket].id, GOLD, 1, 23);
        drawCardArt(selectedTicket, LOWER_CARD_X + 4, LOWER_CARD_Y + 27,
                    LOWER_CARD_W - 8, 34);

        for (i = 0; i < slotCount; i++) drawScratchSlot(i);

        drawRect(LOWER_CARD_X + 5, LOWER_CARD_Y + LOWER_CARD_H - 18,
                 LOWER_CARD_W - 10, 14, WHITE);
        if (cardActive) {
            drawText(LOWER_CARD_X + 10, LOWER_CARD_Y + LOWER_CARD_H - 13,
                     "SCRATCH ALL SYMBOLS", WHITE, 1);
            drawText(LOWER_CARD_X + 122, LOWER_CARD_Y + LOWER_CARD_H - 13,
                     "A CASH", GOLD, 1);
        } else if (lastResult == 1) {
            drawText(LOWER_CARD_X + 12, LOWER_CARD_Y + LOWER_CARD_H - 13, "WIN", GOLD, 1);
            moneyText(LOWER_CARD_X + 45, LOWER_CARD_Y + LOWER_CARD_H - 13, lastPayout, WHITE, 1);
            drawText(LOWER_CARD_X + 124, LOWER_CARD_Y + LOWER_CARD_H - 13, "A NEXT", CYAN, 1);
        } else if (lastResult == 3) {
            drawText(LOWER_CARD_X + 12, LOWER_CARD_Y + LOWER_CARD_H - 13, "RUN ENDED", RED, 1);
            drawText(LOWER_CARD_X + 124, LOWER_CARD_Y + LOWER_CARD_H - 13, "R PRESTIGE", GOLD, 1);
        } else {
            drawText(LOWER_CARD_X + 12, LOWER_CARD_Y + LOWER_CARD_H - 13, "NO WIN", WHITE, 1);
            drawText(LOWER_CARD_X + 124, LOWER_CARD_Y + LOWER_CARD_H - 13, "A NEXT", CYAN, 1);
        }
    }

    drawLowerOddsRail();

    /* The original desk has small movable gadgets around the ticket. */
    drawPanel(214, 32, 39, 131, C15(4,10,15), C15(13,24,29));
    drawText(218, 38, "TOOLS", CYAN, 1);
    drawCircle(232, 62, 11, stickyMatOn ? GREEN : MUTED);
    drawText(226, 59, "M", WHITE, 1);
    drawCircle(232, 91, 11, botOn ? CYAN : MUTED);
    drawText(226, 88, "B", WHITE, 1);
    drawCircle(232, 120, 11, mundoOn ? GOLD : MUTED);
    drawText(226, 117, "M", WHITE, 1);
    drawText(217, 144, "L TOOL", WHITE, 1);

    /* Bottom tool shelf, touch-sensitive. */
    fillRect(0, TOOLBAR_Y, SCREEN_W, 26, C15(2,5,9));
    drawPanel(2, TOOLBAR_Y + 2, 48, 21, TEAL, CYAN);
    drawText(7, TOOLBAR_Y + 9, "WASH", WHITE, 1);
    drawPanel(53, TOOLBAR_Y + 2, 48, 21, stickyMatOn ? GREEN : TEAL, CYAN);
    drawText(57, TOOLBAR_Y + 9, "MAT", WHITE, 1);
    drawPanel(104, TOOLBAR_Y + 2, 48, 21, RED, C15(29,14,10));
    drawText(108, TOOLBAR_Y + 9, "TRASH", WHITE, 1);
    drawPanel(155, TOOLBAR_Y + 2, 48, 21, C15(21,7,7), RED);
    drawText(160, TOOLBAR_Y + 9, "PHONE", WHITE, 1);
    drawPanel(206, TOOLBAR_Y + 2, 48, 21, PURPLE, CYAN);
    drawText(211, TOOLBAR_Y + 9, "MACHINE", WHITE, 1);

    if (messageFrames > 0) {
        fillRect(46, 2, 166, 18, C15(3,10,16));
        drawRect(46, 2, 166, 18, CYAN);
        drawTextLimit(51, 8, gameMessage, WHITE, 1, 26);
    }
}

static void drawDishwashingScreen(void) {
    int i;
    drawTarget = bottomFB;
    fillRect(0, 0, SCREEN_W, SCREEN_H, C15(5,8,13));
    drawWoodTable(0, 20, SCREEN_W, 142);
    fillRect(0, 0, SCREEN_W, 25, BLUE);
    fillRect(0, 24, SCREEN_W, 2, CYAN);
    drawText(34, 7, "DISHWASHING", WHITE, 2);
    drawPanel(19, 33, 218, 126, C15(7,12,17), CYAN);
    drawText(68, 40, "RUB THE DIRTY PLATE", GOLD, 1);
    drawCircle(128, 101, 48, SILVER);
    drawCircle(128, 101, 42, PAPER);
    drawRing(128, 101, 34, C15(20,20,21));
    if (dishBroken) {
        drawLine(95, 72, 162, 132, RED);
        drawLine(162, 72, 95, 132, RED);
        drawText(103, 145, "PLATE BROKEN", RED, 1);
    } else {
        for (i = 0; i < dishDirt; i++) {
            int px = 128 + ((i * 19) % 55) - 27;
            int py = 101 + ((i * 13) % 49) - 24;
            drawCircle(px, py, 2 + (i & 1), DIRT);
        }
        drawProgressBar(31, 143, 194, 8, dishProgress, 100.0, GREEN);
    }
    if (dishRewardFlash > 0) drawText(83, 153, "CLEAN PLATE + CASH", GOLD, 1);
    else drawText(75, 153, "KEEP SCRUBBING", WHITE, 1);

    fillRect(0, TOOLBAR_Y, SCREEN_W, 26, C15(2,5,9));
    drawPanel(3, TOOLBAR_Y + 2, 82, 21, TEAL, CYAN);
    drawText(19, TOOLBAR_Y + 9, "WASH PLATE", WHITE, 1);
    drawPanel(91, TOOLBAR_Y + 2, 77, 21, RED, C15(28,10,10));
    drawText(111, TOOLBAR_Y + 9, "B BACK", WHITE, 1);
    drawPanel(174, TOOLBAR_Y + 2, 78, 21, BLUE, CYAN);
    drawText(192, TOOLBAR_Y + 9, "A NEXT", WHITE, 1);
}

static void drawMachineScreen(void) {
    drawTarget = bottomFB;
    fillRect(0, 0, SCREEN_W, SCREEN_H, C15(5,8,13));
    drawWoodTable(0, 20, SCREEN_W, 142);
    fillRect(0, 0, SCREEN_W, 25, BLUE);
    fillRect(0, 24, SCREEN_W, 2, CYAN);
    drawText(56, 7, "THE MACHINE", WHITE, 2);
    drawPanel(34, 35, 188, 118, C15(5,9,17), GOLD);
    drawCircle(128, 79, 33, SILVER);
    drawCircle(128, 79, 26, C15(5,9,13));
    drawRing(128, 79, 21, CYAN);
    drawText(118, 75, "M", GOLD, 2);
    drawText(51, 119, "TIER", CYAN, 1);
    drawNumber(84, 119, machineTier, WHITE, 1);
    drawText(123, 119, "FEED", CYAN, 1);
    drawNumber(154, 119, machineFeedCount, GOLD, 1);
    if (machineTier < 25) {
        drawProgressBar(47, 138, 162, 8, machineFeedCount,
                        (double)machineTierData[machineTier].paymentCount, GREEN);
    }
    fillRect(0, TOOLBAR_Y, SCREEN_W, 26, C15(2,5,9));
    drawPanel(4, TOOLBAR_Y + 2, 118, 21, PURPLE, CYAN);
    drawText(23, TOOLBAR_Y + 9, "A FEED TICKET", WHITE, 1);
    drawPanel(132, TOOLBAR_Y + 2, 120, 21, RED, C15(28,10,10));
    drawText(159, TOOLBAR_Y + 9, "B BACK", WHITE, 1);
}

static void drawPhoneBottom(void) {
    drawTarget = bottomFB;
    fillRect(0, 0, SCREEN_W, SCREEN_H, C15(5,8,13));
    drawWoodTable(0, 20, SCREEN_W, 142);
    fillRect(0, 0, SCREEN_W, 25, BLUE);
    fillRect(0, 24, SCREEN_W, 2, CYAN);
    drawText(79, 7, "BANK PHONE", WHITE, 2);
    drawPanel(15, 35, 226, 119, C15(7,12,18), CYAN);
    drawText(25, 44, "ACTIVE DEBT", CYAN, 1);
    moneyText(145, 44, debt, RED, 1);
    drawText(25, 60, "LOANS SIGNED", CYAN, 1);
    drawNumber(145, 60, loansSigned, WHITE, 1);
    drawText(25, 78, "CHOOSE SIZE", GOLD, 1);
    drawText(25, 98, phoneLoanSeverity == 0 ? "> SMALL" : "  SMALL", WHITE, 1);
    drawText(25, 113, phoneLoanSeverity == 1 ? "> MEDIUM" : "  MEDIUM", WHITE, 1);
    drawText(25, 128, phoneLoanSeverity == 2 ? "> LARGE" : "  LARGE", WHITE, 1);
    drawText(145, 98, "LEFT/RIGHT", MUTED, 1);
    drawText(145, 113, "A TAKE LOAN", GOLD, 1);
    drawText(145, 128, "X REPAY", GREEN, 1);
    fillRect(0, TOOLBAR_Y, SCREEN_W, 26, C15(2,5,9));
    drawPanel(6, TOOLBAR_Y + 2, 116, 21, RED, CYAN);
    drawText(29, TOOLBAR_Y + 9, "A TAKE LOAN", WHITE, 1);
    drawPanel(134, TOOLBAR_Y + 2, 116, 21, TEAL, CYAN);
    drawText(162, TOOLBAR_Y + 9, "X REPAY", WHITE, 1);
}

/* ========================================================================= */
/* Dual-screen rendering                                                       */
/* ========================================================================= */

static void drawUpperStoreScreen(void) {
    drawTarget = topFB;
    fillRect(0, 0, SCREEN_W, SCREEN_H, C15(3,6,12));
    drawHeaderBar(upperTab == 0 ? "STORE" : "UPGRADES");
    drawLeftTicketList();
    drawRightSidebar();

    if (upperTab == 0) {
        if (storePage == 0) drawStoreDetails();
        else if (storePage == 1) {
            int i, y;
            drawWoodTable(87, 32, 121, 156);
            drawText(94, 39, "LUCKY BAGS", GOLD, 1);
            for (i = 0; i < 5; i++) {
                y = 56 + i * 20;
                fillRect(92, y, 108, 17, i == selectedBag ? C15(23,16,4) : C15(7,10,15));
                drawRect(92, y, 108, 17, i == selectedBag ? GOLD : MUTED);
                drawTextLimit(97, y + 5, bagData[i].id, WHITE, 1, 12);
                moneyText(161, y + 5, bagData[i].price, YELLOW, 1);
            }
            drawText(95, 165, "A OPEN BAG", GOLD, 1);
        } else {
            int i, y;
            drawWoodTable(87, 32, 121, 156);
            drawText(94, 39, "SHUFFLE TIERS", GOLD, 1);
            for (i = 0; i < 5; i++) {
                y = 56 + i * 20;
                fillRect(92, y, 108, 17, i == selectedShuffle ? C15(5,19,25) : C15(7,10,15));
                drawRect(92, y, 108, 17, i == selectedShuffle ? CYAN : MUTED);
                drawText(97, y + 5, shuffleData[i].id, WHITE, 1);
                moneyText(161, y + 5, shuffleData[i].price, GOLD, 1);
            }
            drawText(95, 165, "A SHUFFLE", GOLD, 1);
        }
    } else {
        drawUpgradeList();
    }

    fillRect(4, 4, 76, 14, C15(5,9,16));
    moneyText(7, 7, cash, GOLD, 1);
    fillRect(83, 4, 58, 14, C15(5,9,16));
    moneyText(87, 7, lifetimeEarned, WHITE, 1);
    fillRect(209, 4, 44, 14, C15(5,9,16));
    drawText(214, 7, "JP", CYAN, 1);
    drawNumber(230, 7, jackPoints, GOLD, 1);
}

static void drawUpperStatsOrProgress(void) {
    drawTarget = topFB;
    fillRect(0, 0, SCREEN_W, SCREEN_H, C15(3,6,12));
    drawHeaderBar(upperPage == 1 ? "STATISTICS" :
                  upperPage == 2 ? "CHALLENGES" :
                  upperPage == 3 ? "ACHIEVEMENTS" : "PHONE");
    if (upperPage == 1) drawStatsScreen();
    else if (upperPage == 2) drawChallengesScreen();
    else if (upperPage == 3) drawAchievementsScreen();
    else drawPhoneScreen();
}

static void render(void) {
    if (lowerMode == 1) drawDishwashingScreen();
    else if (lowerMode == 2) drawMachineScreen();
    else if (lowerMode == 3) drawPhoneBottom();
    else drawLowerTicketScreen();

    if (upperPage == 0) drawUpperStoreScreen();
    else drawUpperStatsOrProgress();

    if (prestigePopup) {
        drawTarget = topFB;
        fillRect(19, 48, 218, 94, C15(3,6,12));
        drawRect(19, 48, 218, 94, GOLD);
        drawText(40, 59, "PRESTIGE", GOLD, 2);
        drawText(38, 83, "RESET RUN AND GAIN JP", WHITE, 1);
        drawText(39, 105, "A CONFIRM  B CANCEL", CYAN, 1);
    }
    if (runOver) {
        drawTarget = bottomFB;
        fillRect(52, 58, 152, 63, C15(5,4,8));
        drawRect(52, 58, 152, 63, RED);
        drawText(86, 70, "RUN OVER", RED, 2);
        drawText(65, 95, "PRESS R TO PRESTIGE", WHITE, 1);
    }
    if (saveNotice > 0) {
        drawTarget = topFB;
        fillRect(195, 27, 58, 14, GREEN);
        drawText(202, 31, "SAVED", WHITE, 1);
    }

    copyFB(VRAM_A, bottomFB);
    copyFB(topVRAM, topFB);
}

/* ========================================================================= */
/* Touch and controller input                                                 */
/* ========================================================================= */

static void openDishwashing(void) {
    lowerMode = 1;
    if (dishDirt <= 0) startNewPlate();
}

static void toggleStickyMat(void) {
    if (!hasUpgrade("Sticky Mat") && !hasPerk("Tool Belt")) {
        setMessage("STICKY MAT LOCKED");
        return;
    }
    stickyMatOn = !stickyMatOn;
    setMessage(stickyMatOn ? "STICKY MAT ON" : "STICKY MAT OFF");
}

static void handleToolbarTouch(int x, int y) {
    if (y < TOOLBAR_Y || y > 191) return;
    if (x < 52) openDishwashing();
    else if (x < 103) toggleStickyMat();
    else if (x < 154) trashTicket();
    else if (x < 205) openPhone();
    else {
        if (lowerMode == 2) lowerMode = 0;
        else lowerMode = 2;
    }
}

static void handleBottomTouch(int x, int y) {
    if (lowerMode == 1) {
        if (y >= 43 && y <= 160) scrubPlate(x, y);
        else if (y >= TOOLBAR_Y && x > 85) lowerMode = 0;
        return;
    }
    if (lowerMode == 2) {
        if (y >= TOOLBAR_Y && x < 125) feedMachine();
        else if (y >= TOOLBAR_Y) lowerMode = 0;
        return;
    }
    if (lowerMode == 3) {
        if (y >= TOOLBAR_Y && x < 125) takeLoan(phoneLoanSeverity);
        else if (y >= TOOLBAR_Y) repayLoans();
        return;
    }
    if (y >= TOOLBAR_Y) {
        handleToolbarTouch(x, y);
        return;
    }
    if (cardActive) {
        int slot = slotAt(x, y);
        if (slot >= 0) {
            if (ticketData[selectedTicket].hardness >= 99999 &&
                strcmp(ticketData[selectedTicket].id, "Runestone") == 0)
                cardWasMagicScratched = 1;
            revealSlot(slot, 1);
        } else if (x >= 45 && x <= 211 && y >= 140 && y <= 162) {
            cashOutTicket();
        }
    } else if (cardFinished && y >= 140 && y <= 162) {
        clearTicketState();
    }
}

static void updateAutomaticGadgets(void) {
    int i, speed, strength, capacity, interval;
    if (cardActive) {
        speed = findUpgrade("Scratch Bot Speed");
        strength = findUpgrade("Scratch Bot Strength");
        capacity = findUpgrade("Scratch Bot Capacity");
        if (botOn && hasUpgrade("Scratch Bot") && !runOver) {
            interval = 20;
            if (speed >= 0) interval -= upgradeLevel[speed] / 2;
            if (fanOn && hasUpgrade("Fan")) interval -= 2;
            if (interval < 3) interval = 3;
            botFrames++;
            if (botFrames >= interval) {
                int done = 0, amount = 1;
                botFrames = 0;
                if (strength >= 0) amount += upgradeLevel[strength] / 3;
                if (capacity >= 0 && upgradeLevel[capacity] > 0)
                    amount += upgradeLevel[capacity] / 4;
                for (i = 0; i < slotCount && !done; i++) {
                    int q = (botSlotCursor + i) % slotCount;
                    if (!slots[q].blocked && !slots[q].revealed) {
                        while (amount-- > 0 && !slots[q].revealed)
                            revealSlot(q, 0);
                        botSlotCursor = (q + 1) % slotCount;
                        done = 1;
                    }
                }
            }
        }
        if (spellBookOn && hasUpgrade("Spell Book") && isMagicOnlyTicket(selectedTicket)) {
            spellFrames++;
            if (spellFrames >= 10 - clampInt(upgradeLevel[findUpgrade("Spell Charge Speed")], 0, 9)) {
                spellFrames = 0;
                for (i = 0; i < slotCount; i++) {
                    if (!slots[i].blocked && !slots[i].revealed) {
                        revealSlot(i, 0);
                        cardWasMagicScratched = 1;
                        break;
                    }
                }
            }
        }
    } else {
        botFrames = 0;
        spellFrames = 0;
    }

    if (subscriptionOn && hasUpgrade("Subscription Bot") && !cardActive && (!cardFinished || activeChallenge == 6) && !runOver) {
        int buying = findUpgrade("Buying Speed");
        int delay = 180;
        if (buying >= 0) delay -= upgradeLevel[buying] * 5;
        if (delay < 30) delay = 30;
        autoBuyFrames++;
        if (autoBuyFrames >= delay) {
            autoBuyFrames = 0;
            if (cash >= ticketData[selectedTicket].price)
                newTicket(selectedTicket, activeChallenge == 6 ? 2 : 0);
        }
    }

    if (eggTimerOn && hasUpgrade("Egg Timer")) {
        int capacityTimer = findUpgrade("Timer Capacity");
        int chargeTimer = findUpgrade("Timer Charge");
        int cap = 180 + (capacityTimer >= 0 ? upgradeLevel[capacityTimer] * 30 : 0);
        int charge = 1 + (chargeTimer >= 0 ? upgradeLevel[chargeTimer] : 0);
        eggTimerCharge += charge;
        if (eggTimerCharge >= cap) {
            eggTimerCharge = 0;
            timerBoostFrames = 600;
            setMessage("EGG TIMER BOOST");
        }
    }
    if (timerBoostFrames > 0) timerBoostFrames--;

    if (fanOn && hasUpgrade("Fan") && fanCharge < 1000) {
        fanFrames++;
        if (fanFrames >= 10) {
            fanFrames = 0;
            fanCharge++;
        }
    }

    if (mundoOn && hasUpgrade("Mundo") && cardFinished && lastResult == 2) {
        mundoFrames++;
        if (mundoFrames > 30) {
            mundoFrames = 0;
            clearTicketState();
            setMessage("MUNDO TRASHED THE BAD TICKET");
        }
    }
}

static void updateIdleSystems(void) {
    int tier;
    if (machineTier > 0) {
        tier = clampInt(machineTier, 0, 25);
        if ((frameCounter % 60) == 0) {
            double income = 1.0 + machineTierData[tier].bonusIncome;
            addEarnings(income);
        }
    }
    if (activeChallenge == 8 && furnaceFuel > 0 && (frameCounter % 90) == 0) {
        furnaceFuel--;
        if (furnaceFuel <= 0) endRun();
    }
    if (comboTimer > 0) comboTimer--;
    else comboCount = 0;
    if (printerInk > 0 && activeChallenge == 4 && (frameCounter % 600) == 0) {
        printerInk--;
        if (printerInk <= 0) endRun();
    }
}

static void buySelected(void) {
    if (prestigePopup) { runPrestige(); return; }
    if (runOver) return;
    if (upperPage != 0) {
        if (upperPage == 2) {
            if (activeChallenge >= 0) activeChallenge = -1;
            else startChallenge(selectedChallenge);
        }
        return;
    }
    if (upperTab == 0) {
        if (storePage == 0) {
            if (!cardActive) newTicket(selectedTicket, 0);
            else cashOutTicket();
        } else if (storePage == 1) {
            buyLuckyBag(selectedBag);
        } else {
            buyShuffle(selectedShuffle);
        }
    } else {
        if (upgradePage == 2) buyPerk(selectedPerk);
        else buyUpgrade(selectedUpgrade);
    }
}

static void handleController(void) {
    u32 down = keysDown();
    u32 held = keysHeld();

    if (down & KEY_START) saveGame();

    if (down & KEY_Y) {
        upperTab ^= 1;
        upperPage = 0;
        prestigePopup = 0;
    }

    if (down & KEY_SELECT) {
        upperPage = (upperPage + 1) % 5;
        phoneOpen = (upperPage == 4);
    }

    if (down & KEY_R) {
        if (prestigePopup) prestigePopup = 0;
        else if (!cardActive) prestigePopup = 1;
    }

    if (prestigePopup) {
        if (down & KEY_A) runPrestige();
        if (down & KEY_B) prestigePopup = 0;
        return;
    }

    if (down & KEY_B) {
        if (lowerMode != 0) {
            lowerMode = 0;
            phoneOpen = 0;
        } else if (cardActive) {
            cashOutTicket();
        } else if (cardFinished) {
            clearTicketState();
        } else if (upperPage != 0) {
            upperPage = 0;
        }
    }

    if (down & KEY_L) {
        if (lowerMode == 1) lowerMode = 0;
        else openDishwashing();
    }

    if (upperPage == 0) {
        if (down & KEY_UP) {
            if (upperTab == 0 && storePage == 0) selectStoreTicket(-1);
            else if (upperTab == 0 && storePage == 1) selectedBag = clampInt(selectedBag - 1, 0, 4);
            else if (upperTab == 0 && storePage == 2) selectedShuffle = clampInt(selectedShuffle - 1, 0, 4);
            else selectUpgrade(-1);
        }
        if (down & KEY_DOWN) {
            if (upperTab == 0 && storePage == 0) selectStoreTicket(1);
            else if (upperTab == 0 && storePage == 1) selectedBag = clampInt(selectedBag + 1, 0, 4);
            else if (upperTab == 0 && storePage == 2) selectedShuffle = clampInt(selectedShuffle + 1, 0, 4);
            else selectUpgrade(1);
        }
        if (upperTab == 0 && (down & KEY_X)) storePage = (storePage + 1) % 3;
        if (upperTab == 1 && (down & KEY_LEFT)) {
            upgradePage = (upgradePage + 2) % 3;
            upgradeScroll = perkScroll = 0;
            selectedPerk = 0;
            selectedUpgrade = upgradeOrdinalToIndex(upgradePage == 0 ? 0 : 1, 0);
        }
        if (upperTab == 1 && (down & KEY_RIGHT)) {
            upgradePage = (upgradePage + 1) % 3;
            upgradeScroll = perkScroll = 0;
            selectedPerk = 0;
            selectedUpgrade = upgradeOrdinalToIndex(upgradePage == 0 ? 0 : 1, 0);
        }
        if (down & KEY_A) buySelected();
    } else if (upperPage == 2) {
        if (down & KEY_UP) selectedChallenge = clampInt(selectedChallenge - 1, 0, CHALLENGE_COUNT - 1);
        if (down & KEY_DOWN) selectedChallenge = clampInt(selectedChallenge + 1, 0, CHALLENGE_COUNT - 1);
        if (down & KEY_A) {
            if (activeChallenge >= 0) activeChallenge = -1;
            else startChallenge(selectedChallenge);
        }
    } else if (upperPage == 3) {
        if (down & KEY_UP) achievementScroll = clampInt(achievementScroll - 1, 0, ACHIEVEMENT_COUNT - 8);
        if (down & KEY_DOWN) achievementScroll = clampInt(achievementScroll + 1, 0, ACHIEVEMENT_COUNT - 8);
    } else if (upperPage == 4) {
        if (down & KEY_LEFT) phoneLoanSeverity = clampInt(phoneLoanSeverity - 1, 0, 2);
        if (down & KEY_RIGHT) phoneLoanSeverity = clampInt(phoneLoanSeverity + 1, 0, 2);
        if (down & KEY_A) takeLoan(phoneLoanSeverity);
        if (down & KEY_X) repayLoans();
    }

    if (lowerMode == 2 && (down & KEY_A)) feedMachine();
    if (lowerMode == 1 && (down & KEY_A)) startNewPlate();
    if (lowerMode == 3) {
        if (down & KEY_LEFT) phoneLoanSeverity = clampInt(phoneLoanSeverity - 1, 0, 2);
        if (down & KEY_RIGHT) phoneLoanSeverity = clampInt(phoneLoanSeverity + 1, 0, 2);
        if (down & KEY_A) takeLoan(phoneLoanSeverity);
        if (down & KEY_X) repayLoans();
    }

    if ((held & KEY_TOUCH) == 0) {
        touchDelay = 0;
        lastTouchSlot = -1;
    }
}

static void handleTouchInput(touchPosition *touch) {
    u32 held = keysHeld();
    if (!(held & KEY_TOUCH)) return;
    if (touchDelay > 0) { touchDelay--; return; }

    handleBottomTouch(touch->px, touch->py);
    touchDelay = 2;
}

static void initialNewGame(void) {
    int i;
    memset(ticketLevel, 0, sizeof(ticketLevel));
    memset(ticketXP, 0, sizeof(ticketXP));
    memset(upgradeLevel, 0, sizeof(upgradeLevel));
    memset(perkLevel, 0, sizeof(perkLevel));
    memset(challengeProgress, 0, sizeof(challengeProgress));
    memset(challengeCompleted, 0, sizeof(challengeCompleted));
    memset(achievementEarned, 0, sizeof(achievementEarned));
    cash = 5.0;
    lifetimeEarned = 0.0;
    totalWon = totalSpent = bestWin = debt = 0.0;
    resetMultiplier = 1.0;
    ticketPlayed = 0;
    selectedTicket = findTicket("Day Job");
    if (selectedTicket < 0) selectedTicket = 0;
    selectedUpgrade = 0;
    selectedPerk = 0;
    selectedChallenge = 0;
    selectedBag = selectedShuffle = 0;
    storePage = upgradePage = upperPage = upperTab = lowerMode = 0;
    jackpotCount = superJackpotCount = prestigeCount = jackPoints = 0;
    lifetimeJackpots = lifetimeSuperJackpots = 0;
    machineTier = machineFeedCount = souls = 0;
    fanCharge = eggTimerCharge = printerInk = printerInkRefills = 0;
    furnaceFuel = 60;
    loanCount = loansSigned = 0;
    dishProgress = dishDirt = dishBroken = dishPlatesCleaned = 0;
    stickyMatOn = botOn = fanOn = spellBookOn = trashCanOn = 0;
    mundoOn = subscriptionOn = dishwasherOn = eggTimerOn = 0;
    activeChallenge = -1;
    challengeTicketsBought = 0;
    challengeMaxTickets = 0;
    runOver = prestigePopup = phoneOpen = 0;
    clearTicketState();
    for (i = 0; i < TICKET_COUNT; i++) ticketOrder[i] = i;
    sortTicketOrder();
    startNewPlate();
    if (hasPerk("Allowance")) cash = 100.0;
    if (hasPerk("Starter Kit")) botOn = 1;
    if (hasPerk("Air Condition")) fanOn = 1;
    if (hasPerk("Pet Lover")) mundoOn = 1;
    if (hasPerk("Magic")) spellBookOn = 1;
    if (hasPerk("Fully Automated")) subscriptionOn = 1;
}

int main(void) {
    touchPosition touch;
    int i;

    /* Start from a valid fresh state, then let a valid SD save replace it. */
    initialNewGame();
    /* Initialise optional DLDI storage; lack of a driver never blocks play. */
    initStorage();
    sortTicketOrder();
    if (selectedTicket < 0 || selectedTicket >= TICKET_COUNT)
        initialNewGame();

    /* Keep the exact dual-screen arrangement already verified by the user. */
    videoSetMode(MODE_FB0);
    vramSetBankA(VRAM_A_LCD);
    videoSetModeSub(MODE_5_2D);
    vramSetBankC(VRAM_C_SUB_BG);
    {
        int bg = bgInitSub(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
        topVRAM = bgGetGfxPtr(bg);
        for (i = 0; i < 256 * 256; i++) topVRAM[i] = BG;
    }
    bgUpdate();
    lcdMainOnBottom();

    randomState ^= (uint32_t)timerElapsed(0) ^ (uint32_t)REG_VCOUNT;
    if (!randomState) randomState = 0x8127A5C3u;

    if (!fatReady)
        setMessage("NO SD SAVE - PLAYING TEMPORARILY");

    render();

    while (1) {
        scanKeys();
        touchRead(&touch);
        handleController();
        handleTouchInput(&touch);
        updateAutomaticGadgets();
        updateIdleSystems();

        if (dishRewardFlash > 0) dishRewardFlash--;
        if (saveNotice > 0) saveNotice--;
        if (messageFrames > 0) messageFrames--;
        if (cardDropAnimation > 0) cardDropAnimation--;

        if ((frameCounter & 1) == 0) render();
        frameCounter++;
        swiWaitForVBlank();
    }

    return 0;
}
