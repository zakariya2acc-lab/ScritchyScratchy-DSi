/*
 * SCRITCHY SCRATCHY DSi - VERSION 1.0
 * BlocksDS / libnds - single source file.
 *
 * Display layout (the proven working setup is preserved):
 *   Main framebuffer / VRAM A = lower screen
 *   Sub engine bitmap BG / VRAM C = upper screen
 *
 * Controls:
 *   Y       : switch STORE / UPGRADES on upper screen
 *   B       : choose next ticket
 *   A / X   : buy selected ticket / continue after result
 *   Stylus  : scratch the ticket; tap menu buttons
 *   SELECT  : statistics / help panel
 *   START   : restart run (confirmation-free)
 *
 * Version 1.0 systems:
 *   ticket shop, scratch game, upgrades, scratch power, lucky bonus,
 *   Scratch Bot, dishwashing side activity, challenges, prestige,
 *   Jack Points, run statistics and in-session progression.
 *
 * The economy values are original balancing defaults for this DS port.
 */

#include <nds.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define SW 256
#define SH 192
#define CELLS 9
#define TICKET_COUNT 4
#define UPGRADE_COUNT 5
#define C15(r,g,b) ((u16)(RGB15((r),(g),(b)) | BIT(15)))

static u16 __attribute__((aligned(4))) lowerFB[SW*SH];
static u16 __attribute__((aligned(4))) upperFB[SW*SH];
static u16 *fb = lowerFB;
static u16 *upperVRAM = 0;

typedef struct { int symbol, rubs; bool open; } Cell;
typedef struct { const char *name; int cost, prize; u16 color; } Ticket;
typedef struct { const char *name, *desc; int cost, level, max; } Upgrade;

static const Ticket tickets[TICKET_COUNT] = {
    {"PAPER", 5, 10, C15(8,20,27)},
    {"LUCKY", 12, 30, C15(25,16,4)},
    {"GOLD", 25, 75, C15(31,22,3)},
    {"DIAMOND", 60, 220, C15(15,20,31)}
};
static Upgrade upgrades[UPGRADE_COUNT] = {
    {"STRONG NAIL", "LESS RUBBING", 35,0,5},
    {"LUCKY CHARM", "BETTER REWARDS", 60,0,5},
    {"BIG POCKET", "MORE START CASH", 80,0,5},
    {"DISH SOAP", "FASTER WASHING", 45,0,5},
    {"SCRATCH BOT", "AUTO SCRATCH", 250,0,1}
};
static Cell cell[CELLS];

static int cash=20, totalWon=0, totalSpent=0, played=0, bestWin=0;
static int selected=0, revealed=0, prize=0, result=0;
static int panel=0, screenMode=0, challenge=0, challengeProgress=0;
static int washProgress=0, washReward=0, prestigeCount=0, jackPoints=0;
static int botTimer=0, frame=0, touchDelay=0;
static bool active=false, finished=false, help=false;
static uint32_t rng=0x8F31A2D7u;

static const u16 BLACK=C15(2,3,7), NAVY=C15(5,8,17), PANEL=C15(9,13,25);
static const u16 WHITE=C15(31,31,31), MUTED=C15(17,20,27);
static const u16 CYAN=C15(8,25,31), GOLD=C15(31,23,4);
static const u16 PINK=C15(31,7,18), GREEN=C15(10,29,13);

static void copyFB(u16 *d16,const u16 *s16) {
    u32 *d=(u32*)d16; const u32 *s=(const u32*)s16;
    int i; for(i=0;i<(SW*SH)/2;i++) d[i]=s[i];
}
static uint32_t rnd(void) {
    rng^=rng<<13; rng^=rng>>17; rng^=rng<<5; return rng;
}
static int ri(int n) { return n>0?(int)(rnd()%(uint32_t)n):0; }
static void pixel(int x,int y,u16 c) {
    if((unsigned)x<SW&&(unsigned)y<SH) fb[y*SW+x]=c;
}
static void fill(int x,int y,int w,int h,u16 c) {
    int a,b; for(b=y;b<y+h;b++) for(a=x;a<x+w;a++) pixel(a,b,c);
}
static void outline(int x,int y,int w,int h,u16 c) {
    int i; for(i=0;i<w;i++){pixel(x+i,y,c);pixel(x+i,y+h-1,c);}
    for(i=0;i<h;i++){pixel(x,y+i,c);pixel(x+w-1,y+i,c);}
}
static void line(int x0,int y0,int x1,int y1,u16 c) {
    int dx=x1-x0,dy=y1-y0,n=dx<0?-dx:dx,i;
    if((dy<0?-dy:dy)>n)n=dy<0?-dy:dy;
    if(!n){pixel(x0,y0,c);return;}
    for(i=0;i<=n;i++)pixel(x0+dx*i/n,y0+dy*i/n,c);
}

