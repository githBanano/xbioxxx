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
static uint32_t category=1;
static uint32_t subselected;
static uint32_t ui_tick;

static inline uint8_t inb(uint16_t p) { uint8_t v; __asm__ volatile("inb %1,%0":"=a"(v):"Nd"(p)); return v; }
static inline void outb(uint16_t p,uint8_t v) { __asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p)); }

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
static void outline(int x,int y,int w,int h,int t,uint32_t c) {
    if(w<=0||h<=0||t<=0)return;
    rect(x,y,w,t,c);
    rect(x,y+h-t,w,t,c);
    rect(x,y,t,h,c);
    rect(x+w-t,y,t,h,c);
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

/* Xbox 360 Metro dashboard: 16:9 tile grid, horizontal hubs and focused selection. */
static const char *hub_names[8]={"BING","HOME","SOCIAL","TV","GAMES","MUSIC","APPS","SETTINGS"};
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

typedef struct {
    const uint8_t *data;
    uint32_t size;
} dashboard_image_t;

#define BOOT_FRAME_MAX 24u
static dashboard_image_t dashboard_images[8];
static dashboard_image_t boot_images[BOOT_FRAME_MAX];
static uint32_t boot_frame_count;

static uint16_t read_le16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}
static uint32_t read_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void load_dashboard_modules(const mb_info_t *info) {
    const uint8_t *base=(const uint8_t*)info;
    uint32_t image_count=0;
    for(uint32_t off=8;off+8<=info->total_size;) {
        const mb_tag_t *tag=(const mb_tag_t*)(base+off);
        if(tag->size<8||off+tag->size>info->total_size) break;
        if(tag->type==MB2_END) break;
        if(tag->type==3u && tag->size>=17u) {
            const uint8_t *p=(const uint8_t*)tag;
            uint32_t start=read_le32(p+8), end=read_le32(p+12);
            const char *name=(const char*)(p+16);
            uint32_t index=8;
            uint32_t boot_index=BOOT_FRAME_MAX;
            if(tag->size>=23u && name[0]=='b'&&name[1]=='o'&&name[2]=='o'&&name[3]=='t' &&
               name[4]>='0'&&name[4]<='9'&&name[5]>='0'&&name[5]<='9') {
                boot_index=(uint32_t)(name[4]-'0')*10u+(uint32_t)(name[5]-'0');
            } else if(name[0]=='b'&&name[1]=='i'&&name[2]=='n'&&name[3]=='g') index=0;
            else if(name[0]=='h'&&name[1]=='o'&&name[2]=='m'&&name[3]=='e') index=1;
            else if(name[0]=='s'&&name[1]=='o'&&name[2]=='c'&&name[3]=='i') index=2;
            else if(name[0]=='v'&&name[1]=='i'&&name[2]=='d'&&name[3]=='e') index=3;
            else if(name[0]=='g'&&name[1]=='a'&&name[2]=='m'&&name[3]=='e') index=4;
            else if(name[0]=='m'&&name[1]=='u'&&name[2]=='s'&&name[3]=='i') index=5;
            else if(name[0]=='a'&&name[1]=='p'&&name[2]=='p'&&name[3]=='s') index=6;
            else if(name[0]=='s'&&name[1]=='e'&&name[2]=='t'&&name[3]=='t') index=7;
            if(end>start && boot_index<BOOT_FRAME_MAX) {
                boot_images[boot_index].data=(const uint8_t*)(uintptr_t)start;
                boot_images[boot_index].size=end-start;
                if(boot_frame_count<=boot_index) boot_frame_count=boot_index+1u;
            } else if(end>start && index<8u) {
                dashboard_images[index].data=(const uint8_t*)(uintptr_t)start;
                dashboard_images[index].size=end-start;
                image_count++;
            }
        }
        off=(off+tag->size+7u)&~7u;
    }
    log("METRO_ASSETS_LOADED=");log_hex(image_count);
    log("BOOT_FRAMES_LOADED=");log_hex(boot_frame_count);
}
static int draw_bmp(const dashboard_image_t *image) {
    if(!image->data || image->size<54u) return 0;
    const uint8_t *b=image->data;
    if(b[0]!='B'||b[1]!='M') return 0;
    uint32_t pixel_offset=read_le32(b+10);
    uint32_t dib_size=read_le32(b+14);
    int32_t sw=(int32_t)read_le32(b+18);
    int32_t sh=(int32_t)read_le32(b+22);
    uint16_t planes=read_le16(b+26), bpp=read_le16(b+28);
    uint32_t compression=read_le32(b+30);
    if(dib_size<40u||sw<=0||sh==0||planes!=1u||
       (bpp!=24u&&bpp!=32u)||compression!=0u) return 0;
    uint32_t height=(uint32_t)(sh<0?-sh:sh);
    uint32_t row_stride=(((uint32_t)sw*(uint32_t)bpp+31u)/32u)*4u;
    if(pixel_offset>image->size || height==0u ||
       row_stride>(image->size-pixel_offset)/height) return 0;
    for(uint32_t y=0;y<fb.height;y++) {
        uint32_t sy=(y*height)/fb.height;
        uint32_t row=(sh>0)?(height-1u-sy):sy;
        const uint8_t *src=b+pixel_offset+row*row_stride;
        for(uint32_t x=0;x<fb.width;x++) {
            uint32_t sx=(x*(uint32_t)sw)/fb.width;
            const uint8_t *px=src+sx*(bpp/8u);
            pixel((int)x,(int)y,pack_color(px[2],px[1],px[0]));
        }
    }
    return 1;
}

