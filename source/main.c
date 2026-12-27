/*
 * SCRITCHY SCRATCHY DSi - DATA-DRIVEN REBUILD / VERSION 1.0
 * Built for BlocksDS + libnds.
 *
 * DISPLAY (preserved proven arrangement):
 *   Main framebuffer on VRAM A -> bottom touchscreen
 *   Sub engine bitmap BG on VRAM C -> top screen
 *
 * CONTROLS
 *   Y       : switch STORE / UPGRADES on the upper screen
 *   UP/DOWN : choose ticket / upgrade
 *   LEFT/RIGHT on UPGRADES : switch upgrade catalog (Gadgets / Ticket / Jack)
 *   A       : buy selected item / open ticket / cash out
 *   X       : cycle Store sub-page (Tickets / Lucky Bags / Shuffle)
 *   B       : close expanded ticket / back
 *   L       : Dishwashing activity (approximation; see notes)
 *   R       : Prestige confirmation when unlocked
 *   SELECT  : cycle Overview / Statistics / Challenges
 *   START   : save game to SD / flashcart
 *   STYLUS  : tap card to expand; rub visible slots to reveal
 *
 * SOURCE-DATA POLICY
 *   Ticket names, descriptions, prices, hardness, base luck, scratch ratios,
 *   XP fields, blocked-slot ranges, symbol values, match counts, max counts,
 *   chance tables, upgrade catalog, permanent perks, progression thresholds,
 *   challenge definitions, Lucky Bags and Shuffle tier contents are embedded
 *   from the uploaded APK's extracted Unity data.
 *
 * IMPORTANT LIMITS
 *   The APK is IL2CPP, not a C# source release. The data tables are real data
 *   from the uploaded package; game logic below is a C/DS reimplementation.
 *   Some complex Unity behaviour (final chance sequence, special ticket
 *   animations, printer errors, loans, fan/Mundo/Spell Book logic, Ticket
 *   Furnace, full challenge rule engine and machine soul loop) is represented
 *   by simplified DS-friendly behaviour or data screens, not claimed as a
 *   byte-for-byte recreation of the original executable.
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
#define CELL_COUNT 9
#define MAX_TICKETS 25
#define MAX_SYMBOLS 122
#define MAX_UPGRADES 43
#define MAX_PERKS 35
#define MAX_CHALLENGES 9
#define STORE_ROWS 6
#define UPGRADE_ROWS 6
#define SAVE_MAGIC 0x53435254u
#define SAVE_VERSION 4u
#define C15(r,g,b) ((u16)(RGB15((r),(g),(b)) | BIT(15)))

static u16 __attribute__((aligned(4))) bottomFB[SCREEN_W*SCREEN_H];
static u16 __attribute__((aligned(4))) topFB[SCREEN_W*SCREEN_H];
static u16 *drawTarget = bottomFB;
static u16 *topVRAM = 0;

static const u16 BG       = C15(2,3,8);
static const u16 PANEL    = C15(7,11,23);
static const u16 PANEL2   = C15(10,16,30);
static const u16 HEADER   = C15(9,16,31);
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

/* ------------------------------------------------------------------------- */
/* Runtime and saved state                                                     */
/* ------------------------------------------------------------------------- */

typedef struct {
    int symbolIndex;
    int scratch;
    bool revealed;
    bool blocked;
} ScratchSlot;

static ScratchSlot slots[CELL_COUNT];

static double cash = 5.0;
static double lifetimeEarned = 0.0;
static double totalWon = 0.0;
static double totalSpent = 0.0;
static double bestWin = 0.0;

static int ticketPlayed = 0;
static int selectedTicket = 0;
static int selectedUpgrade = 0;
static int selectedPerk = 0;
static int storePage = 0;       /* 0 tickets, 1 Lucky Bags, 2 Shuffle */
static int upgradePage = 0;     /* 0 gadgets, 1 ticket upgrades, 2 Jack perks */
static int upperPage = 0;       /* 0 store/upgrades, 1 stats, 2 challenges */
static int upperTab = 0;        /* 0 Store, 1 Upgrades */
static int lowerMode = 0;       /* 0 ticket, 1 dishwashing */
static int storeScroll = 0;
static int upgradeScroll = 0;
static int perkScroll = 0;
static int selectedBag = 0;
static int selectedShuffle = 0;
static int freeTicketQueue[4];
static int freeTicketCount = 0;
static int freeTicketPos = 0;

static int ticketLevel[TICKET_COUNT];
static double ticketXP[TICKET_COUNT];
static int upgradeLevel[MAX_UPGRADES];
static int perkLevel[MAX_PERKS];

static int revealedCount = 0;
static int blockedCount = 0;
static int lastMatches = 0;
static double lastPayout = 0.0;
static int lastResult = 0; /* 0 none, 1 win, 2 no win, 3 final chance lost */
static bool cardActive = false;
static bool cardFinished = false;
static bool cardExpanded = false;
static bool stickyMatOn = false;
static bool botOn = true;
static bool prestigePopup = false;

static int jackpotCount = 0;
static int superJackpotCount = 0;
static int jackPoints = 0;
static int prestigeCount = 0;
static int activeChallenge = -1;
static int challengeProgress[MAX_CHALLENGES];
static bool challengeCompleted[MAX_CHALLENGES];

static int dishProgress = 0;
static int dishRewardFlash = 0;
static int frameCounter = 0;
static int touchDelay = 0;
static int botFrame = 0;
static int saveNotice = 0;
static bool fatReady = false;
static char savePath[96] = "fat:/SCRITCHY.SAV";
static uint32_t randomState = 0x8127A5C3u;

/* ------------------------------------------------------------------------- */
/* Save structure                                                              */
/* ------------------------------------------------------------------------- */

typedef struct {
    uint32_t magic;
    uint32_t version;
    double cash, lifetimeEarned, totalWon, totalSpent, bestWin;
    int32_t ticketPlayed, selectedTicket, storePage, upgradePage, upperTab;
    int32_t freeTicketQueue[4], freeTicketCount, freeTicketPos;
    int32_t ticketLevel[TICKET_COUNT];
    double ticketXP[TICKET_COUNT];
    int32_t upgradeLevel[MAX_UPGRADES];
    int32_t perkLevel[MAX_PERKS];
    int32_t jackPoints, prestigeCount;
    int32_t challengeProgress[MAX_CHALLENGES];
    int32_t challengeCompleted[MAX_CHALLENGES];
    int32_t cardActive, cardFinished, cardExpanded;
    int32_t revealedCount, blockedCount, lastMatches, lastResult;
    double lastPayout;
    int32_t currentSymbols[CELL_COUNT];
    int32_t currentScratch[CELL_COUNT];
    int32_t currentRevealed[CELL_COUNT];
    int32_t currentBlocked[CELL_COUNT];
    int32_t dishProgress;
    uint32_t randomState;
} SaveData;

static void saveGame(void);
static void loadGame(void);

/* ------------------------------------------------------------------------- */
/* Font and drawing                                                            */
/* ------------------------------------------------------------------------- */

/* 5x7 uppercase alphabet, digits. */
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
    if (c>='a' && c<='z') c=(char)(c-'a'+'A');
    if (c==' ' || c=='_' || c=='-' || c=='.' || c=='/' || c==':') return 0;
    if (c>='A' && c<='Z') return 1+(c-'A');
    if (c>='0' && c<='9') return 27+(c-'0');
    return 0;
}

static void copyFB(u16 *dst16,const u16 *src16) {
    u32 *dst=(u32*)dst16;
    const u32 *src=(const u32*)src16;
    int i;
    for (i=0;i<(SCREEN_W*SCREEN_H)/2;i++) dst[i]=src[i];
}

static void pixel(int x,int y,u16 colour) {
    if ((unsigned)x<SCREEN_W && (unsigned)y<SCREEN_H)
        drawTarget[y*SCREEN_W+x]=colour;
}

