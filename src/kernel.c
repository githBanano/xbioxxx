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
static uint32_t category;
static uint32_t subselected;
static uint32_t ui_tick;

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

/* Xbox 360 Metro dashboard: 16:9 tile grid, horizontal hubs and focused selection. */
static const char *hub_names[8]={"BING","HOME","SOCIAL","TV","GAMES","MUSIC","APPS","SETTINGS"};
static const uint32_t hub_colors[8]={
    0xFFB9B9,0x168A42,0x2389A9,0x7B4D9C,0x4775A5,0xB07832,0x568A63,0x65727A
};
static const char *hub_tiles[8][6]={
    {"SEARCH","TRENDING","WEB","HISTORY","VIDEO","IMAGES"},
    {"SPOTLIGHT","RECENT","QUICK PLAY","FRIENDS","DISCOVER","SETTINGS"},
    {"PROFILE","FRIENDS","MESSAGES","PARTY","ACHIEVEMENTS","ACTIVITY"},
    {"VIDEO LIBRARY","RECENTLY WATCHED","MUSIC VIDEOS","MEDIA APPS","TV","SETTINGS"},
    {"MY GAMES","GAME MARKETPLACE","GAME DEMOS","GAME HISTORY","INSTALLS","STORAGE"},
    {"MUSIC LIBRARY","NOW PLAYING","RADIO","MUSIC APPS","PLAYLISTS","SETTINGS"},
    {"MY APPS","APP MARKETPLACE","INTERNET EXPLORER","YOUTUBE","MEDIA CENTER","SETTINGS"},
    {"SYSTEM","CONSOLE SETTINGS","PROFILE","PREFERENCES","NETWORK","STORAGE"}
};
static uint32_t color(uint32_t c) { return pack_color((uint8_t)(c>>16),(uint8_t)(c>>8),(uint8_t)c); }
static void fill_gradient(int x,int y,int w,int h,uint32_t a,uint32_t b) {
    if(w<=0||h<=0)return;
    for(int yy=0;yy<h;yy++) {
        uint32_t t=(uint32_t)yy*255u/(uint32_t)(h?h:1);
        uint8_t ar=(uint8_t)(a>>16),ag=(uint8_t)(a>>8),ab=(uint8_t)a;
        uint8_t br=(uint8_t)(b>>16),bg=(uint8_t)(b>>8),bb=(uint8_t)b;
        uint8_t r=(uint8_t)((ar*(255u-t)+br*t)/255u);
        uint8_t g=(uint8_t)((ag*(255u-t)+bg*t)/255u);
        uint8_t bl=(uint8_t)((ab*(255u-t)+bb*t)/255u);
        rect(x,y+yy,w,1,pack_color(r,g,bl));
    }
}
static void draw_tile(int x,int y,int w,int h,uint32_t base,const char *label,int active,int big) {
    uint8_t r=(uint8_t)(base>>16),g=(uint8_t)(base>>8),b=(uint8_t)base;
    fill_gradient(x,y,w,h,pack_color(r,g,b),pack_color((uint8_t)(r*3/4),(uint8_t)(g*3/4),(uint8_t)(b*3/4)));
    if(big) {
        /* Geometric tile mark, deliberately vector-drawn for a crisp framebuffer. */
        int cx=x+w/2,cy=y+h/2-8,sz=(w<h?w:h)/7;
        outline(cx-sz,cy-sz,sz*2,sz*2,pack_color(255,255,255),3);
        rect(cx-2,cy-sz-9,4,sz*2+18,pack_color(255,255,255));
        rect(cx-sz-9,cy-2,sz*2+18,4,pack_color(255,255,255));
    } else {
        int mark= w<120?14:20;
        rect(x+16,y+16,mark,mark,pack_color(255,255,255));
        rect(x+20,y+20,mark-8,mark-8,pack_color(r,g,b));
    }
    int scale=big?2:1;
    draw_text(x+16,y+h-32,label,scale,pack_color(255,255,255));
    if(active) {
        outline(x-3,y-3,w+6,h+6,pack_color(255,255,255),3);
        rect(x-3,y-3,w+6,3,pack_color(255,255,255));
    }
}
static void metro_chrome(const char *section) {
    int W=(int)fb.width,H=(int)fb.height;
    rect(0,0,W,H,pack_color(27,29,31));
    draw_text(38,22,"XBOX LIVE",2,pack_color(245,245,245));
    draw_text(40,58,section,3,pack_color(255,255,255));
    /* Profile/status cluster, aligned like the console's top-right account area. */
    int px=W-238;
    rect(px,24,38,38,pack_color(74,100,78));
    rect(px+8,31,22,22,pack_color(175,194,170));
    draw_text(px+48,25,"PLAYER 1",1,pack_color(245,245,245));
    draw_text(px+48,43,"OFFLINE",1,pack_color(150,160,160));
    rect(38,104,W-76,1,pack_color(82,86,88));
    int navx=40;
    for(uint32_t i=0;i<8;i++) {
        int width=(i==7)?88:((i==0)?76:((i==1)?78:82));
        uint32_t c=(i==category)?pack_color(255,255,255):pack_color(153,160,162);
        draw_text(navx,119,hub_names[i],1,c);
        if(i==category) rect(navx,137,width-10,3,pack_color(16,185,75));
        navx+=width+14;
    }
    draw_text(W-190,H-27,"A SELECT   B BACK",1,pack_color(135,145,147));
}
static void dashboard(void) {
    int W=(int)fb.width,H=(int)fb.height;
    metro_chrome(hub_names[category]);
    int left=40,top=164,gap=10;
    int usable=W-left*2;
    int cell=(usable-gap*3)/4;
    if(category==1) {
        /* HOME: one dominant featured tile, secondary live/content tiles. */
        int bigw=cell*2+gap, bigh=(H>650)?260:220;
        draw_tile(left,top,bigw,bigh,0x107C41,"WELCOME TO XBOX LIVE",selected==0,1);
        draw_tile(left+bigw+gap,top,cell,bigh/2-5,0x287DA0,"SPOTLIGHT",selected==1,0);
        draw_tile(left+bigw+gap,top+bigh/2+5,cell,bigh/2-5,0x77518F,"RECENT",selected==2,0);
        int y2=top+bigh+gap;
        int h2=H-y2-70;
        int tw=(usable-gap*2)/3;
        draw_tile(left,y2,tw,h2,0x507C45,"FRIENDS",selected==3,0);
        draw_tile(left+tw+gap,y2,tw,h2,0xA36C32,"GAMES",selected==4,0);
        draw_tile(left+(tw+gap)*2,y2,tw,h2,0x397D89,"APPS",selected==5,0);
    } else {
        const char **labels=hub_tiles[category];
        int tileh=(H>650)?178:145;
        int tilew=(usable-gap*2)/3;
        for(int i=0;i<6;i++) {
            int row=i/3,col=i%3;
            uint32_t base=hub_colors[category];
            uint8_t r=(uint8_t)(base>>16),g=(uint8_t)(base>>8),b=(uint8_t)base;
            uint32_t shade=((i&1)?pack_color((uint8_t)(r*4/5),(uint8_t)(g*4/5),(uint8_t)(b*4/5)):base);
            draw_tile(left+col*(tilew+gap),top+row*(tileh+gap),tilew,tileh,shade,labels[i],selected==(uint32_t)i,0);
        }
    }
    draw_text(40,H-50,"LEFT / RIGHT  CHANGE HUB     UP / DOWN  MOVE     ENTER  OPEN",1,pack_color(155,164,166));
}
static const char *detail_lines[8][4]={
    {"SEARCH THE WEB","Use the local search panel.","Network access is not configured.","Press ESC to return."},
    {"WELCOME BACK, PLAYER 1","Your console profile is stored locally.","Connect services to enable online features.","Press ESC to return."},
    {"PLAYER PROFILE","Gamertag: PLAYER 1   Reputation: --","Friends and messages are local placeholders.","Xbox Live sign-in is not connected."},
    {"VIDEO LIBRARY","Browse media stored on this PC.","A media decoder and storage driver are required.","Press ESC to return."},
    {"MY GAMES","Browse installed PC-compatible games.","Xbox 360 XEX execution is not implemented.","Press ESC to return."},
    {"MUSIC LIBRARY","Browse local audio files.","Audio hardware and codecs are not initialized.","Press ESC to return."},
    {"MY APPLICATIONS","Launch applications built for XBIOXXX.","Application runtime is under development.","Press ESC to return."},
    {"SYSTEM SETTINGS","Display, input, profile and storage settings.","Changes are not yet persisted to disk.","Press ESC to return."}
};
static void panel(const char*t,const char*a,const char*b,const char*c) {
    int W=(int)fb.width,H=(int)fb.height;
    metro_chrome(t);
    draw_text(54,178,a,2,pack_color(255,255,255));
    draw_text(54,236,b,1,pack_color(194,200,201));
    draw_text(54,266,c,1,pack_color(194,200,201));
    rect(54,310,W-108,1,pack_color(78,83,85));
    draw_text(54,340,"ACTIONS",1,pack_color(16,190,75));
    draw_text(54,372,"OPEN",1,pack_color(245,245,245));
    draw_text(54,H-50,"B / ESC  BACK TO DASHBOARD",1,pack_color(150,160,162));
}
static void render_vga(void) {
    vga_clear(0x07); vga_write(1,3,"XBOX 360 METRO - XBIOXXX",0x0A);
    for(int i=0;i<8;i++) {
        char line[24]; int p=0; if((uint32_t)i==category){line[p++]='>';line[p++]=' ';}
        const char *n=hub_names[i];while(*n)line[p++]=*n++;line[p]=0;
        vga_write(4+i,5,line,(uint32_t)i==category?0x0A:0x07);
    }
    vga_write(15,5,"UP/DOWN: TILES  LEFT/RIGHT: HUB  ENTER: OPEN  ESC: BACK",0x08);
}
static void render(void) {
    if(text_mode) { render_vga(); return; }
    if(page==0) { dashboard(); return; }
    const char *t=hub_names[category];
    const char *a=detail_lines[category][0];
    const char *b=detail_lines[category][1];
    const char *c=detail_lines[category][2];
    if(category==1) { a="WELCOME BACK, PLAYER 1"; b="Your profile is ready. Sign-in status: offline."; c="Recent activity and console shortcuts."; }
    if(category==2) { a="PLAYER 1"; b="Friends: 0 online    Messages: 0 unread"; c="Local profile view. Xbox Live is not connected."; }
    if(category==4) { a="MY GAMES"; b="No PC games have been added to this library."; c="Xbox 360 game execution requires a separate compatible runtime."; }
    if(category==7) { a="SYSTEM SETTINGS"; b="Display: automatic    Input: PS/2 keyboard"; c="System build: XBIOXXX development."; }
    panel(t,a,b,c);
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
    if(page) {
        if(sc==0x01u || sc==0x30u) { page=0; render(); }
        else if(sc==0x1Cu) { /* Detail actions remain safe and local in this build. */ render(); }
        return;
    }
    uint32_t oldcat=category, oldsel=selected;
    if(sc==0x4Bu) { category=(category+7u)%8u; selected=0; }
    else if(sc==0x4Du) { category=(category+1u)%8u; selected=0; }
    else if(sc==0x48u) { selected=(selected==0)?5:selected-1; }
    else if(sc==0x50u) { selected=(selected+1u)%6u; }
    else if(sc==0x1Cu) { page=category+1u; subselected=0; render(); return; }
    if(oldcat!=category || oldsel!=selected) { ui_tick++; render(); }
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
