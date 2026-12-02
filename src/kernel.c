#include <stdint.h>
#include <stddef.h>

#define MB2_MAGIC 0x36d76289u
#define MB2_END 0u
#define MB2_FB 8u

typedef struct { uint32_t type, size; } __attribute__((packed)) mb_tag_t;
typedef struct {
    mb_tag_t tag; uint64_t address; uint32_t pitch, width, height;
    uint8_t bpp, framebuffer_type; uint16_t reserved;
} __attribute__((packed)) mb_fb_tag_t;
typedef struct { uint32_t total_size, reserved; } __attribute__((packed)) mb_info_t;
typedef struct { volatile uint32_t *pixels; uint32_t width, height, pitch; } framebuffer_t;

static framebuffer_t fb;
static uint32_t selected = 0;
static uint32_t page = 0;

static inline uint32_t rgb(uint8_t r,uint8_t g,uint8_t b){return ((uint32_t)r<<16)|((uint32_t)g<<8)|b;}
static inline uint8_t inb(uint16_t p){uint8_t v;__asm__ volatile("inb %1,%0":"=a"(v):"Nd"(p));return v;}
static inline void outb(uint16_t p,uint8_t v){__asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p));}
static void pixel(int x,int y,uint32_t c){if(x<0||y<0||(uint32_t)x>=fb.width||(uint32_t)y>=fb.height)return;fb.pixels[(uint32_t)y*(fb.pitch/4u)+(uint32_t)x]=c;}
static void rect(int x,int y,int w,int h,uint32_t c){if(w<=0||h<=0)return;for(int yy=y;yy<y+h;yy++)for(int xx=x;xx<x+w;xx++)pixel(xx,yy,c);}
static void outline(int x,int y,int w,int h,uint32_t c,int t){rect(x,y,w,t,c);rect(x,y+h-t,w,t,c);rect(x,y,t,h,c);rect(x+w-t,y,t,h,c);}

static const uint8_t font[128][5]={
[0]={0,0,0,0,0},
['A']={0x7e,0x11,0x11,0x11,0x7e},['B']={0x7f,0x49,0x49,0x49,0x36},['C']={0x3e,0x41,0x41,0x41,0x22},
['D']={0x7f,0x41,0x41,0x22,0x1c},['E']={0x7f,0x49,0x49,0x49,0x41},['F']={0x7f,0x09,0x09,0x09,0x01},
['G']={0x3e,0x41,0x49,0x49,0x7a},['H']={0x7f,0x08,0x08,0x08,0x7f},['I']={0,0x41,0x7f,0x41,0},
['J']={0x20,0x40,0x41,0x3f,1},['K']={0x7f,8,0x14,0x22,0x41},['L']={0x7f,0x40,0x40,0x40,0x40},
['M']={0x7f,2,0x0c,2,0x7f},['N']={0x7f,4,8,0x10,0x7f},['O']={0x3e,0x41,0x41,0x41,0x3e},
['P']={0x7f,9,9,9,6},['Q']={0x3e,0x41,0x51,0x21,0x5e},['R']={0x7f,9,0x19,0x29,0x46},
['S']={0x46,0x49,0x49,0x49,0x31},['T']={1,1,0x7f,1,1},['U']={0x3f,0x40,0x40,0x40,0x3f},
['V']={0x1f,0x20,0x40,0x20,0x1f},['W']={0x3f,0x40,0x30,0x40,0x3f},['X']={0x63,0x14,8,0x14,0x63},
['Y']={7,8,0x70,8,7},['Z']={0x61,0x51,0x49,0x45,0x43},
['0']={0x3e,0x51,0x49,0x45,0x3e},['1']={0,0x42,0x7f,0x40,0},['2']={0x42,0x61,0x51,0x49,0x46},
['3']={0x21,0x41,0x45,0x4b,0x31},['4']={0x18,0x14,0x12,0x7f,0x10},['5']={0x27,0x45,0x45,0x45,0x39},
['6']={0x3c,0x4a,0x49,0x49,0x30},['7']={1,0x71,9,5,3},['8']={0x36,0x49,0x49,0x49,0x36},
['9']={6,0x49,0x49,0x29,0x1e},[':']={0,0x36,0x36,0,0},['-']={8,8,8,8,8},['.']={0,0x60,0x60,0,0}
};
static void text(int x,int y,const char*s,int scale,uint32_t c){while(*s){uint8_t ch=(uint8_t)*s++;if(ch>='a'&&ch<='z')ch-=32;if(ch<128)for(int col=0;col<5;col++)for(int row=0;row<7;row++)if((font[ch][col]>>row)&1u)rect(x+col*scale,y+row*scale,scale,scale,c);x+=6*scale;}}
static void tile(int x,int y,int w,int h,uint32_t c,const char*label,int active){rect(x,y,w,h,c);if(active)outline(x-3,y-3,w+6,h+6,rgb(255,255,255),4);text(x+18,y+h-40,label,2,rgb(255,255,255));}
static int tile_x[7],tile_y[7],tile_w,tile_h;