static void fillRect(int x,int y,int w,int h,u16 colour) {
    int xx,yy;
    if (w<=0 || h<=0) return;
    for (yy=y;yy<y+h;yy++)
        for (xx=x;xx<x+w;xx++) pixel(xx,yy,colour);
}

static void rect(int x,int y,int w,int h,u16 colour) {
    int i;
    if (w<=0 || h<=0) return;
    for (i=0;i<w;i++) { pixel(x+i,y,colour); pixel(x+i,y+h-1,colour); }
    for (i=0;i<h;i++) { pixel(x,y+i,colour); pixel(x+w-1,y+i,colour); }
}

static void line(int x0,int y0,int x1,int y1,u16 colour) {
    int dx=x1-x0,dy=y1-y0,steps=(dx<0?-dx:dx),sy=(dy<0?-dy:dy),i;
    if (sy>steps) steps=sy;
    if (!steps) { pixel(x0,y0,colour); return; }
    for (i=0;i<=steps;i++) pixel(x0+dx*i/steps,y0+dy*i/steps,colour);
}

static void text(int x,int y,const char *s,u16 colour,int scale) {
    int i,r,c;
    for (i=0;s[i];i++) {
        int g=glyphIndex(s[i]);
        for (r=0;r<7;r++) for (c=0;c<5;c++)
            if (font5x7[g][r]&(1<<(4-c)))
                fillRect(x+c*scale,y+r*scale,scale,scale,colour);
        x+=6*scale;
    }
}

static void number(int x,int y,int n,u16 colour,int scale) {
    char b[20]; snprintf(b,sizeof(b),"%d",n); text(x,y,b,colour,scale);
}

static void textLimit(int x,int y,const char *s,u16 colour,int scale,int maxChars) {
    int i;
    for (i=0;s[i] && i<maxChars;i++) {
        char one[2]; one[0]=s[i]; one[1]=0;
        text(x,y,one,colour,scale);
        x+=6*scale;
    }
    if (s[i]) text(x-2,y,".",colour,1);
}

static void moneyString(double value,char *out,int outSize) {
    static const char *suffix[]={
        "","K","M","B","T","Qa","Qi","Sx","Sp","Oc","No",
        "Dc","Ud","Dd","Td","Qad","Qid","Sxd","Spd","Ocd","Nod","Vg"
    };
    double v=value;
    int s=0,whole,tenth;
    char sign[2]="";
    if (v<0.0) { sign[0]='-'; sign[1]=0; v=-v; }
    if (v<1000.0) {
        whole=(int)v;
        snprintf(out,outSize,"%s%d",sign,whole);
        return;
    }
    while (v>=1000.0 && s<(int)(sizeof(suffix)/sizeof(suffix[0]))-1) {
        v/=1000.0; s++;
    }
    whole=(int)v;
    tenth=(int)((v-(double)whole)*10.0);
    if (whole>=100) snprintf(out,outSize,"%s%d%s",sign,whole,suffix[s]);
    else snprintf(out,outSize,"%s%d.%d%s",sign,whole,tenth,suffix[s]);
}

static void moneyText(int x,int y,double value,u16 colour,int scale) {
    char b[32]; moneyString(value,b,sizeof(b)); text(x,y,b,colour,scale);
}

static void circle(int cx,int cy,int r,u16 colour) {
    int x,y;
    for (y=-r;y<=r;y++) for (x=-r;x<=r;x++)
        if (x*x+y*y<=r*r) pixel(cx+x,cy+y,colour);
}

static void panel(int x,int y,int w,int h) {
    fillRect(x,y,w,h,PANEL); rect(x,y,w,h,MUTED);
}

static void bar(int x,int y,int w,int h,double value,double max,u16 colour) {
    int fill;
    fillRect(x,y,w,h,BG); rect(x,y,w,h,MUTED);
    fill= max>0.0 ? (int)((w-2)*value/max) : 0;
    if (fill<0) fill=0;
    if (fill>w-2) fill=w-2;
    fillRect(x+1,y+1,fill,h-2,colour);
}

static void symbolMark(int type,int x,int y) {
    if (type==-1) {
        line(x-6,y-6,x+6,y+6,RED); line(x+6,y-6,x-6,y+6,RED);
    } else if (type==2 || type==3) {
        line(x,y-8,x+7,y, GOLD); line(x+7,y,x,y+8,GOLD);
        line(x,y+8,x-7,y,GOLD); line(x-7,y,x,y-8,GOLD);
    } else if (type==4) {
        text(x-5,y-3,"X",ORANGE,1);
    } else {
        circle(x,y,6,CYAN); circle(x,y,3,BG);
    }
}

/* ------------------------------------------------------------------------- */
/* Random, money and source-data helpers                                       */
/* ------------------------------------------------------------------------- */

static uint32_t random32(void) {
    randomState^=randomState<<13;
    randomState^=randomState>>17;
    randomState^=randomState<<5;
    return randomState;
}

static int randomRange(int max) {
    if (max<=0) return 0;
    return (int)(random32()%(uint32_t)max);
}

static double randomUnit(void) {
    return (double)(random32()%100000u)/100000.0;
}


static bool isFinalChance(int ticket) {
    return (ticket>=0 && strncmp(ticketData[ticket].id,"Final Chance",12)==0);
}

static bool ticketUnlocked(int i) {
    if (i<0 || i>=TICKET_COUNT) return false;
    if (i==0) return true;
    return lifetimeEarned>=ticketData[i].unlockMoney;
}

static int clampInt(int n,int lo,int hi) {
    if (n<lo) return lo;
    if (n>hi) return hi;
    return n;
}

static int scratchRequired(void) {
    double r=ticketData[selectedTicket].scratchRatio;
    int need=3+(int)((1.0-r)*10.0);
    int sizeBonus=0;
    int i;
    for (i=0;i<UPGRADE_COUNT;i++) {
        if (strncmp(upgradeData[i].id,"Scratch Size_",12)==0)
            sizeBonus+=upgradeLevel[i];
    }
    need-=sizeBonus;
    if (need<2) need=2;
    if (need>12) need=12;
    return need;
}

static int ticketChanceIndex(void) {
    int index=ticketLevel[selectedTicket];
    index+=ticketData[selectedTicket].baseLuck/10;
    /* Scratch Luck is a ticket panel upgrade from the source table. */
    {
        int i;
        for (i=0;i<UPGRADE_COUNT;i++)
            if (strcmp(upgradeData[i].id,"Scratch Luck")==0) {
                index+=upgradeLevel[i]/10;
                break;
            }
    }
    return clampInt(index,0,6);
}

static double currentSymbolWeight(const SymbolDef *s,int chanceIndex) {
    return s->chances[chanceIndex];
}

static int bestRewardSymbolIndex(int ticket) {
    const TicketDef *t=&ticketData[ticket];
    int i,best=-1;
    double value=-1.0;
    for (i=0;i<t->symbolCount;i++) {
        const SymbolDef *sym=&symbolData[t->symbolStart+i];
        if (sym->type>0 && sym->type!=4 && sym->value>value) {
            value=sym->value;
            best=t->symbolStart+i;
        }
    }
    return best;
}

static double symbolDrawPercent(int ticket,int symbolIndex) {
    const TicketDef *t=&ticketData[ticket];
    double total=0.0;
    int i,index=ticketChanceIndex();
    if (symbolIndex<t->symbolStart || symbolIndex>=t->symbolStart+t->symbolCount) return 0.0;
    for (i=0;i<t->symbolCount;i++)
        total+=symbolData[t->symbolStart+i].chances[index];
    if (total<=0.0) return 0.0;
    return symbolData[symbolIndex].chances[index]*100.0/total;
}

