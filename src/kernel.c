#include <stdint.h>
#include <stddef.h>

#define MB2_MAGIC 0x36d76289u
#define MB2_END 0u
#define MB2_FB 8u
#define VGA_TEXT ((volatile uint16_t*)0xB8000)
#define WHITE 0xFFFFFFu
#define GREEN 0x16B84Eu

typedef struct { uint32_t type, size; } __attribute__((packed)) mb_tag_t;
typedef struct {
    mb_tag_t tag;
    uint64_t address;
    uint32_t pitch, width, height;
    uint8_t bpp, framebuffer_type;
    uint16_t reserved;
    uint8_t red_pos, red_size, green_pos, green_size, blue_pos, blue_size;
} __attribute__((packed)) mb_fb_tag_t;
typedef struct { uint32_t total_size, reserved; } __attribute__((packed)) mb_info_t;
typedef struct {
    volatile uint32_t *pixels;
    uint32_t width, height, pitch;
    uint8_t rp, rs, gp, gs, bp, bs;
} framebuffer_t;

static framebuffer_t fb;
/* PAE page tables: identity-map the first GiB and map high VRAM at 0xE0000000. */
static uint64_t pae_pdpt[4] __attribute__((aligned(32)));
static uint64_t pae_identity_pd[512] __attribute__((aligned(4096)));
static uint64_t pae_framebuffer_pd[512] __attribute__((aligned(4096)));
static int have_fb;
static int text_mode = 1;
static uint32_t selected;
static uint32_t page;

static inline uint8_t inb(uint16_t p) { uint8_t v; __asm__ volatile("inb %1,%0":"=a"(v):"Nd"(p)); return v; }
static inline void outb(uint16_t p,uint8_t v) { __asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p)); }
static void wait_short(void) { for (volatile uint32_t i=0;i<40000;i++) __asm__ volatile("pause"); }

static void serial_init(void) {
    outb(0x3F9,0x00); outb(0x3FB,0x80); outb(0x3F8,0x01);
    outb(0x3F9,0x00); outb(0x3FB,0x03); outb(0x3FA,0xC7); outb(0x3FC,0x0B);
}
static void serial_char(char c) {
    for (uint32_t i=0;i<1000000u && !(inb(0x3FD)&0x20u);i++) {}
    outb(0x3F8,(uint8_t)c);
}
static void log(const char *s) { while(*s) serial_char(*s++); }
static void log_hex(uint32_t n) {
    static const char h[]="0123456789ABCDEF";
    for(int i=7;i>=0;i--) serial_char(h[(n>>(i*4))&15]);
    serial_char('\r'); serial_char('\n');
}