static void header(const char*name){rect(0,0,(int)fb.width,(int)fb.height,rgb(22,25,27));text(48,32,"XBOX 360",4,rgb(245,245,245));text(50,88,name,2,rgb(170,178,180));rect(50,122,(int)fb.width-100,2,rgb(76,82,84));}
static void dashboard(void){
 header("DASHBOARD");
 int m=52,g=14;tile_w=((int)fb.width-2*m-3*g)/4;tile_h=166;
 tile_x[0]=m;tile_y[0]=156;tile_x[1]=m+tile_w*2+g;tile_y[1]=156;tile_x[2]=m+tile_w*3+2*g;tile_y[2]=156;
 tile_x[3]=m;tile_y[3]=336;tile_x[4]=m+tile_w+g;tile_y[4]=336;tile_x[5]=m+(tile_w+g)*2;tile_y[5]=336;tile_x[6]=m+(tile_w+g)*3;tile_y[6]=336;
 tile(tile_x[0],tile_y[0],tile_w*2+g,tile_h,rgb(16,124,16),"HOME",selected==0);
 tile(tile_x[1],tile_y[1],tile_w,tile_h,rgb(42,139,174),"SOCIAL",selected==1);
 tile(tile_x[2],tile_y[2],tile_w,tile_h,rgb(102,74,145),"GAMES",selected==2);
 tile(tile_x[3],tile_y[3],tile_w,tile_h,rgb(89,112,52),"VIDEO",selected==3);
 tile(tile_x[4],tile_y[4],tile_w,tile_h,rgb(153,91,45),"MUSIC",selected==4);
 tile(tile_x[5],tile_y[5],tile_w,tile_h,rgb(55,112,126),"APPS",selected==5);
 tile(tile_x[6],tile_y[6],tile_w,tile_h,rgb(75,91,105),"SETTINGS",selected==6);
 text(52,(int)fb.height-50,"ARROWS NAVIGATE  ENTER SELECT  ESC BACK",1,rgb(190,198,200));
}
static void panel(const char*title,const char*line1,const char*line2,const char*line3){
 header(title);text(64,190,line1,2,rgb(245,245,245));text(64,244,line2,1,rgb(185,193,195));text(64,274,line3,1,rgb(185,193,195));
 rect(64,340,(int)fb.width-128,2,rgb(76,82,84));text(64,370,"PRESS ESC TO RETURN TO DASHBOARD",1,rgb(16,180,70));
}
static void draw(void){
 if(page==0){dashboard();return;}
 if(page==1)panel("SOCIAL","PROFILE AND FRIENDS","Local profile service is not implemented yet.","Network and account services are planned for later builds.");
 else if(page==2)panel("GAMES","GAME LIBRARY","No games installed.","This clean-room PC OS does not run Xbox 360 game binaries.");
 else if(page==3)panel("VIDEO","VIDEO PLAYER","Media playback service is not available yet.","Storage and audio/video drivers are under development.");
 else if(page==4)panel("MUSIC","MUSIC PLAYER","Audio service is not available yet.","Audio hardware support is planned.");
 else if(page==5)panel("APPLICATIONS","APPLICATION HUB","No applications installed.","The application runtime is under development.");
 else panel("SYSTEM SETTINGS","SYSTEM INFORMATION","XBOX 360 OS FOR PC - DEVELOPMENT BUILD","Boot mode: Multiboot2 | Display: framebuffer | Input: PS/2 keyboard");
}
static uint8_t read_scancode(void){
 if(!(inb(0x64)&1u))return 0;
 return inb(0x60);
}
static void keyboard_init(void){
 /* Enable the first PS/2 port and keyboard scanning when a legacy controller exists. */
 for(uint32_t i=0;i<100000u && (inb(0x64)&2u);i++){}
 outb(0x64,0xAE);
 for(uint32_t i=0;i<100000u && (inb(0x64)&2u);i++){}
 outb(0x60,0xF4);
}
static void handle_key(uint8_t sc){
 if(sc&0x80u)return;
 if(page){if(sc==0x01u){page=0;draw();}return;}
 uint32_t old=selected;
 if(sc==0x48u){if(selected>=3)selected-=3;}
 else if(sc==0x50u){if(selected<3)selected=(selected==2)?6:selected+3;}
 else if(sc==0x4Bu){if(selected==0)selected=2;else if(selected>0)selected--;}
 else if(sc==0x4Du){if(selected==2)selected=0;else if(selected<6)selected++;}
 else if(sc==0x1Cu){page=selected+1;draw();return;}
 else if(sc==0x01u){return;}
 if(old!=selected)draw();
}
void kernel_main(uint32_t magic,const mb_info_t*info){
 if(magic!=MB2_MAGIC||!info)for(;;)__asm__ volatile("hlt");
 const uint8_t*base=(const uint8_t*)info;uint32_t total=info->total_size;
 for(uint32_t off=8;off+sizeof(mb_tag_t)<=total;){
  const mb_tag_t*tag=(const mb_tag_t*)(base+off);
  if(tag->type==MB2_END)break;
  if(tag->type==MB2_FB&&tag->size>=sizeof(mb_fb_tag_t)){
   const mb_fb_tag_t*v=(const mb_fb_tag_t*)tag;
   if(v->framebuffer_type==1&&v->bpp==32){
    fb.pixels=(volatile uint32_t*)(uintptr_t)v->address;fb.width=v->width;fb.height=v->height;fb.pitch=v->pitch;
    draw();keyboard_init();
    for(;;){uint8_t sc=read_scancode();if(sc)handle_key(sc);else __asm__ volatile("pause");}
   }
  }
  if(tag->size<8)break;
  off=(off+tag->size+7u)&~7u;
 }
 for(;;)__asm__ volatile("hlt");
}