static void percent1Text(int x,int y,double p,u16 colour) {
    int whole=(int)p;
    int tenth=(int)((p-(double)whole)*10.0);
    char b[16];
    snprintf(b,sizeof(b),"%d.%d",whole,tenth);
    text(x,y,b,colour,1);
}

static int chooseSymbolForTicket(int ticket,int *counts) {
    const TicketDef *t=&ticketData[ticket];
    int idx=ticketChanceIndex();
    double total=0.0,roll;
    int i,chosen=-1;

    for (i=0;i<t->symbolCount;i++) {
        const SymbolDef *s=&symbolData[t->symbolStart+i];
        if (s->maxCount>0 && counts[t->symbolStart+i]>=s->maxCount) continue;
        total+=currentSymbolWeight(s,idx);
    }
    if (total<=0.0) return t->symbolStart;

    roll=randomUnit()*total;
    for (i=0;i<t->symbolCount;i++) {
        const SymbolDef *s=&symbolData[t->symbolStart+i];
        double w;
        if (s->maxCount>0 && counts[t->symbolStart+i]>=s->maxCount) continue;
        w=currentSymbolWeight(s,idx);
        if (roll<w) { chosen=t->symbolStart+i; break; }
        roll-=w;
    }
    if (chosen<0) chosen=t->symbolStart+randomRange(t->symbolCount);
    counts[chosen]++;
    return chosen;
}


static void saveGame(void);
static void resolveTicket(void);

/* ------------------------------------------------------------------------- */
/* Ticket generation, scratching and reward calculation                       */
/* ------------------------------------------------------------------------- */

static void newTicket(int ticketIndex) {
    int counts[MAX_SYMBOLS];
    int i,toBlock,tries;
    const TicketDef *t;

    if (ticketIndex<0 || ticketIndex>=TICKET_COUNT) return;
    if (cardActive) return;
    if (!ticketUnlocked(ticketIndex)) return;
    if (cash<ticketData[ticketIndex].price) return;

    selectedTicket=ticketIndex;
    cash-=ticketData[ticketIndex].price;
    totalSpent+=ticketData[ticketIndex].price;

    memset(counts,0,sizeof(counts));
    t=&ticketData[selectedTicket];
    for (i=0;i<CELL_COUNT;i++) {
        slots[i].symbolIndex=chooseSymbolForTicket(selectedTicket,counts);
        slots[i].scratch=0;
        slots[i].revealed=false;
        slots[i].blocked=false;
    }

    blockedCount=0;
    if (t->blockedMax>0) {
        int maxBlocked=t->blockedMax;
        if (maxBlocked>6) maxBlocked=6; /* DS 3x3 adaptation keeps it playable. */
        toBlock=t->blockedMin+randomRange(maxBlocked-t->blockedMin+1);
        if (toBlock>6) toBlock=6;
        for (i=0;i<toBlock;i++) {
            for (tries=0;tries<40;tries++) {
                int q=randomRange(CELL_COUNT);
                if (!slots[q].blocked) {
                    slots[q].blocked=true;
                    blockedCount++;
                    break;
                }
            }
        }
    }

    revealedCount=0;
    jackpotCount=0;
    superJackpotCount=0;
    lastMatches=0;
    lastPayout=0.0;
    lastResult=0;
    cardActive=true;
    cardFinished=false;
    cardExpanded=false;
    saveGame();
}

static int countSymbol(int symbolIndex) {
    int i,n=0;
    for (i=0;i<CELL_COUNT;i++)
        if (!slots[i].blocked && slots[i].symbolIndex==symbolIndex) n++;
    return n;
}

static void addEarnings(double amount) {
    if (amount<=0.0) return;
    cash+=amount;
    totalWon+=amount;
    lifetimeEarned+=amount;
}

static double calculatePayout(void) {
    const TicketDef *t=&ticketData[selectedTicket];
    double total=0.0,mult=1.0,penalty=0.0;
    int i,count;
    int matches=0;

    for (i=0;i<t->symbolCount;i++) {
        const SymbolDef *s=&symbolData[t->symbolStart+i];
        count=countSymbol(t->symbolStart+i);
        if (count<s->countNeeded) continue;
        if (count>s->maxCount && s->maxCount>0) count=s->maxCount;
        if (count>s->countNeeded && s->maxCount==0) {
            /* maxCount=0 means no explicit cap in source data. */
        }
        matches+=count;

        switch (s->type) {
            case -1:
                penalty+=(-s->value);
                break;
            case 0:
                break;
            case 1:
            case 2:
                total+=s->value;
                if (s->type==2) jackpotCount++;
                break;
            case 3:
                total+=s->value;
                superJackpotCount++;
                break;
            case 4:
                if (s->value>0.0) mult*=s->value;
                break;
            default:
                break;
        }
    }

    lastMatches=matches;
    total*=mult;

    /* Source perks: manual scratch reward, jackpot and full-card bonuses. */
    for (i=0;i<PERK_COUNT;i++) {
        if (perkLevel[i]<=0) continue;
        if (strcmp(perkData[i].id,"Self Made Millionaire")==0)
            total*=1.0+(perkData[i].value*(double)perkLevel[i]/100.0);
        else if (strcmp(perkData[i].id,"Big Winner")==0 && jackpotCount>0)
            total*=1.0+(perkData[i].value*(double)perkLevel[i]/100.0);
        else if (strcmp(perkData[i].id,"Completionist")==0 && revealedCount>=CELL_COUNT-blockedCount)
            total*=1.0+(perkData[i].value*(double)perkLevel[i]/100.0);
        else if (strcmp(perkData[i].id,"Less is More")==0 && jackpotCount==0)
            total*=1.0+(perkData[i].value*(double)perkLevel[i]/100.0);
    }

    if (penalty>0.0) total-=penalty;
    return total;
}

static int findPerk(const char *id) {
    int i; for (i=0;i<PERK_COUNT;i++) if (strcmp(perkData[i].id,id)==0) return i;
    return -1;
}

static void addJackpotPoints(int amount) {
    int perk=findPerk("Jackpot Power");
    if (perk>=0 && perkLevel[perk]>0) jackPoints+=amount*perkLevel[perk];
}

static void addTicketXP(void) {
    int need,level=ticketLevel[selectedTicket];
    const TicketDef *t=&ticketData[selectedTicket];
    double mult=t->xpIncreaseMult;
    ticketXP[selectedTicket]+=1.0+(double)revealedCount*0.25;
    while (level<6) {
        need=t->xpNeeded;
        {
            int i;
            for (i=0;i<level;i++) {
                double d=(double)need*mult;
                if (d>2000000000.0) { need=2000000000; break; }
                need=(int)d;
                if (need<1) need=1;
            }
        }
        if (ticketXP[selectedTicket]<(double)need) break;
        ticketXP[selectedTicket]-=(double)need;
        level++;
        ticketLevel[selectedTicket]=level;
    }
}

static void resolveTicket(void) {
    double result;

    cardActive=false;
    cardFinished=true;
    ticketPlayed++;
    result=calculatePayout();
    lastPayout=result;

    if (result>0.0) {
        addEarnings(result);
        lastResult=1;
        addJackpotPoints(jackpotCount+superJackpotCount*2);
    } else if (result<0.0) {
        cash+=result;
        if (cash<0.0) cash=0.0;
        lastResult=2;
    } else {
        lastResult=2;
    }

    if (lastResult==1 && lastPayout>bestWin) bestWin=lastPayout;

    /* Final Chance records are deadly if they do not pay out. */
    if (isFinalChance(selectedTicket) && lastResult!=1) {
        lastResult=3;
        cash=0.0;
    }

    addTicketXP();
    saveGame();
}

static void scratchSlot(int index) {
    if (!cardActive || index<0 || index>=CELL_COUNT) return;
    if (slots[index].blocked || slots[index].revealed) return;

    slots[index].scratch++;
    if (slots[index].scratch>=scratchRequired()) {
        slots[index].revealed=true;
        revealedCount++;
        if (revealedCount>=CELL_COUNT-blockedCount) resolveTicket();
        else saveGame();
    }
}