/* 5x7 uppercase font: space, A-Z, 0-9, and a few symbols. */
static const uint8_t font[37][7]={
{0,0,0,0,0,0,0},
{14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},
{30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
{14,17,16,23,17,17,15},{17,17,17,31,17,17,17},{31,4,4,4,4,4,31},
{7,2,2,2,18,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
{17,27,21,21,17,17,17},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},
{30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
{15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},
{17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
{17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
{14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},
{30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
{14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},
{14,17,17,15,1,1,14}
};
static int gi(char c) {
    if(c==' ')return 0; if(c>='A'&&c<='Z')return 1+c-'A';
    if(c>='0'&&c<='9')return 27+c-'0'; return 0;
}
static void txt(int x,int y,const char *s,u16 c,int z) {
    int i,r,k; for(i=0;s[i];i++){
        int g=gi(s[i]); for(r=0;r<7;r++)for(k=0;k<5;k++)
            if(font[g][r]&(1<<(4-k)))fill(x+k*z,y+r*z,z,z,c);
        x+=6*z;
    }
}
static void num(int x,int y,int v,u16 c,int z) {
    char b[20];snprintf(b,sizeof(b),"%d",v);txt(x,y,b,c,z);
}
static void circle(int cx,int cy,int r,u16 c) {
    int x,y;for(y=-r;y<=r;y++)for(x=-r;x<=r;x++)if(x*x+y*y<=r*r)pixel(cx+x,cy+y,c);
}
static void symbol(int s,int x,int y) {
    if(s==0){line(x,y-9,x+8,y+7,GOLD);line(x+8,y+7,x-8,y-2,GOLD);line(x-8,y-2,x+9,y-2,GOLD);line(x+9,y-2,x,y-9,GOLD);}
    else if(s==1){circle(x,y,9,GOLD);circle(x,y,6,C15(20,12,1));txt(x-2,y-3,"1",WHITE,1);}
    else if(s==2){line(x-9,y-5,x,y-10,CYAN);line(x,y-10,x+9,y-5,CYAN);line(x+9,y-5,x,y+10,CYAN);line(x,y+10,x-9,y-5,CYAN);}
    else if(s==3){line(x-10,y+7,x-10,y-6,GOLD);line(x-10,y-6,x-4,y+1,GOLD);line(x-4,y+1,x,y-9,GOLD);line(x,y-9,x+5,y+1,GOLD);line(x+5,y+1,x+10,y-6,GOLD);line(x+10,y-6,x+10,y+7,GOLD);line(x-10,y+7,x+10,y+7,GOLD);}
    else {circle(x,y-2,8,PINK);fill(x-8,y,16,9,PINK);fill(x-10,y+8,20,2,WHITE);}
}
static void resetCard(void) {
    int i;for(i=0;i<CELLS;i++){cell[i].symbol=ri(5);cell[i].rubs=0;cell[i].open=false;}
    revealed=0;prize=0;result=0;active=true;finished=false;
}
static int payout(void) {
    int count[5]={0,0,0,0,0},i,b=0;
    for(i=0;i<CELLS;i++)count[cell[i].symbol]++;
    for(i=0;i<5;i++)if(count[i]>b)b=count[i];
    if(b>=5)return tickets[selected].prize*(5+upgrades[1].level)/5;
    if(b==4)return tickets[selected].prize*2*(5+upgrades[1].level)/5;
    if(b==3)return tickets[selected].prize*(5+upgrades[1].level)/5;
    return 0;
}
static void finishCard(void) {
    prize=payout();active=false;finished=true;played++;
    if(prize){cash+=prize;totalWon+=prize;if(prize>bestWin)bestWin=prize;result=1;}
    else result=2;
    challengeProgress++;
}
static bool buy(int t) {
    if(t<0||t>=TICKET_COUNT||active||cash<tickets[t].cost)return false;
    selected=t;cash-=tickets[t].cost;totalSpent+=tickets[t].cost;resetCard();return true;
}
static void scratch(int i) {
    int need=6-upgrades[0].level;
    if(!active||i<0||i>=CELLS||cell[i].open)return;
    if(cell[i].rubs<need)cell[i].rubs++;
    if(cell[i].rubs>=need){cell[i].open=true;revealed++;if(revealed==CELLS)finishCard();}
}
static void buyUpgrade(int i) {
    int cost;
    if(i<0||i>=UPGRADE_COUNT)return;
    if(upgrades[i].level>=upgrades[i].max)return;
    cost=upgrades[i].cost*(upgrades[i].level+1);
    if(cash<cost)return;
    cash-=cost;totalSpent+=cost;upgrades[i].level++;
}
static void prestige(void) {
    if(cash<1500)return;
    cash=20;totalWon=0;totalSpent=0;played=0;bestWin=0;
    memset(upgrades,0,sizeof(upgrades));
    upgrades[0]=(Upgrade){"STRONG NAIL","LESS RUBBING",35,0,5};
    upgrades[1]=(Upgrade){"LUCKY CHARM","BETTER REWARDS",60,0,5};
    upgrades[2]=(Upgrade){"BIG POCKET","MORE START CASH",80,0,5};
    upgrades[3]=(Upgrade){"DISH SOAP","FASTER WASHING",45,0,5};
    upgrades[4]=(Upgrade){"SCRATCH BOT","AUTO SCRATCH",250,0,1};
    prestigeCount++;jackPoints+=1;selected=0;active=false;finished=false;
}
static void wash(void) {
    washProgress++;
    if(washProgress>=12-upgrades[3].level*2){
        washProgress=0;washReward=10+prestigeCount*2;cash+=washReward;totalWon+=washReward;
        challengeProgress++;
    }
}
static int cellAt(int x,int y) {
    int col,row,left=24,top=51,cw=68,ch=34;
    if(x<left||y<top)return -1;
    col=(x-left)/cw;row=(y-top)/ch;
    if(col>2||row>2||x>=left+(col+1)*cw||y>=top+(row+1)*ch)return -1;
    return row*3+col;
}
static void cardCell(int i,int x,int y) {
    fill(x,y,64,30,C15(3,5,10));fill(x+1,y+1,62,28,cell[i].open?C15(13,15,22):C15(22,24,27));
    if(cell[i].open)symbol(cell[i].symbol,x+32,y+15);
    else {
        int k,n=26-cell[i].rubs*4;
        for(k=0;k<n;k++){int px=x+4+(k*13+i*7)%56,py=y+4+(k*9+i*3)%22;pixel(px,py,C15(28,29,30));}
        txt(x+28,y+12,"?",BLACK,1);
    }
}
static void drawLower(void) {
    int i,x,y;fb=lowerFB;for(i=0;i<SW*SH;i++)lowerFB[i]=BLACK;
    fill(0,0,256,30,PANEL);fill(0,29,256,2,CYAN);
    txt(12,9,"SCRITCHY SCRATCHY",WHITE,2);
    if(screenMode==1){
        txt(18,43,"DISHWASHING",GOLD,2);txt(18,72,"RUB THE SPONGE AREA",WHITE,1);
        fill(25,94,206,55,C15(12,18,25));outline(25,94,206,55,CYAN);
        circle(128,120,20,CYAN);circle(128,120,13,C15(4,10,18));
        fill(25,160,206,19,PANEL);txt(35,166,"WASH PROGRESS",WHITE,1);num(165,165,washProgress,GOLD,1);txt(184,166,"/ 12",WHITE,1);
        return;
    }
    if(!active&&!finished){
        txt(20,49,"CHOOSE A SCRATCH CARD",WHITE,1);
        for(i=0;i<TICKET_COUNT;i++){x=5+i*63;fill(x,80,58,75,tickets[i].color);outline(x,80,58,75,WHITE);txt(x+5,91,tickets[i].name,WHITE,1);txt(x+5,119,"COST",WHITE,1);num(x+5,135,tickets[i].cost,GOLD,1);}
        txt(20,169,"TAP CARD OR PRESS A",CYAN,1);return;
    }
    txt(12,38,tickets[selected].name,GOLD,1);
    txt(126,38,active?"SCRATCH ALL 9":"RESULT",CYAN,1);
    for(i=0;i<CELLS;i++){x=24+(i%3)*68;y=51+(i/3)*34;cardCell(i,x,y);}
    fill(9,158,238,26,PANEL);
    if(active){txt(18,167,"REVEALED",WHITE,1);num(78,166,revealed,GOLD,1);txt(96,167,"/ 9",WHITE,1);if(upgrades[4].level)txt(145,167,"BOT ACTIVE",GREEN,1);}
    else if(result==1){txt(18,167,"YOU WON",GOLD,1);num(80,166,prize,GOLD,1);txt(135,167,"PRESS A",WHITE,1);}
    else {txt(18,167,"NO MATCH",PINK,1);txt(135,167,"PRESS A",WHITE,1);}
}
static void drawStore(void) {
    int i,y=48;fb=upperFB;for(i=0;i<SW*SH;i++)upperFB[i]=BLACK;
    fill(0,0,256,29,PANEL);fill(0,28,256,2,CYAN);txt(12,8,"STORE",GOLD,2);
    txt(150,10,"Y: UPGRADES",WHITE,1);
    fill(9,37,238,30,PANEL);txt(18,44,"CASH",CYAN,1);num(65,43,cash,GOLD,2);
    txt(142,44,"JACK",CYAN,1);num(194,43,jackPoints,WHITE,2);
    for(i=0;i<TICKET_COUNT;i++){
        fill(12,y,232,30,tickets[i].color);outline(12,y,232,30,WHITE);
        txt(21,y+6,tickets[i].name,WHITE,1);txt(110,y+6,"PRICE",WHITE,1);num(151,y+5,tickets[i].cost,GOLD,1);
        txt(190,y+6,"BUY",WHITE,1);y+=34;
    }
    fill(12,184,232,1,CYAN);
    txt(15,174,"B NEXT CARD  A BUY",WHITE,1);
}
static void drawUpgrades(void) {
    int i,y=43,cost;fb=upperFB;for(i=0;i<SW*SH;i++)upperFB[i]=BLACK;
    fill(0,0,256,29,PANEL);fill(0,28,256,2,CYAN);txt(12,8,"UPGRADES",GOLD,2);
    txt(150,10,"Y: STORE",WHITE,1);
    fill(9,34,238,24,PANEL);txt(18,42,"CASH",CYAN,1);num(65,41,cash,GOLD,1);
    for(i=0;i<UPGRADE_COUNT;i++){
        cost=upgrades[i].cost*(upgrades[i].level+1);
        fill(11,y,234,25,PANEL);outline(11,y,234,25,MUTED);
        txt(17,y+3,upgrades[i].name,WHITE,1);txt(17,y+14,upgrades[i].desc,CYAN,1);
        num(174,y+4,upgrades[i].level,GOLD,1);txt(188,y+4,"/",WHITE,1);num(196,y+4,upgrades[i].max,WHITE,1);
        num(210,y+14,cost,GOLD,1);y+=27;
    }
    txt(12,181,"TAP AN UPGRADE TO BUY",WHITE,1);
}
static void drawTop(void) {
    int i; if(help){fb=upperFB;for(i=0;i<SW*SH;i++)upperFB[i]=BLACK;fill(0,0,256,30,PANEL);txt(12,9,"GAME INFO",GOLD,2);txt(12,48,"MATCH 3 SYMBOLS TO WIN",WHITE,1);txt(12,68,"4 MATCHES PAY 2X",CYAN,1);txt(12,88,"5 OR MORE PAY 5X",CYAN,1);txt(12,108,"WASH DISHES FOR EXTRA CASH",WHITE,1);txt(12,128,"REACH 1500 CASH TO PRESTIGE",GOLD,1);txt(12,158,"SELECT TO CLOSE",WHITE,1);return;}
    if(panel==0)drawStore();else drawUpgrades();
    fb=upperFB;
}
static void drawStats(void) {
    int i;fb=upperFB;for(i=0;i<SW*SH;i++)upperFB[i]=BLACK;
    fill(0,0,256,30,PANEL);txt(12,9,"RUN STATS",GOLD,2);
    txt(14,47,"CARDS PLAYED",CYAN,1);num(160,46,played,WHITE,1);
    txt(14,68,"TOTAL WON",CYAN,1);num(160,67,totalWon,WHITE,1);
    txt(14,89,"TOTAL SPENT",CYAN,1);num(160,88,totalSpent,WHITE,1);
    txt(14,110,"BEST WIN",CYAN,1);num(160,109,bestWin,GOLD,1);
    txt(14,131,"PRESTIGE",CYAN,1);num(160,130,prestigeCount,WHITE,1);
    txt(14,152,"CHALLENGE",CYAN,1);num(160,151,challengeProgress,WHITE,1);
    txt(14,177,"SELECT TO RETURN",WHITE,1);
}
static void render(void) {
    drawLower();
    if(screenMode==2)drawStats();else drawTop();
    copyFB(VRAM_A,lowerFB);copyFB(upperVRAM,upperFB);
}
int main(void) {
    touchPosition t;int i;
    videoSetMode(MODE_FB0);vramSetBankA(VRAM_A_LCD);
    videoSetModeSub(MODE_5_2D);vramSetBankC(VRAM_C_SUB_BG);
    {int bg=bgInitSub(3,BgType_Bmp16,BgSize_B16_256x256,0,0);upperVRAM=bgGetGfxPtr(bg);for(i=0;i<256*256;i++)upperVRAM[i]=BLACK;}
    bgUpdate();lcdMainOnBottom();
    rng^=(uint32_t)timerElapsed(0)^(uint32_t)REG_VCOUNT;if(!rng)rng=0x8F31A2D7u;
    render();
    while(1){
        u32 down,held;scanKeys();touchRead(&t);down=keysDown();held=keysHeld();
        if(down&KEY_START){cash=20;totalWon=totalSpent=played=bestWin=0;selected=0;active=finished=false;revealed=0;panel=0;screenMode=0;prestigeCount=jackPoints=0;challengeProgress=0;for(i=0;i<UPGRADE_COUNT;i++)upgrades[i].level=0;}
        if(down&KEY_Y)panel^=1;
        if(down&KEY_SELECT){if(screenMode==2)screenMode=0;else screenMode=2;}
        if(down&KEY_B){if(!active)selected=(selected+1)%TICKET_COUNT;}
        if(down&KEY_A||down&KEY_X){if(screenMode==1){wash();}else if(!active){if(finished)finished=false;else buy(selected);}}
        if(down&KEY_R){if(cash>=1500)prestige();}
        if(down&KEY_L){screenMode=screenMode==1?0:1;washProgress=0;}
        if(held&KEY_TOUCH){
            if(touchDelay>0)touchDelay--;
            else {
                if(screenMode==1){if(t.px>=25&&t.px<231&&t.py>=94&&t.py<150)wash();touchDelay=2;}
                else if(screenMode==0){
                    if(!active&&!finished&&t.py>=80&&t.py<155){int q=t.px/63;if(q>=0&&q<TICKET_COUNT)buy(q);touchDelay=8;}
                    else if(active){int q=cellAt(t.px,t.py);if(q>=0){scratch(q);touchDelay=1;}}
                    else if(finished&&t.py>=158){finished=false;buy(selected);touchDelay=8;}
                    else if(panel==1&&t.py>=43&&t.py<178){int q=(t.py-43)/27;if(q>=0&&q<UPGRADE_COUNT)buyUpgrade(q);touchDelay=8;}
                    else if(panel==0&&t.py>=48&&t.py<184){int q=(t.py-48)/34;if(q>=0&&q<TICKET_COUNT)buy(q);touchDelay=8;}
                }
            }
        }else touchDelay=0;
        if(active&&upgrades[4].level){botTimer++;if(botTimer>18){botTimer=0;for(i=0;i<CELLS;i++)if(!cell[i].open){scratch(i);break;}}}
        if(down&KEY_START)help=false;
        if((frame++&1)==0)render();
        swiWaitForVBlank();
    }
    return 0;
}