static uint32_t pack_color(uint8_t r,uint8_t g,uint8_t b) {
    uint32_t rr=fb.rs ? (((uint32_t)r*((1u<<fb.rs)-1u)/255u)<<fb.rp) : ((uint32_t)r<<16);
    uint32_t gg=fb.gs ? (((uint32_t)g*((1u<<fb.gs)-1u)/255u)<<fb.gp) : ((uint32_t)g<<8);
    uint32_t bb=fb.bs ? (((uint32_t)b*((1u<<fb.bs)-1u)/255u)<<fb.bp) : (uint32_t)b;
    return rr|gg|bb;
}
static void pixel(int x,int y,uint32_t c) {
    if(!have_fb || x<0 || y<0 || (uint32_t)x>=fb.width || (uint32_t)y>=fb.height) return;
    fb.pixels[(uint32_t)y*(fb.pitch/4u)+(uint32_t)x]=c;
}
static void rect(int x,int y,int w,int h,uint32_t c) {
    if(w<=0||h<=0)return;
    for(int yy=y;yy<y+h;yy++) for(int xx=x;xx<x+w;xx++) pixel(xx,yy,c);
}
static void outline(int x,int y,int w,int h,uint32_t c,int t) {
    rect(x,y,w,t,c); rect(x,y+h-t,w,t,c); rect(x,y,t,h,c); rect(x+w-t,y,t,h,c);
}
static const uint8_t font[128][5]={
[0]={0,0,0,0,0},
['A']={0x7e,0x11,0x11,0x11,0x7e},['B']={0x7f,0x49,0x49,0x49,0x36},['C']={0x3e,0x41,0x41,0x41,0x22},
['D']={0x7f,0x41,0x41,0x22,0x1c},['E']={0x7f,0x49,0x49,0x49,0x41},['F']={0x7f,9,9,9,1},
['G']={0x3e,0x41,0x49,0x49,0x7a},['H']={0x7f,8,8,8,0x7f},['I']={0,0x41,0x7f,0x41,0},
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
static void draw_text(int x,int y,const char*s,int scale,uint32_t c) {
    while(*s) { uint8_t ch=(uint8_t)*s++; if(ch>='a'&&ch<='z')ch-=32;
        if(ch<128) for(int col=0;col<5;col++) for(int row=0;row<7;row++)
            if((font[ch][col]>>row)&1u) rect(x+col*scale,y+row*scale,scale,scale,c);
        x+=6*scale;
    }
}
static void vga_clear(uint8_t attr) {
    for(int i=0;i<80*25;i++) VGA_TEXT[i]=(uint16_t)(' '|((uint16_t)attr<<8));
}
static void vga_write(int row,int col,const char*s,uint8_t attr) {
    while(*s && row<25 && col<80) VGA_TEXT[row*80+col++]=(uint16_t)((uint8_t)*s++|((uint16_t)attr<<8));
}
static void fallback_screen(void) {
    text_mode=1; vga_clear(0x07);
    vga_write(2,27,"XBOX 360 OS FOR PC",0x0A);
    vga_write(5,4,"The graphics framebuffer was not provided by the bootloader.",0x0F);
    vga_write(7,4,"The kernel is alive in VGA text fallback mode.",0x0F);
    vga_write(10,4,"Try booting with GRUB graphics enabled or use a compatible VM.",0x0E);
    vga_write(13,4,"Arrow keys: navigate   Enter: open   Esc: back",0x07);
    vga_write(22,4,"Framebuffer unavailable - safe fallback, not a kernel hang.",0x08);
}
static void header(const char*name) {
    rect(0,0,(int)fb.width,(int)fb.height,pack_color(22,25,27));
    draw_text(48,32,"XBOX 360",4,pack_color(245,245,245));
    draw_text(50,88,name,2,pack_color(170,178,180));
    rect(50,122,(int)fb.width-100,2,pack_color(76,82,84));
}
static void splash(void) {
    if(text_mode) {
        vga_clear(0x00); vga_write(8,29,"XBOX 360",0x0A);
        vga_write(11,26,"STARTING SYSTEM...",0x07);
        wait_short(); return;
    }
    rect(0,0,(int)fb.width,(int)fb.height,pack_color(18,20,22));
    int cx=(int)fb.width/2, cy=(int)fb.height/2-45;
    for(int r=74;r>=58;r-=5) {
        for(int y=-r;y<=r;y++) for(int x=-r;x<=r;x++) {
            int d=x*x+y*y;
            if(d<=r*r && d>=(r-3)*(r-3)) pixel(cx+x,cy+y,pack_color(70,190,105));
        }
    }
    for(int i=-38;i<=38;i++) {
        for(int t=-5;t<=5;t++) {
            pixel(cx+i,cy+i+t,pack_color(245,245,245));
            pixel(cx+i,cy-i+t,pack_color(245,245,245));
        }
    }
    draw_text(cx-102,cy+100,"XBOX 360",4,pack_color(245,245,245));
    draw_text(cx-66,cy+148,"STARTING",2,pack_color(150,160,160));
    rect(cx-120,cy+190,240,5,pack_color(65,75,75));
    for(int i=0;i<240;i+=4) { rect(cx-120,cy+190,i,5,pack_color(35,190,85)); wait_short(); }
    for(int i=0;i<5;i++) wait_short();
}
static int tile_x[7],tile_y[7],tile_w,tile_h;
static void tile(int x,int y,int w,int h,uint32_t c,const char*label,int active) {
    rect(x,y,w,h,c); if(active)outline(x-3,y-3,w+6,h+6,pack_color(255,255,255),4);
    draw_text(x+18,y+h-40,label,2,pack_color(255,255,255));
}
static void dashboard(void) {
    header("HOME");
    draw_text(52,142,"XBOX LIVE     SOCIAL     GAMES     APPS     SETTINGS",1,pack_color(165,178,180));
    draw_text((int)fb.width-260,32,"LOCAL PROFILE",1,pack_color(110,205,140));
    int m=52,g=14; tile_w=((int)fb.width-2*m-3*g)/4; tile_h=166;
    tile_x[0]=m;tile_y[0]=156;tile_x[1]=m+tile_w*2+g;tile_y[1]=156;tile_x[2]=m+tile_w*3+2*g;tile_y[2]=156;
    tile_x[3]=m;tile_y[3]=336;tile_x[4]=m+tile_w+g;tile_y[4]=336;tile_x[5]=m+(tile_w+g)*2;tile_y[5]=336;tile_x[6]=m+(tile_w+g)*3;tile_y[6]=336;
    tile(tile_x[0],tile_y[0],tile_w*2+g,tile_h,pack_color(16,124,45),"HOME",selected==0);
    tile(tile_x[1],tile_y[1],tile_w,tile_h,pack_color(42,139,174),"SOCIAL",selected==1);
    tile(tile_x[2],tile_y[2],tile_w,tile_h,pack_color(102,74,145),"GAMES",selected==2);
    tile(tile_x[3],tile_y[3],tile_w,tile_h,pack_color(89,112,52),"VIDEO",selected==3);
    tile(tile_x[4],tile_y[4],tile_w,tile_h,pack_color(153,91,45),"MUSIC",selected==4);
    tile(tile_x[5],tile_y[5],tile_w,tile_h,pack_color(55,112,126),"APPS",selected==5);
    tile(tile_x[6],tile_y[6],tile_w,tile_h,pack_color(75,91,105),"SETTINGS",selected==6);
    draw_text(52,(int)fb.height-82,"WELCOME TO YOUR XBOX 360 EXPERIENCE",2,pack_color(235,240,240));
    draw_text(52,(int)fb.height-48,"ARROWS NAVIGATE   ENTER OPEN   ESC BACK",1,pack_color(150,165,168));
    rect((int)fb.width-210,(int)fb.height-58,158,2,pack_color(50,190,95));
}
static void panel(const char*t,const char*a,const char*b,const char*c) {
    header(t); draw_text(64,190,a,2,pack_color(245,245,245));
    draw_text(64,244,b,1,pack_color(185,193,195)); draw_text(64,274,c,1,pack_color(185,193,195));
    rect(64,340,(int)fb.width-128,2,pack_color(76,82,84));
    draw_text(64,370,"PRESS ESC TO RETURN TO DASHBOARD",1,pack_color(16,180,70));
}
static void render_vga(void) {
    vga_clear(0x07); vga_write(1,3,"XBOX 360 OS FOR PC - DASHBOARD",0x0A);
    const char*names[7]={"HOME","SOCIAL","GAMES","VIDEO","MUSIC","APPLICATIONS","SETTINGS"};
    for(int i=0;i<7;i++) {
        char line[32]; int p=0; if((uint32_t)i==selected) {line[p++]='>';line[p++]=' ';}
        const char*s=names[i]; while(*s)line[p++]=*s++;line[p]=0;
        vga_write(4+i*2,8,line,(uint32_t)i==selected?0x0A:0x07);
    }
    vga_write(22,3,"ARROWS: NAVIGATE | ENTER: SELECT | ESC: BACK",0x08);
}
static void render(void) {
    if(text_mode) { render_vga(); return; }
    if(page==0) { dashboard(); return; }
    if(page==1)panel("SOCIAL","PLAYER PROFILE","GAMERTAG: PLAYER 1     STATUS: OFFLINE","Friends, messages and online presence require network services.");
    else if(page==2)panel("GAMES","MY GAMES","YOUR GAME LIBRARY","Game launching will require a native PC game runtime and installed titles.");
    else if(page==3)panel("VIDEO","VIDEO","VIDEO LIBRARY","Media playback needs storage and graphics/audio decoder drivers.");
    else if(page==4)panel("MUSIC","MUSIC","MUSIC LIBRARY","Audio output and media decoding are planned system services.");
    else if(page==5)panel("APPS","APPLICATIONS","APPLICATION HUB","The app catalog and application runtime are not available in this build.");
    else panel("SETTINGS","SYSTEM SETTINGS","CONSOLE: XBIOXXX PC     BUILD: DEVELOPMENT","DISPLAY: FRAMEBUFFER     INPUT: PS/2 KEYBOARD");
}
static uint8_t read_scancode(void) { if(!(inb(0x64)&1u))return 0; return inb(0x60); }
static void keyboard_init(void) {
    for(uint32_t i=0;i<100000u&&(inb(0x64)&2u);i++){}
    outb(0x64,0xAE);
    for(uint32_t i=0;i<100000u&&(inb(0x64)&2u);i++){}
    outb(0x60,0xF4);
    for(uint32_t i=0;i<100000u&&(inb(0x64)&1u);i++)(void)inb(0x60);
}
static void handle_key(uint8_t sc) {
    if(sc&0x80u)return;
    if(page) { if(sc==0x01u){page=0;render();} return; }
    uint32_t old=selected;
    if(sc==0x48u){if(selected>=3)selected-=3;}
    else if(sc==0x50u){if(selected<3)selected=(selected==2)?6:selected+3;}
    else if(sc==0x4Bu){if(selected==0)selected=2;else if(selected>0)selected--;}
    else if(sc==0x4Du){if(selected==2)selected=0;else if(selected<6)selected++;}
    else if(sc==0x1Cu){page=selected+1;render();return;}
    if(old!=selected)render();
}
static int map_framebuffer_pae(uint64_t physical, uint64_t bytes, uint32_t *virtual_address) {
    const uint64_t page_size = 0x200000ull;
    const uint64_t page_mask = ~(page_size - 1ull);
    uint64_t aligned = physical & page_mask;
    uint64_t offset = physical - aligned;
    uint64_t span = (offset + bytes + page_size - 1ull) / page_size;
    if (physical >= (1ull << 52) || bytes == 0 || span > 256ull) return 0;

    for (uint32_t i = 0; i < 512; ++i) {
        pae_identity_pd[i] = ((uint64_t)i * page_size) | 0x83ull;
        pae_framebuffer_pd[i] = 0;
    }
    pae_pdpt[0] = ((uint64_t)(uintptr_t)pae_identity_pd) | 1ull;
    pae_pdpt[1] = 0;
    pae_pdpt[2] = 0;
    pae_pdpt[3] = ((uint64_t)(uintptr_t)pae_framebuffer_pd) | 1ull;

    for (uint64_t i = 0; i < span; ++i) {
        uint64_t frame = aligned + i * page_size;
        pae_framebuffer_pd[256u + (uint32_t)i] = (frame & 0x000FFFFFFFE00000ull) | 0x83ull;
    }

    uint32_t cr4, cr0;
    __asm__ volatile("mov %%cr4, %0" : "=r"(cr4));
    cr4 |= (1u << 5) | (1u << 4); /* CR4.PAE | CR4.PSE for 2 MiB pages */
    __asm__ volatile("mov %0, %%cr4" : : "r"(cr4) : "memory");
    uint32_t pdpt_address = (uint32_t)(uintptr_t)pae_pdpt;
    __asm__ volatile("mov %0, %%cr3" : : "r"(pdpt_address) : "memory");
    __asm__ volatile("mov %%cr0, %0" : "=r"(cr0));
    cr0 |= (1u << 31); /* CR0.PG */
    __asm__ volatile("mov %0, %%cr0" : : "r"(cr0) : "memory");

    *virtual_address = 0xE0000000u + (uint32_t)offset;
    return 1;
}

static int setup_framebuffer(const mb_info_t*info) {
    const uint8_t*base=(const uint8_t*)info; uint32_t total=info->total_size;
    if(total<16||total>16u*1024u*1024u)return 0;
    for(uint32_t off=8;off+8<=total;) {
        const mb_tag_t*tag=(const mb_tag_t*)(base+off);
        if(tag->size<8||off+tag->size>total)return 0;
        if(tag->type==MB2_END)break;
        if(tag->type==MB2_FB&&tag->size>=sizeof(mb_fb_tag_t)) {
            const mb_fb_tag_t*v=(const mb_fb_tag_t*)tag;
            if(v->framebuffer_type==1&&v->bpp==32&&v->width>=640&&v->height>=400&&
               v->pitch>=v->width*4u) {
                uint64_t bytes=(uint64_t)v->pitch*(uint64_t)v->height;
                uint32_t virtual_address;
                if(!map_framebuffer_pae(v->address,bytes,&virtual_address)) {
                    log("ERROR: framebuffer physical range cannot be mapped with PAE\\r\\n");
                    return 0;
                }
                fb.pixels=(volatile uint32_t*)(uintptr_t)virtual_address;
                fb.width=v->width;fb.height=v->height;fb.pitch=v->pitch;
                fb.rp=v->red_pos;fb.rs=v->red_size;fb.gp=v->green_pos;fb.gs=v->green_size;fb.bp=v->blue_pos;fb.bs=v->blue_size;
                have_fb=1;text_mode=0;return 1;
            }
        }
        off=(off+tag->size+7u)&~7u;
    }
    return 0;
}
void kernel_main(uint32_t magic,const mb_info_t*info) {
    serial_init(); log("XBIOXXX: kernel entry\r\n");
    if(magic!=MB2_MAGIC||!info) {
        log("ERROR: invalid Multiboot2 handoff magic or info pointer\r\n");
        fallback_screen(); for(;;)__asm__ volatile("hlt");
    }
    log("Multiboot2 handoff OK\r\n");
    if(setup_framebuffer(info)) {
        log("Framebuffer accepted, width=");log_hex(fb.width);
        log("height=");log_hex(fb.height);
        splash();log("INTRO_DONE\r\n");
    } else {
        log("WARNING: usable RGB framebuffer missing; using VGA fallback\r\n");
        fallback_screen();
    }
    render();log("DASHBOARD_READY\r\n");
    keyboard_init();log("KEYBOARD_READY\r\n");
    for(;;) { uint8_t sc=read_scancode(); if(sc)handle_key(sc); else __asm__ volatile("pause"); }
}