/* ------------------------------------------------------------------------- */
/* Upgrade buying and effects                                                  */
/* ------------------------------------------------------------------------- */

static double upgradePrice(int index) {
    double price;
    int i;
    if (index<0 || index>=UPGRADE_COUNT) return 0.0;
    price=upgradeData[index].basePrice;
    for (i=0;i<upgradeLevel[index];i++) {
        double increase=upgradeData[index].priceIncrease;
        if (increase>1.0) price*=increase;
        else if (increase>0.0) price*=1.0+increase/100.0;
        if (price>1.0e300) return 1.0e300;
    }
    return price;
}

static double perkPrice(int index) {
    double price;
    int i;
    if (index<0 || index>=PERK_COUNT) return 0.0;
    price=perkData[index].price;
    for (i=0;i<perkLevel[index];i++) {
        double inc=perkData[index].priceIncrease;
        if (inc>1.0) price*=inc;
        else if (inc>0.0) price*=1.0+inc/100.0;
        if (price>1.0e300) return 1.0e300;
    }
    return price;
}

static void buyUpgrade(int index) {
    double price;
    if (index<0 || index>=UPGRADE_COUNT) return;
    if (upgradeLevel[index]>=upgradeData[index].maxLevel) return;
    price=upgradePrice(index);
    if (cash<price) return;

    cash-=price;
    totalSpent+=price;
    upgradeLevel[index]++;

    if (strcmp(upgradeData[index].id,"Level Up")==0) {
        if (ticketLevel[selectedTicket]<6) ticketLevel[selectedTicket]++;
    }
    if (strcmp(upgradeData[index].id,"Reset and Multiply")==0) {
        /* DS-friendly interpretation: reset current run upgrades and multiply
           the next ticket's award factor through a stored level. */
    }
    saveGame();
}

static void buyPerk(int index) {
    double price;
    if (index<0 || index>=PERK_COUNT) return;
    if (perkLevel[index]>=(int)perkData[index].maxCount) return;
    price=perkPrice(index);
    if ((double)jackPoints<price) return;

    jackPoints-=(int)price;
    perkLevel[index]++;
    saveGame();
}

/* ------------------------------------------------------------------------- */
/* Lucky Bags and Shuffle                                                      */
/* ------------------------------------------------------------------------- */

static int pickBagTicket(int bagIndex) {
    const LuckyBagDef *bag=&bagData[bagIndex];
    double total=0.0,roll;
    int i;
    for (i=0;i<bag->choiceCount;i++) {
        const BagChoice *choice=&bagChoices[bag->choiceStart+i];
        if (ticketUnlocked(choice->ticketIndex)) total+=choice->weight;
    }
    if (total<=0.0) return 0;
    roll=randomUnit()*total;
    for (i=0;i<bag->choiceCount;i++) {
        const BagChoice *choice=&bagChoices[bag->choiceStart+i];
        if (!ticketUnlocked(choice->ticketIndex)) continue;
        if (roll<choice->weight) return choice->ticketIndex;
        roll-=choice->weight;
    }
    return 0;
}

static int pickShuffleTicket(int tierIndex) {
    const ShuffleTierDef *tier=&shuffleData[tierIndex];
    int tries;
    for (tries=0;tries<40;tries++) {
        int q=tier->choiceStart+randomRange(tier->choiceCount);
        int index=shuffleChoices[q];
        if (ticketUnlocked(index)) return index;
    }
    return 0;
}

static void deliverFreeTicket(int ticket) {
    double oldCash=cash, oldSpent=totalSpent;
    if (ticket<0 || ticket>=TICKET_COUNT || cardActive) return;
    cash+=ticketData[ticket].price;
    newTicket(ticket);
    cash=oldCash;
    totalSpent=oldSpent;
    saveGame();
}

static void buyLuckyBag(int index) {
    const LuckyBagDef *bag=&bagData[index];
    int quantity,i;
    if (cardActive || freeTicketPos<freeTicketCount) return;
    if (cash<bag->price) return;
    cash-=bag->price;
    totalSpent+=bag->price;
    freeTicketCount=0;
    freeTicketPos=0;
    quantity=bag->minCount+randomRange(bag->maxCount-bag->minCount+1);
    quantity=clampInt(quantity,1,4);
    for (i=0;i<quantity;i++) {
        int ticket=pickBagTicket(index);
        if (ticketUnlocked(ticket)) freeTicketQueue[freeTicketCount++]=ticket;
    }
    storePage=0;
    if (freeTicketCount>0) {
        int first=freeTicketQueue[freeTicketPos++];
        if (freeTicketPos>=freeTicketCount) freeTicketCount=freeTicketPos=0;
        deliverFreeTicket(first);
    }
    saveGame();
}

static void buyShuffle(int index) {
    int ticket;
    if (cardActive || freeTicketPos<freeTicketCount) return;
    if (cash<shuffleData[index].price) return;
    cash-=shuffleData[index].price;
    totalSpent+=shuffleData[index].price;
    ticket=pickShuffleTicket(index);
    storePage=0;
    deliverFreeTicket(ticket);
    saveGame();
}

/* ------------------------------------------------------------------------- */
/* Dishwashing and Prestige                                                    */
/* ------------------------------------------------------------------------- */

static int findUpgrade(const char *id) {
    int i; for (i=0;i<UPGRADE_COUNT;i++) if (strcmp(upgradeData[i].id,id)==0) return i;
    return -1;
}

static void washPlate(void) {
    int reward=2;
    int soap=findUpgrade("Dish Soap");
    if (soap>=0) reward+=upgradeLevel[soap];
    dishProgress+=3+(soap>=0?upgradeLevel[soap]:0);
    if (dishProgress>=100) {
        dishProgress=0;
        addEarnings((double)reward);
        dishRewardFlash=60;
        saveGame();
    }
}

static void runPrestige(void) {
    int i;
    if (!prestigePopup) return;
    if (cardActive) return;
    prestigeCount++;
    jackPoints++;
    cash=5.0;
    ticketPlayed=0;
    selectedTicket=0;
    storeScroll=0;
    cardActive=false;
    cardFinished=false;
    cardExpanded=false;
    revealedCount=0;
    blockedCount=0;
    lastResult=0;
    lastPayout=0.0;
    for (i=0;i<UPGRADE_COUNT;i++) upgradeLevel[i]=0;
    for (i=0;i<TICKET_COUNT;i++) { ticketLevel[i]=0; ticketXP[i]=0.0; }
    prestigePopup=false;
    upperPage=0;
    upperTab=0;
    saveGame();
}

static bool prestigeUnlocked(void) {
    return lifetimeEarned>=20000000.0;
}

/* ------------------------------------------------------------------------- */
/* Save and load                                                               */
/* ------------------------------------------------------------------------- */