static uint16_t pit_counter(void) {
    outb(0x43,0x00);
    uint16_t low=inb(0x40);
    uint16_t high=inb(0x40);
    return (uint16_t)(low|(high<<8));
}
static void pit_delay(uint32_t ticks) {
    uint16_t previous=pit_counter();
    uint32_t elapsed=0;
    for(uint32_t spins=0;elapsed<ticks&&spins<100000000u;spins++) {
        uint16_t current=pit_counter();
        if(current>previous) elapsed++;
        previous=current;
    }
}
static void play_boot_animation(void) {
    if(!have_fb||boot_frame_count==0u) return;
    log("PLAYING_XBOX_BOOT_FRAMES\r\n");
    for(uint32_t i=0;i<boot_frame_count;i++) {
        if(draw_bmp(&boot_images[i])) pit_delay(4u);
    }
    log("BOOT_ANIMATION_COMPLETE\r\n");
}
static void dashboard(void) {
    typedef struct { int x,y,w,h; } focus_box_t;
    static const focus_box_t bing_boxes[]={{307,327,802,85}};
    static const focus_box_t home_boxes[]={
        {224,178,186,132},{224,310,186,132},{224,442,186,132},
        {410,178,468,263},{878,178,182,131},{878,310,182,131},
        {410,441,233,133},{643,441,235,133}
    };
    static const focus_box_t social_boxes[]={
        {213,219,149,101},{213,320,149,101},{213,421,149,101}
    };
    static const focus_box_t video_boxes[]={
        {235,223,147,150},{235,373,147,150},{383,223,308,300},
        {692,223,149,150},{842,223,198,150},{692,374,149,149}
    };
    static const focus_box_t games_boxes[]={
        {258,220,154,151},{258,372,154,150},{413,220,400,302},
        {814,220,200,151},{814,372,200,150}
    };
    static const focus_box_t apps_boxes[]={
        {237,220,154,150},{237,371,154,151},{393,220,299,302},
        {693,220,149,150},{843,220,198,150},{693,371,149,151},{843,371,198,151}
    };
    static const focus_box_t settings_boxes[]={
        {337,220,150,151},{488,220,150,151},{639,220,150,151},{790,220,150,151},
        {337,372,150,151},{488,372,150,151},{639,372,150,151},{790,372,150,151}
    };
    static const uint8_t image_for_hub[8]={0,1,2,3,4,5,6,7};
    const focus_box_t *boxes=home_boxes;
    uint32_t count=8;
    switch(category) {
        case 0: boxes=bing_boxes; count=1; break;
        case 1: boxes=home_boxes; count=8; break;
        case 2: boxes=social_boxes; count=3; break;
        case 3: boxes=video_boxes; count=6; break;
        case 4: boxes=games_boxes; count=5; break;
        case 5: boxes=home_boxes; count=8; break;
        case 6: boxes=apps_boxes; count=7; break;
        case 7: boxes=settings_boxes; count=8; break;
        default: break;
    }
    int W=(int)fb.width,H=(int)fb.height;
    uint32_t image_index=image_for_hub[category];
    if(draw_bmp(&dashboard_images[image_index])) {
        uint32_t choice=selected%count;
        int x=(boxes[choice].x*(int)fb.width)/1280;
        int y=(boxes[choice].y*(int)fb.height)/720;
        int w=(boxes[choice].w*(int)fb.width)/1280;
        int h=(boxes[choice].h*(int)fb.height)/720;
        outline(x,y,w,h,3,pack_color(255,255,255));
    } else {
        rect(0,0,W,H,pack_color(46,48,50));
        draw_text(42,42,"DASHBOARD IMAGE NOT AVAILABLE",2,pack_color(255,255,255));
        draw_text(42,82,"The Metro screenshot asset could not be loaded.",1,pack_color(220,220,220));
        draw_text(42,112,"Rebuild the ISO with tools/fetch_dashboard_assets.sh.",1,pack_color(220,220,220));
    }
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
static int ps2_wait_input(void) {
    for(uint32_t i=0;i<1000000u;i++) if(!(inb(0x64)&2u)) return 1;
    return 0;
}
static int ps2_wait_output(void) {
    for(uint32_t i=0;i<1000000u;i++) if(inb(0x64)&1u) return 1;
    return 0;
}
static void ps2_flush_output(void) {
    for(uint32_t i=0;i<32u && (inb(0x64)&1u);i++) (void)inb(0x60);
}
static int ps2_controller_command(uint8_t command) {
    if(!ps2_wait_input()) return 0;
    outb(0x64,command);
    return 1;
}
static int ps2_keyboard_command(uint8_t command) {
    for(uint32_t attempt=0;attempt<3u;attempt++) {
        if(!ps2_wait_input()) return 0;
        outb(0x60,command);
        if(!ps2_wait_output()) return 0;
        uint8_t response=inb(0x60);
        if(response==0xFAu) return 1;
        if(response!=0xFEu) return 0;
    }
    return 0;
}
static uint8_t read_scancode(void) {
    if(!(inb(0x64)&1u)) return 0;
    uint8_t status=inb(0x64);
    uint8_t code=inb(0x60);
    if(status&0x20u) return 0; /* Ignore auxiliary/mouse bytes. */
    return code;
}
static void keyboard_init(void) {
    ps2_flush_output();
    if(!ps2_controller_command(0xADu)) { log("PS2: controller input timeout\\r\\n"); return; }
    ps2_flush_output();
    if(!ps2_controller_command(0x20u) || !ps2_wait_output()) {
        log("PS2: controller configuration unavailable\\r\\n");
        return;
    }
    uint8_t config=inb(0x60);
    config=(uint8_t)((config|0x41u)&~0x30u); /* Enable first port + Set-1 translation; disable second port. */
    if(!ps2_controller_command(0x60u) || !ps2_wait_input()) return;
    outb(0x60,config);
    if(!ps2_controller_command(0xAEu)) return;
    (void)ps2_keyboard_command(0xF5u); /* Disable scanning while configuring. */
    (void)ps2_keyboard_command(0xF0u);
    (void)ps2_keyboard_command(0x01u); /* Set-1 scancodes. */
    if(ps2_keyboard_command(0xF4u)) log("PS2_KEYBOARD_READY\\r\\n");
    else log("PS2 keyboard not detected; USB legacy emulation may be required\\r\\n");
}
static uint32_t hub_item_count(void) {
    static const uint8_t counts[8]={1,8,3,6,5,8,7,8};
    return counts[category<8u?category:1u];
}
static void handle_key(uint8_t sc) {
    if(sc&0x80u)return;
    if(page) {
        if(sc==0x01u || sc==0x30u) { page=0; render(); }
        else if(sc==0x1Cu) { render(); }
        return;
    }
    uint32_t oldcat=category, oldsel=selected;
    if(sc==0x4Bu) { category=(category+7u)%8u; selected=0; }
    else if(sc==0x4Du) { category=(category+1u)%8u; selected=0; }
    else if(sc==0x48u) { uint32_t n=hub_item_count(); selected=(selected==0)?n-1u:selected-1u; }
    else if(sc==0x50u) { selected=(selected+1u)%hub_item_count(); }
    else if(sc==0x1Cu) { page=category+1u; subselected=selected; render(); return; }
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
        log("ORIGINAL_BOOT_ANIMATION: frame sequence follows\r\n");
    } else {
        log("WARNING: usable RGB framebuffer missing; using VGA fallback\r\n");
        fallback_screen();
    }
    load_dashboard_modules(info);
    play_boot_animation();
    render();log("DASHBOARD_READY\r\n");
    keyboard_init();log("KEYBOARD_READY\r\n");log("KEYBOARD_INIT_COMPLETE\\r\\n");
    for(;;) { uint8_t sc=read_scancode(); if(sc)handle_key(sc); else __asm__ volatile("pause"); }
}