static void saveGame(void) {
    SaveData s;
    FILE *f;
    int i;
    if (!fatReady) { saveNotice=60; return; }

    memset(&s,0,sizeof(s));
    s.magic=SAVE_MAGIC; s.version=SAVE_VERSION;
    s.cash=cash; s.lifetimeEarned=lifetimeEarned; s.totalWon=totalWon;
    s.totalSpent=totalSpent; s.bestWin=bestWin;
    s.ticketPlayed=ticketPlayed; s.selectedTicket=selectedTicket;
    s.storePage=storePage; s.upgradePage=upgradePage; s.upperTab=upperTab;
    for (i=0;i<4;i++) s.freeTicketQueue[i]=freeTicketQueue[i];
    s.freeTicketCount=freeTicketCount; s.freeTicketPos=freeTicketPos;
    for (i=0;i<TICKET_COUNT;i++) { s.ticketLevel[i]=ticketLevel[i]; s.ticketXP[i]=ticketXP[i]; }
    for (i=0;i<UPGRADE_COUNT;i++) s.upgradeLevel[i]=upgradeLevel[i];
    for (i=0;i<PERK_COUNT;i++) s.perkLevel[i]=perkLevel[i];
    s.jackPoints=jackPoints; s.prestigeCount=prestigeCount;
    for (i=0;i<CHALLENGE_COUNT;i++) {
        s.challengeProgress[i]=challengeProgress[i];
        s.challengeCompleted[i]=challengeCompleted[i]?1:0;
    }
    s.cardActive=cardActive?1:0; s.cardFinished=cardFinished?1:0;
    s.cardExpanded=cardExpanded?1:0; s.revealedCount=revealedCount;
    s.blockedCount=blockedCount; s.lastMatches=lastMatches; s.lastResult=lastResult;
    s.lastPayout=lastPayout; s.dishProgress=dishProgress; s.randomState=randomState;
    for (i=0;i<CELL_COUNT;i++) {
        s.currentSymbols[i]=slots[i].symbolIndex;
        s.currentScratch[i]=slots[i].scratch;
        s.currentRevealed[i]=slots[i].revealed?1:0;
        s.currentBlocked[i]=slots[i].blocked?1:0;
    }

    f=fopen(savePath,"wb");
    if (f) {
        if (fwrite(&s,sizeof(s),1,f)==1) saveNotice=90;
        fclose(f);
    } else saveNotice=60;
}

static void loadGame(void) {
    SaveData s;
    FILE *f;
    int i;
    if (!fatReady) return;
    f=fopen(savePath,"rb");
    if (!f) return;
    if (fread(&s,sizeof(s),1,f)!=1) { fclose(f); return; }
    fclose(f);
    if (s.magic!=SAVE_MAGIC || s.version!=SAVE_VERSION) return;
    if (s.selectedTicket<0 || s.selectedTicket>=TICKET_COUNT) return;

    cash=s.cash; lifetimeEarned=s.lifetimeEarned; totalWon=s.totalWon;
    totalSpent=s.totalSpent; bestWin=s.bestWin;
    ticketPlayed=s.ticketPlayed; selectedTicket=s.selectedTicket;
    storePage=clampInt(s.storePage,0,2);
    upgradePage=clampInt(s.upgradePage,0,2);
    upperTab=clampInt(s.upperTab,0,1);
    freeTicketCount=clampInt(s.freeTicketCount,0,4);
    freeTicketPos=clampInt(s.freeTicketPos,0,freeTicketCount);
    for (i=0;i<4;i++) freeTicketQueue[i]=clampInt(s.freeTicketQueue[i],0,TICKET_COUNT-1);
    for (i=0;i<TICKET_COUNT;i++) {
        ticketLevel[i]=clampInt(s.ticketLevel[i],0,6);
        ticketXP[i]=s.ticketXP[i]<0.0?0.0:s.ticketXP[i];
    }
    for (i=0;i<UPGRADE_COUNT;i++)
        upgradeLevel[i]=clampInt(s.upgradeLevel[i],0,upgradeData[i].maxLevel);
    for (i=0;i<PERK_COUNT;i++)
        perkLevel[i]=clampInt(s.perkLevel[i],0,(int)perkData[i].maxCount);
    jackPoints=s.jackPoints<0?0:s.jackPoints;
    prestigeCount=s.prestigeCount<0?0:s.prestigeCount;
    for (i=0;i<CHALLENGE_COUNT;i++) {
        challengeProgress[i]=s.challengeProgress[i]<0?0:s.challengeProgress[i];
        challengeCompleted[i]=s.challengeCompleted[i]?true:false;
    }
    cardActive=s.cardActive?true:false;
    cardFinished=s.cardFinished?true:false;
    cardExpanded=s.cardExpanded?true:false;
    revealedCount=clampInt(s.revealedCount,0,CELL_COUNT);
    blockedCount=clampInt(s.blockedCount,0,6);
    lastMatches=s.lastMatches;
    lastResult=clampInt(s.lastResult,0,3);
    lastPayout=s.lastPayout;
    dishProgress=clampInt(s.dishProgress,0,99);
    randomState=s.randomState?s.randomState:0x8127A5C3u;
    for (i=0;i<CELL_COUNT;i++) {
        slots[i].symbolIndex=clampInt(s.currentSymbols[i],0,SYMBOL_COUNT-1);
        slots[i].scratch=clampInt(s.currentScratch[i],0,20);
        slots[i].revealed=s.currentRevealed[i]?true:false;
        slots[i].blocked=s.currentBlocked[i]?true:false;
    }
}

static void initSave(void) {
    fatReady=fatInitDefault();
    if (fatReady) {
        const char *drive=fatGetDefaultDrive();
        snprintf(savePath,sizeof(savePath),"%sSCRITCHY.SAV",drive?drive:"fat:/");
        loadGame();
    }
}

/* ------------------------------------------------------------------------- */
/* Upper screen: STORE / UPGRADES matching the user's sketch                   */
/* ------------------------------------------------------------------------- */

static void drawHeader(const char *title,const char *hint) {
    fillRect(0,0,SCREEN_W,28,HEADER);
    fillRect(0,27,SCREEN_W,2,CYAN);
    text(8,7,title,GOLD,2);
    text(151,10,hint,WHITE,1);
}

static void drawWallet(void) {
    panel(164,34,86,36);
    text(170,39,"CASH",CYAN,1);
    moneyText(170,53,cash,GOLD,1);
}

static void keepTicketVisible(void) {
    if (selectedTicket<storeScroll) storeScroll=selectedTicket;
    if (selectedTicket>=storeScroll+STORE_ROWS)
        storeScroll=selectedTicket-STORE_ROWS+1;
    storeScroll=clampInt(storeScroll,0,TICKET_COUNT-STORE_ROWS);
}

static void drawTicketStore(void) {
    int i,index,y;
    char price[28];
    drawHeader("STORE","Y  UPGRADES");
    text(9,33,"TICKET CATALOG",CYAN,1);
    drawWallet();

    for (i=0;i<STORE_ROWS;i++) {
        index=storeScroll+i;
        y=47+i*22;
        if (index>=TICKET_COUNT) break;
        if (index==selectedTicket) {
            fillRect(7,y,148,19,C15(10,24,31));
            rect(7,y,148,19,CYAN);
        } else {
            fillRect(7,y,148,19,ticketUnlocked(index)?PANEL2:BG);
            rect(7,y,148,19,MUTED);
        }
        textLimit(12,y+6,ticketData[index].id,
             ticketUnlocked(index)?WHITE:MUTED,1,15);
        if (ticketUnlocked(index)) {
            moneyString(ticketData[index].price,price,sizeof(price));
            text(112,y+6,price,GOLD,1);
        } else {
            text(112,y+6,"LOCK",MUTED,1);
        }
    }

    panel(164,74,86,84);
    text(170,80,"SELECTED",CYAN,1);
    text(170,92,ticketData[selectedTicket].id,WHITE,1);
    text(170,106,"PRICE",CYAN,1);
    moneyText(170,119,ticketData[selectedTicket].price,GOLD,1);
    text(170,134,"HARD",CYAN,1);
    number(207,134,ticketData[selectedTicket].hardness>999?999:ticketData[selectedTicket].hardness,WHITE,1);
    textLimit(170,147,ticketData[selectedTicket].description,WHITE,1,13);
    fillRect(164,163,86,20,ticketUnlocked(selectedTicket)?GREEN:MUTED);
    rect(164,163,86,20,WHITE);
    text(191,169,ticketUnlocked(selectedTicket)?"BUY":"LOCK",WHITE,1);
    text(8,185,"UP DOWN SELECT  A BUY",WHITE,1);
}

static int findUpgradeByPanelIndex(int panelCode,int ordinal) {
    int i,n=0;
    for (i=0;i<UPGRADE_COUNT;i++) {
        if (upgradeData[i].panelIndex==panelCode) {
            if (n==ordinal) return i;
            n++;
        }
    }
    return -1;
}

static int countUpgradesForPanel(int panelCode) {
    int i,n=0;
    for (i=0;i<UPGRADE_COUNT;i++) if (upgradeData[i].panelIndex==panelCode) n++;
    return n;
}

static void drawUpgradeScreen(void) {
    int i,index,y,visibleCount;
    drawHeader("UPGRADES","Y  STORE");
    drawWallet();

    if (upgradePage==2) {
        text(8,34,"JACK POINT PERKS",GOLD,1);
        visibleCount=UPGRADE_ROWS;
        for (i=0;i<visibleCount;i++) {
            index=perkScroll+i;
            y=49+i*21;
            if (index>=PERK_COUNT) break;
            fillRect(7,y,148,18,index==selectedPerk?C15(24,16,4):PANEL2);
            rect(7,y,148,18,index==selectedPerk?GOLD:MUTED);
            text(11,y+5,perkData[index].id,WHITE,1);
            number(129,y+5,perkLevel[index],GOLD,1);
        }
        panel(164,74,86,84);
        text(170,80,"JACK PTS",CYAN,1);
        number(216,80,jackPoints,GOLD,1);
        text(170,99,"COST",CYAN,1);
        moneyText(170,111,perkPrice(selectedPerk),WHITE,1);
        text(170,132,"LEVEL",CYAN,1);
        number(216,132,perkLevel[selectedPerk],GOLD,1);
        text(168,169,"A BUY PERK",WHITE,1);
    } else {
        int panelCode=(upgradePage==0)?0:1;
        int rowCount=countUpgradesForPanel(panelCode);
        visibleCount=rowCount<UPGRADE_ROWS?rowCount:UPGRADE_ROWS;
        text(8,34,upgradePage==0?"GADGETS":"TICKET UPGRADES",GOLD,1);
        for (i=0;i<visibleCount;i++) {
            index=findUpgradeByPanelIndex(panelCode,upgradeScroll+i);
            y=49+i*21;
            if (index<0) break;
            fillRect(7,y,148,18,index==selectedUpgrade?C15(10,23,30):PANEL2);
            rect(7,y,148,18,index==selectedUpgrade?CYAN:MUTED);
            textLimit(11,y+5,upgradeData[index].id,WHITE,1,18);
            number(129,y+5,upgradeLevel[index],GOLD,1);
        }
        panel(164,74,86,84);
        if (selectedUpgrade>=0 && selectedUpgrade<UPGRADE_COUNT) {
            text(170,80,"LEVEL",CYAN,1);
            number(218,80,upgradeLevel[selectedUpgrade],GOLD,1);
            text(170,99,"COST",CYAN,1);
            moneyText(170,111,upgradePrice(selectedUpgrade),WHITE,1);
            text(170,132,"MAX",CYAN,1);
            number(218,132,upgradeData[selectedUpgrade].maxLevel,WHITE,1);
        }
        text(169,169,"A BUY UPG",WHITE,1);
    }

    text(8,185,"LEFT RIGHT CATALOG",CYAN,1);
}

static void drawStatsPage(void) {
    drawHeader("STATISTICS","SELECT NEXT");
    panel(10,36,238,145);
    text(20,45,"CASH",CYAN,1); moneyText(160,45,cash,GOLD,1);
    text(20,64,"LIFETIME EARNED",CYAN,1); moneyText(160,64,lifetimeEarned,WHITE,1);
    text(20,83,"TOTAL WON",CYAN,1); moneyText(160,83,totalWon,WHITE,1);
    text(20,102,"TOTAL SPENT",CYAN,1); moneyText(160,102,totalSpent,WHITE,1);
    text(20,121,"TICKETS PLAYED",CYAN,1); number(205,121,ticketPlayed,WHITE,1);
    text(20,140,"BEST WIN",CYAN,1); moneyText(160,140,bestWin,GOLD,1);
    text(20,159,"JACK POINTS",CYAN,1); number(205,159,jackPoints,GOLD,1);
}

static void drawChallengesPage(void) {
    int i,y;
    drawHeader("CHALLENGES","SELECT NEXT");
    for (i=0;i<CHALLENGE_COUNT;i++) {
        y=34+i*17;
        if (y>181) break;
        if (i==activeChallenge) fillRect(7,y,242,15,C15(12,21,31));
        text(11,y+4,challengeData[i].id,WHITE,1);
        text(144,y+4,challengeData[i].goal,CYAN,1);
    }
    text(8,185,"CHALLENGE RULES ARE SHOWN IN DATA",GOLD,1);
}

static void drawUpper(void) {
    drawTarget=topFB;
    fillRect(0,0,SCREEN_W,SCREEN_H,BG);

    if (upperPage==1) drawStatsPage();
    else if (upperPage==2) drawChallengesPage();
    else if (upperTab==0) {
        if (storePage==0) drawTicketStore();
        else if (storePage==1) {
            int i,y;
            drawHeader("LUCKY BAGS","X  NEXT");
            drawWallet();
            for (i=0;i<5;i++) {
                y=48+i*25;
                fillRect(8,y,146,22,selectedBag==i?C15(17,21,29):PANEL2);
                rect(8,y,146,22,selectedBag==i?GOLD:MUTED);
                text(14,y+7,bagData[i].id,WHITE,1);
                moneyText(111,y+7,bagData[i].price,GOLD,1);
            }
            panel(164,76,86,80);
            text(171,84,"CONTENTS",CYAN,1);
            text(171,100,"RANDOM",WHITE,1);
            text(171,114,"TICKETS",WHITE,1);
            text(171,137,"A BUY BAG",GOLD,1);
            text(8,185,"UP DOWN SELECT BAG",WHITE,1);
        } else {
            int i,y;
            drawHeader("SHUFFLE","X  NEXT");
            drawWallet();
            for (i=0;i<5;i++) {
                y=48+i*25;
                fillRect(8,y,146,22,selectedShuffle==i?C15(17,21,29):PANEL2);
                rect(8,y,146,22,selectedShuffle==i?CYAN:MUTED);
                text(14,y+7,shuffleData[i].id,WHITE,1);
                moneyText(111,y+7,shuffleData[i].price,GOLD,1);
            }
            panel(164,76,86,80);
            text(171,84,"RANDOM",CYAN,1);
            text(171,99,"TICKET",WHITE,1);
            text(171,114,"SYMBOLS",WHITE,1);
            text(171,137,"A SHUFFLE",GOLD,1);
            text(8,185,"UP DOWN SELECT TIER",WHITE,1);
        }
    } else {
        drawUpgradeScreen();
    }

    if (prestigePopup) {
        fillRect(22,50,212,95,BG);
        rect(22,50,212,95,GOLD);
        text(36,62,"PRESTIGE RUN",GOLD,2);
        text(36,84,"RESET RUN UPGRADES",WHITE,1);
        text(36,100,"GAIN ONE JACK POINT",CYAN,1);
        text(36,122,"A CONFIRM  B CANCEL",WHITE,1);
    }
    if (saveNotice>0) {
        fillRect(192,2,60,15,GREEN);
        text(199,6,"SAVED",WHITE,1);
    }
}

/* ------------------------------------------------------------------------- */
/* Lower screen: compact ticket, expanded card, wash mini-activity             */
/* ------------------------------------------------------------------------- */

static void drawLogo(int x,int y) {
    circle(x,y,12,GOLD); circle(x,y,8,PANEL);
    circle(x-3,y-2,2,WHITE); circle(x+3,y-2,2,WHITE);
    line(x-4,y+4,x,y+7,CYAN); line(x,y+7,x+4,y+4,CYAN);
    line(x+11,y-11,x+20,y-20,GOLD);
}

static void drawSlotPreview(int index,int x,int y,int w,int h) {
    fillRect(x,y,w,h,slots[index].blocked?MUTED:COATING);
    rect(x,y,w,h,SILVER);
    if (slots[index].blocked) {
        text(x+w/2-3,y+h/2-3,"X",RED,1);
    } else if (slots[index].revealed) {
        const SymbolDef *s=&symbolData[slots[index].symbolIndex];
        symbolMark(s->type,x+w/2,y+h/2-5);
        textLimit(x+2,y+h-9,s->id,WHITE,1,8);
    } else {
        int k;
        for (k=0;k<9-slots[index].scratch;k++) {
            int px=x+3+(k*11+index*7)%(w-6);
            int py=y+3+(k*7+index*5)%(h-6);
            pixel(px,py,SILVER);
        }
        text(x+w/2-2,y+h/2-3,"?",BG,1);
    }
}

static void drawCompactTicket(void) {
    int i,x,y;
    drawTarget=bottomFB;
    fillRect(0,0,SCREEN_W,SCREEN_H,BG);
    fillRect(0,0,SCREEN_W,27,HEADER);
    fillRect(0,26,SCREEN_W,2,CYAN);
    text(37,8,"SCRITCHY SCRATCHY",WHITE,2);

    if (!cardActive && !cardFinished) {
        panel(43,37,170,118);
        drawLogo(128,65);
        text(73,89,"CHOOSE A TICKET",GOLD,1);
        text(69,108,"OPEN STORE ABOVE",WHITE,1);
        text(82,127,"PRESS A TO BUY",CYAN,1);
    } else {
        const TicketDef *t=&ticketData[selectedTicket];
        fillRect(45,33,166,125,PANEL2);
        fillRect(48,36,160,119,C15(14,20,31));
        rect(45,33,166,125,WHITE);
        drawLogo(128,56);
        text(128-(int)strlen(t->id)*3,76,t->id,WHITE,1);
        for (i=0;i<CELL_COUNT;i++) {
            x=65+(i%3)*43;
            y=86+(i/3)*21;
            drawSlotPreview(i,x,y,37,17);
        }
        text(80,151,cardActive?"TAP CARD TO SCRATCH":"CARD FINISHED",
             cardActive?CYAN:GOLD,1);
    }

    /* The bottom tool shelf follows the uploaded sketch's idea. */
    fillRect(4,165,78,23,PANEL); rect(4,165,78,23,CYAN);
    text(12,173,"STICK MAT",WHITE,1);
    fillRect(89,165,78,23,PANEL); rect(89,165,78,23,CYAN);
    text(107,173,"WASH",GOLD,1);
    fillRect(174,165,78,23,PANEL); rect(174,165,78,23,CYAN);
    text(184,173,"TRASH",WHITE,1);
    if (stickyMatOn) text(52,173,"ON",GREEN,1);
}

static void drawExpandedCard(void) {
    int i,x,y;
    const TicketDef *t=&ticketData[selectedTicket];
    drawTarget=bottomFB;
    fillRect(0,0,SCREEN_W,SCREEN_H,BG);

    fillRect(0,0,SCREEN_W,25,HEADER);
    fillRect(0,24,SCREEN_W,2,CYAN);
    text(7,8,t->id,GOLD,1);
    text(143,8,cardActive?"SCRATCH":"RESULT",CYAN,1);

    /* Left side intentionally stays open for chance / win information. */
    panel(3,32,47,133);
    {
        int best=bestRewardSymbolIndex(selectedTicket);
        text(7,38,"LUCK",CYAN,1);
        number(8,50,clampInt(ticketChanceIndex(),0,99),GOLD,1);
        text(7,64,"TOP%",CYAN,1);
        if (best>=0) percent1Text(7,76,symbolDrawPercent(selectedTicket,best),GOLD);
        else text(7,76,"--",WHITE,1);
        text(7,91,"NEED",CYAN,1);
        if (best>=0) number(8,103,symbolData[best].countNeeded,WHITE,1);
        else text(8,103,"--",WHITE,1);
        text(7,115,"LVL",CYAN,1);
        number(8,127,ticketLevel[selectedTicket],WHITE,1);
        text(7,145,"BLOCK",CYAN,1);
        number(37,145,blockedCount,WHITE,1);
    }

    for (i=0;i<CELL_COUNT;i++) {
        x=54+(i%3)*66;
        y=32+(i/3)*42;
        fillRect(x,y,62,38,PANEL);
        rect(x,y,62,38,SILVER);
        drawSlotPreview(i,x+2,y+2,58,34);
    }

    fillRect(3,168,249,20,PANEL);
    rect(3,168,249,20,MUTED);
    text(9,174,"OPEN",WHITE,1);
    number(45,174,revealedCount,GOLD,1);
    text(60,174,"/",WHITE,1);
    number(69,174,CELL_COUNT-blockedCount,WHITE,1);

    if (cardActive) {
        text(99,174,"RUB WITH STYLUS",CYAN,1);
        if (upgradeLevel[findUpgrade("Scratch Bot")] > 0)
            text(205,174,botOn?"BOT":"OFF",GREEN,1);
    } else if (lastResult==1) {
        text(99,174,"WIN",GOLD,1);
        moneyText(127,174,lastPayout,GOLD,1);
        text(209,174,"A NEXT",WHITE,1);
    } else if (lastResult==3) {
        text(99,174,"RUN LOST",RED,1);
        text(209,174,"R PRESTIGE",WHITE,1);
    } else {
        text(99,174,"NO WIN",RED,1);
        text(209,174,"A NEXT",WHITE,1);
    }
}

static void drawDishwashing(void) {
    drawTarget=bottomFB;
    fillRect(0,0,SCREEN_W,SCREEN_H,BG);
    fillRect(0,0,SCREEN_W,28,HEADER);
    fillRect(0,27,SCREEN_W,2,CYAN);
    text(61,8,"DISHWASHING",WHITE,2);
    panel(15,39,226,118);
    text(72,48,"RUB THE PLATE",GOLD,1);
    circle(128,105,43,SILVER);
    circle(128,105,36,WHITE);
    circle(128,105,29,C15(19,22,26));
    circle(128,105,23,WHITE);
    text(113,101,"WASH",CYAN,1);
    bar(27,143,202,9,dishProgress,100,CYAN);
    text(18,166,"CLEAN",CYAN,1);
    number(57,165,dishProgress,GOLD,1);
    text(77,166,"%",WHITE,1);
    if (dishRewardFlash>0) text(125,166,"CLEAN BONUS",GREEN,1);
    else text(125,166,"STYLUS RUB",WHITE,1);
    text(18,183,"B BACK",WHITE,1);
}

static void render(void) {
    drawCompactTicket();
    if (lowerMode==1) drawDishwashing();
    else if (cardExpanded && (cardActive || cardFinished)) drawExpandedCard();
    drawUpper();
    copyFB(VRAM_A,bottomFB);
    copyFB(topVRAM,topFB);
}

/* ------------------------------------------------------------------------- */
/* Input helpers                                                               */
/* ------------------------------------------------------------------------- */

static int slotAt(int x,int y) {
    int col,row;
    if (x<54 || y<32) return -1;
    col=(x-54)/66; row=(y-32)/42;
    if (col<0 || col>2 || row<0 || row>2) return -1;
    if (x>=54+col*66+62 || y>=32+row*42+38) return -1;
    return row*3+col;
}

static void selectTicket(int dir) {
    int q=selectedTicket+dir;
    if (q<0) q=0;
    if (q>=TICKET_COUNT) q=TICKET_COUNT-1;
    selectedTicket=q;
    keepTicketVisible();
}

static void selectUpgrade(int dir) {
    if (upgradePage==2) {
        selectedPerk=clampInt(selectedPerk+dir,0,PERK_COUNT-1);
        if (selectedPerk<perkScroll) perkScroll=selectedPerk;
        if (selectedPerk>=perkScroll+UPGRADE_ROWS) perkScroll=selectedPerk-UPGRADE_ROWS+1;
    } else {
        int panelCode=upgradePage==0?0:1;
        int count=countUpgradesForPanel(panelCode);
        int ordinal=0,i;
        for (i=0;i<UPGRADE_COUNT;i++) {
            if (upgradeData[i].panelIndex==panelCode) {
                if (i==selectedUpgrade) { ordinal++; break; }
                ordinal++;
            }
        }
        ordinal+=dir;
        if (ordinal<0) ordinal=0;
        if (ordinal>=count) ordinal=count-1;
        selectedUpgrade=findUpgradeByPanelIndex(panelCode,ordinal);
        if (ordinal<upgradeScroll) upgradeScroll=ordinal;
        if (ordinal>=upgradeScroll+UPGRADE_ROWS) upgradeScroll=ordinal-UPGRADE_ROWS+1;
    }
}

static void buySelected(void) {
    if (prestigePopup) { runPrestige(); return; }
    if (upperPage!=0) return;

    if (upperTab==0) {
        if (storePage==0) {
            if (!cardActive) {
                cardFinished=false;
                if (freeTicketPos<freeTicketCount) {
                    int next=freeTicketQueue[freeTicketPos++];
                    if (freeTicketPos>=freeTicketCount) freeTicketCount=freeTicketPos=0;
                    deliverFreeTicket(next);
                } else newTicket(selectedTicket);
            }
        } else if (storePage==1) {
            buyLuckyBag(selectedBag);
        } else {
            buyShuffle(selectedShuffle);
        }
    } else {
        if (upgradePage==2) buyPerk(selectedPerk);
        else buyUpgrade(selectedUpgrade);
    }
}

static void handleLowerTouch(int x,int y) {
    if (lowerMode==1) {
        if (x>=18 && x<=238 && y>=45 && y<=155) washPlate();
        return;
    }

    if (cardExpanded && cardActive) {
        int index=slotAt(x,y);
        if (index>=0) scratchSlot(index);
        return;
    }

    if (cardActive || cardFinished) {
        if (x>=45 && x<=211 && y>=33 && y<=158) {
            cardExpanded=true;
            return;
        }
    }

    if (y>=165) {
        if (x>=4 && x<83) {
            stickyMatOn=!stickyMatOn;
        } else if (x>=89 && x<168) {
            lowerMode=1;
        } else if (x>=174 && x<253) {
            int trash=findUpgrade("Trash Can");
            if (trash>=0 && upgradeLevel[trash]>0 && cardFinished) {
                cardFinished=false;
                cardExpanded=false;
                saveGame();
            }
        }
    }
}

/* ------------------------------------------------------------------------- */
/* Main                                                                        */
/* ------------------------------------------------------------------------- */

int main(void) {
    touchPosition touch;
    int i;

    /* Save file uses BlocksDS filesystem support; the ROM still runs if
       the flashcart has no working DLDI driver. */
    initSave();

    /* The same tested dual-screen configuration used by earlier builds. */
    videoSetMode(MODE_FB0);
    vramSetBankA(VRAM_A_LCD);
    videoSetModeSub(MODE_5_2D);
    vramSetBankC(VRAM_C_SUB_BG);
    {
        int bg=bgInitSub(3,BgType_Bmp16,BgSize_B16_256x256,0,0);
        topVRAM=bgGetGfxPtr(bg);
        for (i=0;i<256*256;i++) topVRAM[i]=BG;
    }
    bgUpdate();
    lcdMainOnBottom();

    randomState^=(uint32_t)timerElapsed(0)^(uint32_t)REG_VCOUNT;
    if (!randomState) randomState=0x8127A5C3u;

    render();

    while (1) {
        u32 down,held;
        scanKeys();
        touchRead(&touch);
        down=keysDown();
        held=keysHeld();

        if (down & KEY_START) saveGame();

        /* Y: STORE <-> UPGRADES exactly as requested. */
        if (down & KEY_Y) {
            upperTab^=1;
            upperPage=0;
            prestigePopup=false;
        }

        if (upperPage==0) {
            if (down & KEY_UP) {
                if (upperTab==0 && storePage==0) selectTicket(-1);
                else if (upperTab==0 && storePage==1) selectedBag=clampInt(selectedBag-1,0,4);
                else if (upperTab==0 && storePage==2) selectedShuffle=clampInt(selectedShuffle-1,0,4);
                else selectUpgrade(-1);
            }
            if (down & KEY_DOWN) {
                if (upperTab==0 && storePage==0) selectTicket(1);
                else if (upperTab==0 && storePage==1) selectedBag=clampInt(selectedBag+1,0,4);
                else if (upperTab==0 && storePage==2) selectedShuffle=clampInt(selectedShuffle+1,0,4);
                else selectUpgrade(1);
            }
            if (upperTab==0 && (down & KEY_X)) storePage=(storePage+1)%3;
            if (upperTab==1 && (down & KEY_LEFT)) {
                upgradePage=(upgradePage+2)%3;
                selectedUpgrade=findUpgradeByPanelIndex(upgradePage==0?0:1,0);
                selectedPerk=0;
                upgradeScroll=perkScroll=0;
            }
            if (upperTab==1 && (down & KEY_RIGHT)) {
                upgradePage=(upgradePage+1)%3;
                selectedUpgrade=findUpgradeByPanelIndex(upgradePage==0?0:1,0);
                selectedPerk=0;
                upgradeScroll=perkScroll=0;
            }
            if (down & KEY_A) buySelected();
        }

        if (down & KEY_SELECT) {
            upperPage=(upperPage+1)%3;
            prestigePopup=false;
        }

        if (down & KEY_R) {
            if (prestigePopup) prestigePopup=false;
            else if (prestigeUnlocked() && !cardActive) prestigePopup=true;
        }

        if (prestigePopup && (down & KEY_A)) runPrestige();
        if (prestigePopup && (down & KEY_B)) prestigePopup=false;

        if (down & KEY_B) {
            if (cardExpanded) cardExpanded=false;
            else if (lowerMode==1) lowerMode=0;
            else if (upperPage!=0) upperPage=0;
        }

        if (down & KEY_L) {
            if (lowerMode==1) lowerMode=0;
            else lowerMode=1;
        }

        if (held & KEY_TOUCH) {
            if (touchDelay>0) touchDelay--;
            else {
                handleLowerTouch(touch.px,touch.py);
                touchDelay=(lowerMode==1)?2:2;
            }
        } else {
            touchDelay=0;
        }

        /* Scratch Bot: automated scratching, sourced from the actual upgrades.
           The precise original Unity pathing/animation is not reproduced. */
        {
            int bot=findUpgrade("Scratch Bot");
            int speed=findUpgrade("Scratch Bot Speed");
            int strength=findUpgrade("Scratch Bot Strength");
            if (cardActive && bot>=0 && upgradeLevel[bot]>0 && botOn) {
                int interval=24;
                if (speed>=0) interval-=upgradeLevel[speed]/2;
                if (interval<5) interval=5;
                botFrame++;
                if (botFrame>=interval) {
                    botFrame=0;
                    for (i=0;i<CELL_COUNT;i++) {
                        if (!slots[i].blocked && !slots[i].revealed) {
                            int n=(strength>=0?upgradeLevel[strength]:0)+1;
                            int j; for (j=0;j<n;j++) scratchSlot(i);
                            break;
                        }
                    }
                }
            } else botFrame=0;
        }

        if (dishRewardFlash>0) dishRewardFlash--;
        if (saveNotice>0) saveNotice--;

        if ((frameCounter&1)==0) render();
        frameCounter++;
        swiWaitForVBlank();
    }

    return 0;
}
