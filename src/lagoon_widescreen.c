/* Presentation-only expansion. The $01:8311 map resolver is reproduced as
 * read-only host lookups, never by moving the guest camera or replaying DMA.
 * No ROM data, graphics, or generated guest code belongs in this source. */
#include "lagoon_widescreen.h"
#include "lagoon_wide_raster.h"
#include "lagoon_wide_entities.h"
#include "lagoon_wide_spell3.h"
#include "lagoon_menu_presentation.h"
#include "lagoon_area_card.h"
#include "lagoon_state.h"
#include "lagoon_scene_renderer.h"
#include "lagoon_transition_present.h"
#include "lagoon_zoom_placement.h"
#include "lagoon_zoom_transition77.h"
#include "lagoon_boss_hud.h"
#include "common_rtl.h"
#include "config.h"
#include "widescreen.h"
#include "snes/ppu.h"
#include "snes/ws_shadow.h"
#include "snes/interp_bridge.h"
#include "lagoon_easter_egg.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static double s_aspect = 16.0 / 9.0; /* 0 means drawable aspect */
static unsigned s_zoom=100;
static int s_was_active;
static int s_native_fallback;
static int s_present_fallback;
static int s_outdoor_frame;
static int s_outdoor_present;
/* Read-only presentation diagnostics: distinguish an explicit UI fallback from
 * a field whose replayed raster never matched its final-state world policy. */
static unsigned s_native_fallback_reasons;
static unsigned s_raster_calls,s_raster_not_outdoor,s_raster_not_ready,s_raster_scroll_refused;
static unsigned s_first_raster_scroll[4],s_last_raster_scroll[4];
static LagoonWideRasterRow s_rows[224];
static uint8_t s_row_known[224];
static unsigned s_extent_width,s_extent_height;
static LagoonWideSceneGate s_scene_gate;
static unsigned s_room_key;
static unsigned s_completed_frame;
/* Static audited rooms share BG1/2 character space [0,$4000) words. Once
 * witnessed during ordinary field play, text may overlay that same scenery.
 * An inventory replacing either map or graphics cannot borrow this authority. */
static uint16_t s_world_chars[0x4000];
static unsigned s_world_char_key;
static uint8_t s_world_char_used[1024];
static int s_world_chars_ready;
static int s_initial_world_authority;
static int s_incoming_mosaic_frame,s_present_incoming_mosaic;
static LagoonWideBackground s_background;
static LagoonWideTorches s_torches;
static uint64_t s_state_generation;
static uint64_t s_seen_load_generation;
static int s_using_retained;
static unsigned s_retained_invalidation_kind,s_retained_invalidation_address;
static LagoonWideParallaxQueue s_parallax_queue;
static struct {
  LagoonWideRetainedMap map;
  LagoonWideTorches torches;
  LagoonWideParallaxPacket parallax;
  uint16_t characters[0x4000];
  uint16_t tilemaps[0x1000];
  uint8_t used[1024];
  uint64_t generation;
  unsigned room,width,height,bg_source,camera[4];
  uint8_t descriptor[0x40];
  int valid;
} s_retained;
static const char *s_config_path = "config.ini";
static int retained_scene_matches(void);
static int world_map_geometry(void);
static int has_modal_ui(void);
/* Latest completed placement. The separate outgoing zoom-canvas cache below
 * holds presentation pixels only during an explicitly identified loader. */
static struct {
  uint64_t generation;
  unsigned width,height,room,frame;
  int left,top,valid;
} s_zoom_geometry;
static unsigned s_zoom_world_fallbacks,s_zoom_authored_fallbacks;
/* Lit loader field showing only the original area-name card. */
static int area_card(const uint8_t *field,size_t field_pitch,int width,int height){
  if(!field||!g_ppu||!g_ram[0x100e]||(g_ppu->inidisp&0x80)||!(g_ppu->inidisp&15)||
      width<256||height<224)return 0;
  if(!LagoonAreaCard_Identify(field+(size_t)((width-256)/2)*4,field_pitch))return 0;
  return 1;
}
static LagoonZoomTransition77 s_zoom_outgoing;
static void report_zoom_placement(int world,int left,int top,int width,int height){
  const char *path=getenv("LAGOON_ZOOM_PLACEMENT_REPORT");if(!path||!*path)return;
  FILE*f=fopen(path,"ab");if(!f)return;fseek(f,0,SEEK_END);
  if(!ftell(f))fputs("frame\troom\tloading\tbrightness\tworld_fallback\tleft\ttop\twidth\theight\tworld_refusals\tauthored_refusals\n",f);
  fprintf(f,"%u\t%u\t%u\t%u\t%d\t%d\t%d\t%d\t%d\t%u\t%u\n",s_completed_frame,
      (unsigned)(g_ram[0x48e]|g_ram[0x48f]<<8),g_ram[0x100e],g_ppu->inidisp,world,left,top,width,height,
      s_zoom_world_fallbacks,s_zoom_authored_fallbacks);fclose(f);
}

void LagoonWide_SetConfigPath(const char *path) { if (path) s_config_path = path; }
unsigned LagoonWide_GetZoom(void){return s_zoom;}
int LagoonWide_SetZoom(unsigned percent){
  if(percent!=100&&percent!=125&&percent!=150)return 0;
  if(s_zoom!=percent){s_zoom=percent;s_zoom_geometry.valid=0;LagoonZoomTransition77_Reset(&s_zoom_outgoing);}
  return 1;
}


static unsigned word(unsigned a) { return g_ram[a] | (g_ram[a + 1] << 8); }
static unsigned pointer(unsigned a) { return word(a) | (g_ram[a + 2] << 16); }

/* This is deliberately not snes_read: presentation must not tick the guest
 * bus or acknowledge registers. The map resolver only permits WRAM/LoROM. */
static unsigned byte_at(unsigned a) {
  unsigned bank = (a >> 16) & 255, off = a & 65535;
  if (bank == 0x7e || bank == 0x7f)
    return g_ram[((bank - 0x7e) << 16) | off];
  if ((bank & 0x7f) < 0x20 && off >= 0x8000)
    return g_rom[((bank & 0x1f) << 15) | (off & 0x7fff)];
  return 0;
}

static int valid_pointer(unsigned a) {
  unsigned bank = (a >> 16) & 255;
  return bank == 0x7e || bank == 0x7f ||
      ((bank & 0x7f) < 0x20 && (a & 65535) >= 0x8000);
}

static unsigned map_tile(int layer, int x, int y) {
  unsigned meta;
  if (x < 0 || y < 0 || x >= 2048 || y >= 2048)
    meta = g_ram[0x52]; /* same out-of-map fill as $01:833E */
  else
    meta = byte_at(pointer(layer ? 0x8b : 0x88) + (y >> 4) * 128 + (x >> 4));
  unsigned a = pointer(layer ? 0x75 : 0x69) + meta * 8 +
      ((x & 8) >> 2) + ((y & 8) >> 1);
  unsigned tile = byte_at(a) | (byte_at(a + 1) << 8);
  return layer ? tile & 0xdfff : tile;
}
static unsigned view_tile(int layer,int x,int y) {
  return s_using_retained ? LagoonWideRetainedMap_Tile(&s_retained.map,layer,x,y) : map_tile(layer,x,y);
}
static unsigned view_room(void) {return s_using_retained?s_retained.room:word(0x48e);}
static unsigned view_camera(unsigned index) {return s_using_retained?s_retained.camera[index]:word(0x480+index*2);}
static int parallax_raster(const Ppu *p) {
  unsigned camera[4],raster[4]={p->hScroll[0]&1023,p->vScroll[0]&1023,p->hScroll[1]&1023,p->vScroll[1]&1023};
  for(unsigned i=0;i<4;++i)camera[i]=view_camera(i);
  return LagoonWideEntities_ParallaxRaster(camera,raster);
}

static void read_aspect(const char *value) {
  if (!strcmp(value, "window")) s_aspect = 0;
  else if (!strcmp(value, "16:9")) s_aspect = 16.0 / 9;
  else if (!strcmp(value, "16:10")) s_aspect = 1.6;
  else if (!strcmp(value, "21:9")) s_aspect = 21.0 / 9;
  else if (!strcmp(value, "32:9")) s_aspect = 32.0 / 9;
}

static void read_ini(const char *path) {
  FILE *f = fopen(path, "r");
  if (!f) return;
  char line[512], section[64] = "";
  unsigned first_line=1;
  while (fgets(line, sizeof(line), f)) {
    char name[64], value[64];const char *input=line;
    if(first_line&&(unsigned char)input[0]==0xef&&(unsigned char)input[1]==0xbb&&(unsigned char)input[2]==0xbf)input+=3;
    first_line=0;
    if (sscanf(input, " [%63[^]]]", name) == 1) {
      snprintf(section, sizeof(section), "%s", name);
    } else if (!strcmp(section, "Lagoon") &&
               sscanf(input, " %63[^=] = %63s", name, value) == 2) {
      size_t length=strlen(name);while(length&&isspace((unsigned char)name[length-1]))name[--length]=0;
      value[strcspn(value,";#")]=0;
      if(!strcmp(name,"WideAspect"))read_aspect(value);
      if(!strcmp(name,"ViewExtent"))s_zoom=!strcmp(value,"1.5")?150:!strcmp(value,"1.25")?125:100;
    }
  }
  fclose(f);
}

void LagoonWide_AfterConfig(void) {
  LagoonWideEntities_Init();
  LagoonSceneRenderer_Reset();
  s_aspect = 16.0 / 9;
  s_zoom=100;
  read_ini(s_config_path);
  read_ini("config.local.ini");
  const char *aspect = getenv("LAGOON_WIDE_ASPECT");
  if (aspect) read_aspect(aspect);
  const char *zoom=getenv("LAGOON_VIEW_EXTENT");
  if(zoom)s_zoom=!strcmp(zoom,"1.5")?150:!strcmp(zoom,"1.25")?125:100;
#ifdef _WIN32
  /* Migrate the old EPX/auto presenter to windowed DXGI. Explicit custom
   * OpenGL shaders retain their backend and remain available for debugging. */
  if((!g_config.renderer[0]||!strcmp(g_config.renderer,"auto"))&&
      (!g_config.shader||!*g_config.shader||(strstr(g_config.shader,"lagoon-epx")||strstr(g_config.shader,"lagoon-mmpx")))) {
    snprintf(g_config.renderer,sizeof(g_config.renderer),"direct3d11");
  }
  const char *backend=getenv("LAGOON_PRESENTER");
  if(backend&&(!strcmp(backend,"opengl")||!strcmp(backend,"direct3d11")))
    snprintf(g_config.renderer,sizeof(g_config.renderer),"%s",backend);
#endif
}

int LagoonWide_ViewExtraX(int extra){
  if(!g_config.widescreen)return 0;
  return s_zoom==100?extra:(256+2*extra)*(int)s_zoom/100-256;
}
int LagoonWide_ViewExtraY(void){return g_config.widescreen?224*(int)s_zoom/100-224:0;}
static int view_axis(int camera,int map,int extent,int native){
  int origin=map<extent?-(extent-map)/2:camera-(extent-native)/2;
  if(map>=extent){if(origin<0)origin=0;if(origin>map-extent)origin=map-extent;}
  if(origin<camera+native-extent)origin=camera+native-extent;
  if(origin>camera)origin=camera;
  return origin-camera;
}
void LagoonWide_ViewBounds(const uint8_t *r,int extra,int *l,int *t,int *right,int *bottom){
  int w=256+2*extra,h=224;*l=-extra;*t=0;
  if(g_config.widescreen&&s_zoom!=100&&r){
    w=(w*(int)s_zoom/100)&~1;h=224*(int)s_zoom/100;
    *l=view_axis(r[0x480]|r[0x481]<<8,(r[0x53]|r[0x54]<<8)*8,w,256);
    *t=view_axis(r[0x482]|r[0x483]<<8,(r[0x55]|r[0x56]<<8)*8,h,224);
  }
  *right=*l+w;*bottom=*t+h;
}
void LagoonWide_PresentationGeometry(int sw,int sh,int *w,int *h){
  *w=sw;*h=sh;
  if(g_config.widescreen&&sh==224&&s_zoom!=100){*w=(sw*(int)s_zoom/100)&~1;*h=224*(int)s_zoom/100;}
}
void LagoonWide_PresentationCompose(uint8_t *dst,size_t pitch,int w,int h,
    const uint8_t *src,size_t sp,int sw,int sh){
  if(w==sw&&h==sh&&!LagoonSceneRenderer_GameOver(g_ram,g_rom,0x100000)){for(int y=0;y<h;y++)memcpy(dst+y*pitch,src+y*sp,w*4);return;}
  uint64_t generation=RtlStateGeneration();
  /* The area-name card keeps its original 1x look at every zoom: the world
   * canvas and the outgoing-room hold below would replace it with black. */
  if(sh==224&&area_card(src,sp,sw,sh)){
    for(int y=0;y<h;y++)for(int x=0;x<w;x++)
      memcpy(dst+y*pitch+x*4,src+(size_t)(y*sh/h)*sp+(x*sw/w)*4,4);
    return;
  }
  if(LagoonSceneRenderer_DrawView(dst,pitch,w,h,src,sp,sw,sh,generation)){
    LagoonBossHud_DrawDetached(dst,pitch,w,h,src,sp,sw,generation);
    unsigned room;
    s_zoom_geometry.valid=LagoonSceneRenderer_ViewPlacementRoom(w,h,generation,
        &s_zoom_geometry.left,&s_zoom_geometry.top,&room);
    if(s_zoom_geometry.valid){
      /* A positively presented new room retires the old outgoing canvas even
       * if the loader flag lingers and a later incoming field is refused. */
      if(s_zoom_outgoing.valid&&(s_zoom_outgoing.generation!=generation||
          s_zoom_outgoing.room!=room+1))LagoonZoomTransition77_Reset(&s_zoom_outgoing);
      s_zoom_geometry.generation=generation;s_zoom_geometry.width=w;s_zoom_geometry.height=h;
      s_zoom_geometry.room=room;s_zoom_geometry.frame=s_completed_frame;
      if(g_ppu&&g_ppu->inidisp==15&&!g_ram[0x100e]&&!s_present_incoming_mosaic)
        LagoonZoomTransition77_Capture(&s_zoom_outgoing,dst,pitch,w,h,generation,room+1,s_completed_frame);
    }
    return;
  }
  int same_geometry=s_zoom_geometry.valid&&s_zoom_geometry.generation==generation&&
      s_zoom_geometry.width==(unsigned)w&&s_zoom_geometry.height==(unsigned)h;
  int preloader=same_geometry&&s_zoom_geometry.room!=word(0x48e)&&
      (unsigned)(s_completed_frame-s_zoom_geometry.frame)==1;
  /* An inventory/menu can retain the loader flag or an old world descriptor.
   * Its independent positive UI identity always wins; never shrink its text. */
  int menu=g_ppu&&LagoonMenuPresentation_Identify(g_ppu,g_ram)!=LAGOON_MENU_NONE;
  int modal=has_modal_ui();
  if(!g_ppu||menu||modal||s_present_incoming_mosaic)LagoonZoomTransition77_Reset(&s_zoom_outgoing);
  /* Native transition holding precedes this compositor and only contains the
   * unzoomed224-row source. Preserve the independently completed full zoom
   * canvas through loader uploads, rather than abruptly losing its margins.
   * Positive incoming ownership or authored UI always retires it first. */
  if(g_ppu&&!menu&&!modal&&LagoonZoomTransition77_Apply(&s_zoom_outgoing,dst,pitch,w,h,generation,
      !!g_ram[0x100e],g_ppu->inidisp,
      LagoonSceneRenderer_ExactRoom(g_ram)?word(0x48e)+1:0,s_completed_frame)){
    ++s_zoom_world_fallbacks;
    report_zoom_placement(2,s_zoom_geometry.left,s_zoom_geometry.top,w,h);return;
  }
  int world=g_ppu&&!menu&&!modal&&LagoonSceneRenderer_ExactRoom(g_ram)&&
      (g_ram[0x100e]||s_present_incoming_mosaic||world_map_geometry()||preloader);
  if(world&&sh==224&&w>=sw&&h>=sh){
    int left=-view_axis(word(0x480),word(0x53)*8,w,256);
    int top=-view_axis(word(0x482),word(0x55)*8,h,224);
    /* Preserve only geometry through outgoing uploads. Positive incoming
     * source authority immediately retires even this geometry-only hold. */
    if(same_geometry&&!s_present_incoming_mosaic&&(g_ram[0x100e]||preloader)){
      left=s_zoom_geometry.left;top=s_zoom_geometry.top;
    }
    if(LagoonZoomPlacement_CopyWorld(dst,pitch,w,h,src,sp,sw,sh,left,top,190)){
      LagoonSceneRenderer_DrawHud(dst,pitch,w,h,generation);
      ++s_zoom_world_fallbacks;report_zoom_placement(1,left,top,w,h);return;
    }
  }
  /* Authored menus/cutscenes retain their complete original composition.
   * A missing world packet above keeps its pixel footprint instead of using
   * this authored-screen scale path and briefly zooming back into1x. */
  ++s_zoom_authored_fallbacks;report_zoom_placement(0,0,0,w,h);
  for(int y=0;y<h;y++)for(int x=0;x<w;x++)
    memcpy(dst+y*pitch+x*4,src+(size_t)(y*sh/h)*sp+(x*sw/w)*4,4);
}

void LagoonWide_PrepareFrame(int drawable_w, int drawable_h, int *width, int *height) {
  *height = 224;
  *width = 256;
  if (g_config.widescreen) {
    double aspect = s_aspect;
    if (!aspect) aspect = drawable_w > 0 && drawable_h > 0 ?
        (double)drawable_w / drawable_h : 16.0 / 9;
    SnesDisplayFrame frame = SnesDisplayAspect_ComputeAdaptiveFrame(
        256, 224, kPpuBufWidth, aspect,
        SnesDisplayAspect_Clamp(g_config.display_aspect));
    *width = frame.width;
  }
}

void LagoonWide_Reset(void) {
  s_zoom_geometry.valid=0;s_zoom_world_fallbacks=s_zoom_authored_fallbacks=0;
  LagoonZoomTransition77_Reset(&s_zoom_outgoing);
  s_incoming_mosaic_frame=s_present_incoming_mosaic=0;
  LagoonSceneRenderer_Reset();
  s_retained.valid=0;s_using_retained=0;
  s_retained_invalidation_kind=1;s_retained_invalidation_address=0;
  memset(&s_parallax_queue,0,sizeof(s_parallax_queue));
  LagoonWideEntities_Reset();
  WsShadowReset();
  s_was_active = 0;
  s_world_chars_ready=0;
  s_initial_world_authority=0;LagoonWideBackground_Reset(&s_background);
  LagoonWideTorches_Reset(&s_torches);
  s_outdoor_frame=s_outdoor_present=0;
  memset(s_row_known,0,sizeof(s_row_known));
  memset(&s_scene_gate,0,sizeof(s_scene_gate));
  s_room_key = 0;
  s_completed_frame=0;
  LagoonTransition_Reset();
  s_state_generation = RtlStateGeneration();
}

static int room_bounds_enabled(unsigned room) {
  return room>=1 && room<=0x4a;
}
static int room_parallax(void) {
  return LagoonSceneRenderer_ParallaxRoom(g_ram) && !g_snesrecomp_last_hdmaen;
}

static int view_parallax(void) {
  return s_using_retained ? s_retained.parallax.valid : room_parallax();
}
static int audited_room_resources(void) {
  unsigned room=word(0x48e);
  int additional=LagoonSceneRenderer_AdditionalRoom(g_ram);
  return (room!=7 || room_parallax()) && (!room_bounds_enabled(room) || additional ||
      LagoonWideEntities_BoundedRoom(room,word(0x53)*8,word(0x55)*8)) &&
      (additional || LagoonWideEntities_AuditedRoom(word(0x48e),pointer(0x57),pointer(0x5d),
      pointer(0x69),pointer(0x75),pointer(0x88),pointer(0x8b)));
}
static int background_upload_ready(void) {
  return s_background.ready && s_background.generation==RtlStateGeneration() &&
      s_background.room==word(0x48e) && s_background.source==pointer(0x57);
}
static int audited_room_ready(void) {
  if(s_using_retained)return retained_scene_matches();
  return audited_room_resources() && (!g_ram[0x100e] ||
      (s_initial_world_authority && background_upload_ready()));
}
static int has_modal_ui(void) {
  return ((g_ppu->screenEnabled[0]|g_ppu->screenEnabled[1])&4) &&
      (g_ppu->hScroll[2] || g_ppu->vScroll[2] ||
       LagoonWideEntities_MenuOverlay(PpuRenderVram(g_ppu),PPU_bgTilemapAdr(g_ppu,2),PPU_bgTileAdr(g_ppu,2)));
}
static unsigned world_resource_key(void) {
  return pointer(0x69) ^ pointer(0x75) ^ (g_ram[0x48e]<<24);
}
static int native_world_map(void) {
  int parallax=room_parallax();
  if(PPU_bgTileAdr(g_ppu,0) || PPU_bgTileAdr(g_ppu,1) ||
      PPU_bgTilemapAdr(g_ppu,0)!=0x7000 || PPU_bgTilemapAdr(g_ppu,1)!=0x7800 ||
      !PPU_bgTilemapWider(g_ppu,0) ||
      (parallax ? (PPU_bgTilemapHigher(g_ppu,0) || PPU_bgTilemapWider(g_ppu,1) ||
        !PPU_bgTilemapHigher(g_ppu,1) ||
        !LagoonWideEntities_ParallaxRoomScroll(word(0x48e),word(0x480),word(0x482),word(0x484),word(0x486)) ||
        !LagoonWideEntities_ParallaxMapForRoom(PpuRenderVram(g_ppu),g_rom,0x100000,word(0x48e))) :
        !PPU_bgTilemapWider(g_ppu,1)))return 0;
  uint16_t expected[720];
  for(unsigned layer=0;layer<2;++layer) {
    if(parallax && layer==1)continue; /* Static authored map owns its complete raster. */
    int cx=word(0x480+layer*4),cy=word(0x482+layer*4);
    int wx=cx+(((g_ppu->hScroll[layer]&1023)-cx+512)&1023)-512;
    int wy=cy+(((g_ppu->vScroll[layer]&1023)-cy+512)&1023)-512;
    if(wx<0 || wy<0)return 0;
    int tx=wx/8+1,ty=wy/8+1;
    for(unsigned y=0;y<24;++y)for(unsigned x=0;x<30;++x)
      expected[y*30+x]=(uint16_t)map_tile(layer,(tx+(int)x)*8,(ty+(int)y)*8);
    if(!LagoonWideEntities_WorldTilemap(PpuRenderVram(g_ppu),0x7000+layer*0x800,
        tx,ty,expected))return 0;
  }
  return 1;
}
static int retained_descriptor_owned(void) {
  uint8_t context[0x490]={0};
  memcpy(context+0x50,s_retained.descriptor,sizeof(s_retained.descriptor));
  context[0x48e]=(uint8_t)s_retained.room;context[0x48f]=(uint8_t)(s_retained.room>>8);
  return LagoonSceneRenderer_ExactRoom(context) &&
    ((unsigned)context[0x53]|context[0x54]<<8)*8==s_retained.width &&
    ((unsigned)context[0x55]|context[0x56]<<8)*8==s_retained.height &&
    ((unsigned)context[0x57]|context[0x58]<<8|context[0x59]<<16)==s_retained.bg_source &&
    !!LagoonSceneRenderer_ParallaxRoom(context)==!!s_retained.parallax.valid;
}
static int retained_scene_matches(void) {
  unsigned destination=word(0x48e);
  if(!s_retained.valid || !retained_descriptor_owned() || LagoonWideParallaxQueue_Pending(&s_parallax_queue) ||
      s_retained.generation!=RtlStateGeneration() ||
      g_snesrecomp_last_hdmaen ||
      (destination>0x4a || !LagoonSceneRenderer_ExactRoom(g_ram)) ||
      (g_ppu->bgmode&7)!=1 || (g_ppu->mosaic&3) ||
      PPU_bigTiles(g_ppu,0) || PPU_bigTiles(g_ppu,1) ||
      PPU_bgTileAdr(g_ppu,0)!=0 || PPU_bgTileAdr(g_ppu,1)!=0 ||
      PPU_bgTilemapAdr(g_ppu,0)!=0x7000 || PPU_bgTilemapAdr(g_ppu,1)!=0x7800 ||
      !PPU_bgTilemapWider(g_ppu,0) ||
      (s_retained.parallax.valid ? (PPU_bgTilemapHigher(g_ppu,0) ||
        PPU_bgTilemapWider(g_ppu,1) || !PPU_bgTilemapHigher(g_ppu,1)) :
        !PPU_bgTilemapWider(g_ppu,1)) ||
      !LagoonWideEntities_RetainedSceneValid())return 0;
  const uint16_t *vram=PpuRenderVram(g_ppu);
  if(memcmp(s_retained.tilemaps,vram+0x7000,sizeof(s_retained.tilemaps)))return 0;
  if(s_retained.parallax.valid) {
    unsigned raster[4]={g_ppu->hScroll[0]&1023,g_ppu->vScroll[0]&1023,
        g_ppu->hScroll[1]&1023,g_ppu->vScroll[1]&1023};
    if(s_retained.parallax.room!=s_retained.room || !LagoonWideParallaxPacket_Match(&s_retained.parallax,
        vram,g_rom,0x100000,RtlStateGeneration(),s_retained.camera,raster))return 0;
  }
  int torch_frame=LagoonWideTorches_Match(&s_retained.torches,vram,
      RtlStateGeneration(),s_retained.room,s_retained.bg_source);
  for(unsigned tile=0;tile<1024;++tile)if(s_retained.used[tile] &&
      memcmp(vram+tile*16,s_retained.characters+tile*16,32) &&
      !(tile>=944 && tile<944+LagoonWideTorches_Bytes(s_retained.room,s_retained.bg_source)/32 && torch_frame>=0))return 0;
  uint16_t expected[720];
  for(unsigned layer=0;layer<2;++layer) {
    if(layer==1 && s_retained.parallax.valid)continue;
    int cx=s_retained.camera[layer*2],cy=s_retained.camera[layer*2+1];
    int wx=cx+(((g_ppu->hScroll[layer]&1023)-cx+512)&1023)-512;
    int wy=cy+(((g_ppu->vScroll[layer]&1023)-cy+512)&1023)-512;
    if(wx<0 || wy<0)return 0;
    int tx=wx/8+1,ty=wy/8+1;
    for(unsigned y=0;y<24;++y)for(unsigned x=0;x<30;++x)
      expected[y*30+x]=(uint16_t)LagoonWideRetainedMap_Tile(&s_retained.map,layer,
          (tx+(int)x)*8,(ty+(int)y)*8);
    if(!LagoonWideEntities_WorldTilemap(vram,0x7000+layer*0x800,tx,ty,expected))return 0;
  }
  return 1;
}
static void retain_completed_scene(void) {
  if(!LagoonSceneRenderer_ExactRoom(g_ram) || s_using_retained || !s_world_chars_ready || g_snesrecomp_last_hdmaen ||
      !native_world_map())return;
  s_retained.valid=0;
  s_retained.parallax.valid=0;
  if(room_parallax()) {
    unsigned camera[4];for(unsigned i=0;i<4;++i)camera[i]=word(0x480+i*2);
    if(!LagoonWideParallaxPacket_CaptureRoom(&s_retained.parallax,PpuRenderVram(g_ppu),
        g_rom,0x100000,RtlStateGeneration(),camera,word(0x48e)))return;
  }
  for(unsigned layer=0;layer<2;++layer) {
    /* Every audited map lives in these two complete retained WRAM pages. */
    memcpy(s_retained.map.maps[layer],g_ram+0x10000+layer*0x4000,0x4000);
    unsigned definitions=pointer(layer?0x75:0x69);
    for(unsigned i=0;i<1024;++i)
      s_retained.map.definitions[layer][i]=(uint16_t)(byte_at(definitions+i*2)|
          (byte_at(definitions+i*2+1)<<8));
  }
  s_retained.map.fill=g_ram[0x52];
  memcpy(s_retained.characters,PpuRenderVram(g_ppu),sizeof(s_retained.characters));
  memcpy(s_retained.tilemaps,PpuRenderVram(g_ppu)+0x7000,sizeof(s_retained.tilemaps));
  memcpy(s_retained.used,s_world_char_used,sizeof(s_retained.used));
  s_retained.torches=s_torches;
  memcpy(s_retained.descriptor,g_ram+0x50,sizeof(s_retained.descriptor));
  s_retained.room=word(0x48e);s_retained.width=word(0x53)*8;s_retained.height=word(0x55)*8;
  s_retained.bg_source=pointer(0x57);
  for(unsigned i=0;i<4;++i)s_retained.camera[i]=word(0x480+i*2);
  s_retained.generation=RtlStateGeneration();
  LagoonWideEntities_RetainScene();s_retained.valid=1;
}
/* Each map byte selects a16x16 metatile. Discover its actually covered
 * quadrants once, then read each referenced definition once. This is a local
 * read-only scan; no map/resource authority survives the call. */
static void mark_map_characters(unsigned layer,unsigned tw,unsigned th) {
  uint8_t quadrants[256]={0};
  unsigned map=pointer(layer?0x8b:0x88),definitions=pointer(layer?0x75:0x69);
  for(unsigned y=0;y<th;y+=2)for(unsigned x=0;x<tw;x+=2) {
    unsigned mask=1;
    if(x+1<tw)mask|=2;
    if(y+1<th)mask|=(x+1<tw)?12:4;
    quadrants[byte_at(map+(y/2)*128+x/2)]|=(uint8_t)mask;
  }
  for(unsigned meta=0;meta<256;++meta)for(unsigned q=0;q<4;++q)
    if(quadrants[meta]&(1u<<q)) {
      unsigned a=definitions+meta*8+q*2;
      unsigned tile=byte_at(a)|(byte_at(a+1)<<8);
      s_world_char_used[tile&1023]=1;
    }
}
static int capture_world_characters(const uint8_t *upload) {
    /* BG3 map $3C00 aliases unused BG1 character slots. Own only characters
     * actually referenced by the complete room, including its fill tile. */
    memset(s_world_char_used,0,sizeof(s_world_char_used));
    unsigned tw=word(0x53),th=word(0x55);
    if(tw>256)tw=256;if(th>256)th=256;
    for(unsigned layer=0;layer<2;++layer) {
      if(layer==1 && room_parallax()) {
        const uint16_t *vram=PpuRenderVram(g_ppu);
        for(unsigned i=0;i<0x800;++i)s_world_char_used[vram[0x7800+i]&1023]=1;
        continue;
      }
      s_world_char_used[map_tile(layer,-16,-16)&1023]=1;
      mark_map_characters(layer,tw,th);
    }
    unsigned torch_bytes=LagoonWideTorches_Bytes(word(0x48e),pointer(0x57));
    if(upload) {
      for(unsigned tile=kLagoonWideBackgroundBytes/32;tile<1024;++tile)
        if(s_world_char_used[tile] && (tile<944 || tile>=944+torch_bytes/32))return 0;
      memset(s_world_chars,0,sizeof(s_world_chars));
      memcpy(s_world_chars,upload,kLagoonWideBackgroundBytes);
      int torches=0;
      for(unsigned tile=944;tile<944+torch_bytes/32;++tile)torches|=s_world_char_used[tile];
      if(torches) {
        int frame=LagoonWideTorches_Match(&s_torches,PpuRenderVram(g_ppu),
            RtlStateGeneration(),word(0x48e),pointer(0x57));
        if(frame<0)return 0;
        memcpy(s_world_chars+0x3B00,s_torches.bytes[frame],torch_bytes);
      }
    } else memcpy(s_world_chars,PpuRenderVram(g_ppu),sizeof(s_world_chars));
    if(!LagoonWideEntities_WorldCharacters(PpuRenderVram(g_ppu),s_world_chars,s_world_char_used))return 0;
    s_world_char_key=world_resource_key();s_world_chars_ready=1;return 1;
}
static void refresh_torches(void) {
  if(!s_world_chars_ready || s_world_char_key!=world_resource_key())return;
  int frame=LagoonWideTorches_Match(&s_torches,PpuRenderVram(g_ppu),
      RtlStateGeneration(),word(0x48e),pointer(0x57));
  if(frame>=0)memcpy(s_world_chars+0x3B00,s_torches.bytes[frame],
      LagoonWideTorches_Bytes(word(0x48e),pointer(0x57)));
}
static int upload_characters_owned(void) {
  for(unsigned tile=0;tile<1024;++tile)if(s_world_char_used[tile]) {
    if(tile<kLagoonWideBackgroundBytes/32) {
      if(memcmp(s_world_chars+tile*16,s_background.bytes+tile*32,32))return 0;
    } else if(tile<944 || tile>=944+LagoonWideTorches_Bytes(word(0x48e),pointer(0x57))/32 ||
        LagoonWideTorches_Match(&s_torches,PpuRenderVram(g_ppu),
            RtlStateGeneration(),word(0x48e),pointer(0x57))<0)return 0;
  }
  return 1;
}
/* Map/source geometry is also useful while the original loader applies its
 * all-background mosaic. That effect changes sampling, not resource identity.
 * Drawing still requires the separate non-mosaic predicate below. */
static int world_map_geometry(void) {
  if(s_using_retained)return retained_scene_matches();
  if(room_parallax() && (PPU_bgTileAdr(g_ppu,0) || PPU_bgTileAdr(g_ppu,1) ||
      !PPU_bgTilemapWider(g_ppu,0) || PPU_bgTilemapHigher(g_ppu,0) ||
      PPU_bgTilemapWider(g_ppu,1) || !PPU_bgTilemapHigher(g_ppu,1) ||
      !parallax_raster(g_ppu) ||
      !LagoonWideEntities_ParallaxMapForRoom(PpuRenderVram(g_ppu),g_rom,0x100000,word(0x48e))))return 0;
  return ((g_ram[0x500]&0xC0)==0xC0 || LagoonSceneRenderer_GameOver(g_ram,g_rom,0x100000)) && (!g_ram[0x50] || room_parallax()) &&
      (g_ppu->bgmode&7)==1 &&
      !PPU_bigTiles(g_ppu,0) && !PPU_bigTiles(g_ppu,1) &&
      PPU_bgTilemapAdr(g_ppu,0)==0x7000 && PPU_bgTilemapAdr(g_ppu,1)==0x7800 &&
      valid_pointer(pointer(0x88)) && valid_pointer(pointer(0x8b)) &&
      valid_pointer(pointer(0x69)) && valid_pointer(pointer(0x75));
}
static int world_scene_geometry(void) {
  return !(g_ppu->mosaic&3) && world_map_geometry();
}
static int initial_world_source_ready(void) {
  /* Accumulate the ordinary settling window during the original $00:8481
   * all-BG fade ($FF,$EF,...,$0F) only after incoming source/native map agree.
   * This grants no mosaic drawing authority and never bypasses settling. */
  return audited_room_resources() && background_upload_ready() &&
      (world_scene_geometry() || ((g_ppu->mosaic&15)==15 && world_map_geometry())) && native_world_map();
}
static int unsafe_modal_ui(void) {
  if(s_using_retained)return !retained_scene_matches();
  if(!has_modal_ui())return 0;
  return !s_world_chars_ready || s_world_char_key!=world_resource_key() ||
      !LagoonWideEntities_WorldCharacters(PpuRenderVram(g_ppu),s_world_chars,s_world_char_used) ||
      !native_world_map();
}

static void menu_line(Ppu *ppu,uint y,bool sub,void *context) {
  (void)y;(void)context;
  LagoonWideEntities_BlankMargins(ppu->bgBuffers[sub].data,kPpuExtraLeftRight,
                                  ppu->extraLeftCur,ppu->extraRightCur);
}
static void native_ui_frame(unsigned reason) {
  s_native_fallback_reasons|=reason;
  s_native_fallback=1;
  PpuSetWidescreenLayerMask(g_ppu,0);PpuSetWidescreenLayerClamp(g_ppu,15);
  PpuSetWidescreenShadowNativeExactMask(g_ppu,0);PpuSetExtraObjects(g_ppu,NULL,0);
  PpuSetWidescreenLineEnhancer(g_ppu,menu_line,NULL);
}
void LagoonWide_OnBackgroundDma(unsigned bank,unsigned address,unsigned destination,unsigned length) {
  if(!g_ppu || !g_config.widescreen)return;
  if(s_background.generation!=RtlStateGeneration())LagoonWideBackground_Reset(&s_background);
  if(s_retained.valid)
    LagoonWideTorches_Begin(&s_retained.torches,RtlStateGeneration(),s_retained.room,s_retained.bg_source,
        bank,address,destination,length);
  LagoonWideTorches_Begin(&s_torches,RtlStateGeneration(),word(0x48e),pointer(0x57),
      bank,address,destination,length);
  int begins=bank==0x7F && address==0x7F80 && destination==0 && length==0x1000;
  if(begins) {
    if(s_retained.valid){s_retained_invalidation_kind=2;s_retained_invalidation_address=destination;}
    s_retained.valid=0;
  }
  /* Inventory uploads cannot claim a fresh world through stale room metadata. */
  if(begins && !g_ram[0x100e]) {s_background.left=0;return;}
  LagoonWideBackground_Begin(&s_background,RtlStateGeneration(),word(0x48e),pointer(0x57),
      bank,address,destination,length);
  if(begins) {
    LagoonWideTorches_Reset(&s_torches);
    s_world_chars_ready=s_initial_world_authority=0;s_scene_gate.fields=0;
    native_ui_frame(2);
  }
}

void LagoonWide_OnVramWrite(unsigned byte_address) {
  if(!g_ppu || !g_config.widescreen) return;
  if(LagoonWideParallaxQueue_Pending(&s_parallax_queue)) {
    unsigned value=(g_ppu->vram[byte_address/2]>>((byte_address&1)*8))&255;
    if(s_retained.valid && LagoonWideParallaxQueue_Write(&s_parallax_queue,
        byte_address,value,RtlStateGeneration())) {
      if(byte_address>=0xE000 && byte_address<0x10000)
        ((uint8_t*)s_retained.tilemaps)[byte_address-0xE000]=(uint8_t)value;
      return;
    }
    s_parallax_queue.valid=0;s_retained.valid=0;native_ui_frame(4);
  }
  /* A partially replaced static parallax page has no authority this field,
   * even if its first words still resemble the previous complete page. */
  if(room_parallax() && byte_address>=0xF000)native_ui_frame(8);
  /* A new character/map upload ends outgoing authority even if bytes happen
   * to resemble a common corridor in the previous room. */
  if(byte_address<kLagoonWideBackgroundBytes || byte_address>=0xE000) {
    if(s_retained.valid){s_retained_invalidation_kind=3;s_retained_invalidation_address=byte_address;}
    s_retained.valid=0;
  }
  if(s_retained.valid && (s_retained.torches.left ||
      (byte_address>=kLagoonWideTorchAddress && byte_address<kLagoonWideTorchAddress+LagoonWideTorches_Bytes(s_retained.room,s_retained.bg_source))))
    LagoonWideTorches_Write(&s_retained.torches,byte_address,
        (uint8_t)(g_ppu->vram[byte_address/2]>>((byte_address&1)*8)),g_rom,0x100000);
  uint64_t generation=RtlStateGeneration();
  if(s_background.generation!=generation) {
    LagoonWideBackground_Reset(&s_background);s_background.generation=generation;
  }
  if(s_background.left || byte_address<kLagoonWideBackgroundBytes)
    LagoonWideBackground_Write(&s_background,byte_address,
        (uint8_t)(g_ppu->vram[byte_address/2]>>((byte_address&1)*8)));
  if(s_torches.left || (byte_address>=kLagoonWideTorchAddress &&
      byte_address<kLagoonWideTorchAddress+LagoonWideTorches_Bytes(word(0x48e),pointer(0x57))))
    LagoonWideTorches_Write(&s_torches,byte_address,
        (uint8_t)(g_ppu->vram[byte_address/2]>>((byte_address&1)*8)),g_rom,0x100000);
  if(g_ram[0x100e] && byte_address>=0xE000 && byte_address<0x10000)
    s_initial_world_authority=0;
  /* A recognized torch DMA may be partial at this callback. The completed
   * packet is checked again before presentation; never expose partial data. */
  if(s_using_retained && s_retained.valid && byte_address>=kLagoonWideTorchAddress &&
      byte_address<kLagoonWideTorchAddress+LagoonWideTorches_Bytes(word(0x48e),pointer(0x57)))return;
  /* Room loading can begin after the frame policy was selected. Catch the
   * first actual graphics write before a changed atlas can reach margins. */
  if(!audited_room_ready()) { s_scene_gate.fields=0; s_world_chars_ready=0; native_ui_frame(16); return; }
  unsigned word_address=byte_address/2;
  /* A text/font DMA does not own the world layers. A changed BG1/2
   * character word does; reject it immediately, and recheck completed maps
   * in EndFrame before the mutable compositor can expose either margin. */
  if(word_address<0x4000 && s_world_char_used[word_address/16] && has_modal_ui() &&
      (!s_world_chars_ready || PpuRenderVram(g_ppu)[word_address]!=s_world_chars[word_address]))
    native_ui_frame(32);
}

void LagoonWide_OnParallaxQueueDma(unsigned length) {
  /* $00:8809..8843 drains the original34-word top-edge map queue at NMI;
   * the authored07->06 doorway may change RAM later in that same field.
   * Keep only this proven old-world job; never replay or skip its DMA. */
  if(!g_ppu || !g_config.widescreen)return;
  if(!s_retained.valid || !s_retained.parallax.valid ||
      !((word(0x48e)==7 && room_parallax()) ||
        (word(0x48e)==6 && audited_room_resources())))return;
  int was_pending=LagoonWideParallaxQueue_Pending(&s_parallax_queue);
  if(!retained_scene_matches() || !LagoonWideParallaxQueue_Begin(&s_parallax_queue,
      &s_retained.map,g_ram+0x2600,length,s_retained.camera,RtlStateGeneration())) {
    s_parallax_queue.valid=0;s_retained.valid=0;
    /* Other ordinary scroll queues keep their existing live-world policy.
     * They can never lend an outgoing packet to a later room or loader. */
    if(was_pending || s_using_retained || word(0x48e)!=7 || g_ram[0x100e])native_ui_frame(64);
  }
}

void LagoonWide_BeginFrame(unsigned number) {
  static int draw_hooks_ready;
  if (!draw_hooks_ready && g_rom) {
    int entry = interp_bridge_add_pre_opcode_hook(0x0180F1, LagoonWideEntities_ObserveDraw);
    int complete = interp_bridge_add_pre_opcode_hook(0x0180F4, LagoonWideEntities_ObserveDraw);
    int gold_complete = interp_bridge_add_pre_opcode_hook(0x0180FA, LagoonWideEntities_ObserveDraw);
    draw_hooks_ready = entry && complete && gold_complete;
  }
  (void)number;
  /* External/debugger loads can advance the timeline without the desktop
   * menu's on_reset hook. Never let pre-load shadow cells cross that jump,
   * including while this scene has no supported widescreen layout. */
  if (s_state_generation != RtlStateGeneration()) LagoonWide_Reset();
  if (!g_ppu) return;
  s_using_retained=0;
  if((g_ram[0x100e] || word(0x48e)!=s_retained.room || g_ppu->inidisp!=15) && retained_scene_matches())
    s_using_retained=1;
  s_native_fallback=0;s_native_fallback_reasons=0;
  s_raster_calls=s_raster_not_outdoor=s_raster_not_ready=s_raster_scroll_refused=0;
  memset(s_first_raster_scroll,0,sizeof(s_first_raster_scroll));
  memset(s_last_raster_scroll,0,sizeof(s_last_raster_scroll));
  s_outdoor_frame=0;
  memset(s_row_known,0,sizeof(s_row_known));
  if(!audited_room_resources() || (s_world_chars_ready && s_world_char_key!=world_resource_key()))
    s_world_chars_ready=0;
  s_initial_world_authority=0;
  refresh_torches();
  /* $100E spans the final fade, after the full world graphics/map upload.
   * Authorize that first visible world from actual completed bytes, never
   * from the loading flag or a prior quiet/text-free frame alone. */
  if(initial_world_source_ready()) {
    if(!s_world_chars_ready)capture_world_characters(s_background.bytes);
    if(s_world_chars_ready && s_world_char_key==world_resource_key() && upload_characters_owned() &&
        LagoonWideEntities_WorldCharacters(PpuRenderVram(g_ppu),s_world_chars,s_world_char_used))
      s_initial_world_authority=1;
  }
  s_incoming_mosaic_frame=s_initial_world_authority && (g_ppu->mosaic&15)==15 &&
      !s_using_retained && !g_snesrecomp_last_hdmaen;
  /* A successful full v3 state load restores the completed raster together
   * with RAM and all PPU state. Its exact native map can prove coherence on
   * the first field, unlike a room loader whose RAM can run ahead of raster.
   * Do not carry this exception through an ordinary reset or changed scene. */
  uint64_t load=LagoonState_LoadGeneration();
  int fresh_load=load!=s_seen_load_generation;
  s_seen_load_generation=load; /* One classification attempt; never lend to a later room. */
  if(fresh_load && !g_ram[0x100e] && audited_room_resources() &&
      world_scene_geometry() && native_world_map() &&
      capture_world_characters(NULL)) {
    s_scene_gate.generation=RtlStateGeneration();s_scene_gate.key=word(0x48e)+1;
    s_scene_gate.fields=3;s_seen_load_generation=load;
    LagoonWideEntities_RebindLoaded();
  }
  int modal_ui=unsafe_modal_ui();
  PpuSetWidescreenLineEnhancer(g_ppu,NULL,NULL);
  /* Lagoon parks unused OAM at x=320, leaving old tile/y bytes intact. The
   * generic widened decoder would resurrect them as ghost menu/HUD sprites.
   * Until a title-specific off-screen object producer exists, only native
   * OAM and sprites straddling the native edge are authorized. */
  static const uint8_t no_margin_objects[16] = {0};
  PpuWsSetOamLeftHints(g_ppu, no_margin_objects);
  PpuWsSetOamRightHints(g_ppu, no_margin_objects);
  /* Clamp title/dialogue/menu layers; allow ordinary retained-map rooms only.
   * Parallax rooms ($50 != 0) need a different BG2 resolver. */
  PpuSetWidescreenLayerMask(g_ppu, 0);
  PpuSetWidescreenLayerClamp(g_ppu, 15);
  /* Retained RAM can switch to the next room before the completed raster
   * stops showing the old one. Require two prior ready field boundaries. */
  int audited_room=s_using_retained || LagoonWideEntities_SceneSettled(&s_scene_gate,
      audited_room_ready(),word(0x48e)+1,RtlStateGeneration());
  /*  sets100E before the room loader;  clears it
   * only after map, graphics, palette and entities are installed. */
  int active=audited_room && !modal_ui && g_config.widescreen &&
      g_ppu->extraLeftRight && world_scene_geometry() &&
      (s_using_retained || !LagoonSceneRenderer_AdditionalRoom(g_ram) ||
       (!(g_ppu->inidisp&0x80) && (!g_ram[0x100e] || s_initial_world_authority)));
  unsigned key = view_room()<<24;
  if (!active || !s_was_active || key != s_room_key) WsShadowReset();
  s_was_active = active;
  s_room_key = key;
  if(s_using_retained)LagoonWideEntities_BeginRetained(active);
  else LagoonWideEntities_BeginFrame(active);
  /* Added families require their independent exact descriptor, original
   * ordinary animation source, complete atlas and current native kind/OAM
   * alignment witnesses before any far actor gains presentation authority. */
  if (!active) { if(g_config.widescreen)native_ui_frame(1); return; }
  if(!s_world_chars_ready && !has_modal_ui() && native_world_map())
    capture_world_characters(NULL);
  s_outdoor_frame=room_bounds_enabled(view_room());
  s_extent_width=s_using_retained?s_retained.width:word(0x53)*8;
  s_extent_height=s_using_retained?s_retained.height:word(0x55)*8;
  PpuSetWidescreenLayerMask(g_ppu, 3);
  PpuSetWidescreenShadowNativeExactMask(g_ppu, view_parallax()?1:3);
  PpuSetWidescreenLayerClamp(g_ppu, 12); /* BG3 HUD remains native centered */
  int shadow_y_bias[2]={0,0};
  for (int layer = 0; layer < 2; ++layer) {
    /* BG2 is fully owned static32x64 PPU data with its own per-line scroll.
     * Leave its exact native wrapping active; never seed it from BG1 maps. */
    if(layer==1 && view_parallax())continue;
    /* Preserve the actual PPU's phase, borrowing only lost high bits from
     * WRAM. The wrapped difference handles a one-frame boundary disagreement. */
    int camera_x = view_camera(layer*2), camera_y = view_camera(layer*2+1);
    int sx = g_ppu->hScroll[layer] & 0x3ff, sy = g_ppu->vScroll[layer] & 0x3ff;
    int wx = camera_x + ((sx - camera_x + 512) & 1023) - 512;
    int wy = camera_y + ((sy - camera_y + 512) & 1023) - 512;
    if (wx < 0) wx = sx;
    if (wy < 0) {
      if(view_room()==8 || LagoonSceneRenderer_AdditionalRoom(g_ram)) {
        /* Elf Field's actual camera quake crosses signed world zero while
         * the PPU scroll wraps at1024. Keep its source coordinate signed:
         * use a2048-pixel positive KEY bias, never physical map wrapping. */
        shadow_y_bias[layer]=2048;wy+=shadow_y_bias[layer];
      }else wy=sy;
    }
    WsShadowSetWorld(layer, wx, wy);
    WsShadowSetScroll(layer, sx, sy);
    WsShadowSetBlankTile(layer, view_tile(layer, -16, -16));
  }
  WsShadowFrame(g_ppu);
  /* These ordinary-room retained maps are exact sources, not guesses about
   * circular VRAM headroom. Captured blank/uninitialized slots must yield to
   * the current room map. Native fragments still use actual guest VRAM. */
  for (int layer = 0; layer < 2; ++layer) {
    if(layer==1 && view_parallax())continue;
    int wx = WsShadowWorldX(layer), wy = WsShadowWorldY(layer);
    int x0 = (wx - g_ppu->extraLeftRight - 8) / 8;
    int x1 = (wx + 256 + g_ppu->extraLeftRight + 8) / 8;
    for (int y = wy / 8; y <= (wy + 232) / 8 && y < 512; ++y)
      for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < 4096; ++x)
        WsShadowForceTile(layer, x, y, view_tile(layer, x * 8, y * 8-shadow_y_bias[layer]));
  }
}

/* Observe the actual raster, without adding a PPU line enhancer (which has
 * its own BG viewport semantics). SNES output row0 samples scrollY+1. */
void LagoonWide_ObserveRaster(const Ppu *ppu,unsigned line,void *context) {
  LagoonEasterEgg_ObserveRaster(ppu,line,g_ram,RtlStateGeneration(),g_snesrecomp_last_hdmaen!=0);
  (void)context;
  if(ppu && line>=1 && line<=224) {
    unsigned scroll[4]={ppu->hScroll[0],ppu->vScroll[0],ppu->hScroll[1],ppu->vScroll[1]};
    if(!s_raster_calls)memcpy(s_first_raster_scroll,scroll,sizeof(scroll));
    memcpy(s_last_raster_scroll,scroll,sizeof(scroll));++s_raster_calls;
  }
  int mosaic=s_incoming_mosaic_frame && s_initial_world_authority &&
      s_world_chars_ready && !g_snesrecomp_last_hdmaen;
  LagoonSceneRenderer_ObserveRaster(ppu,line,g_ram,g_rom,0x100000,RtlStateGeneration(),
      mosaic?LAGOON_SCENE_INCOMING_MOSAIC:(!s_using_retained && s_was_active && !s_native_fallback && s_world_chars_ready &&
      (word(0x48e)==0 || word(0x48e)==1 || word(0x48e)==2 || word(0x48e)==3 || word(0x48e)==4 ||
       word(0x48e)==5 || word(0x48e)==6 || word(0x48e)==7 || word(0x48e)==8 ||
       LagoonSceneRenderer_AdditionalRoom(g_ram)) && !g_snesrecomp_last_hdmaen));
  if(!s_outdoor_frame || line<1 || line>224){++s_raster_not_outdoor;return;}
  if((s_using_retained ? !s_retained.valid : !audited_room_ready()) || !room_bounds_enabled(view_room())){++s_raster_not_ready;return;}
  int parallax=view_parallax();
  if(parallax&&!parallax_raster(ppu)){++s_raster_scroll_refused;return;}
  unsigned camera[4],scroll[4]={ppu->hScroll[0],ppu->vScroll[0],ppu->hScroll[1],ppu->vScroll[1]};
  for(unsigned i=0;i<4;++i)camera[i]=view_camera(i);
  /* Both ordinary layers already have their own exact map/shadow source.
   * Replayed NMI fields can legitimately update one scroll before the other;
   * their disagreement is not a missing raster. Keep each real position. */
  if(!LagoonWideRaster_SampleRow(camera,scroll,line,&s_rows[line-1]))return;
  s_row_known[line-1]=(uint8_t)(parallax?1:2);
}

static void report_outdoor(unsigned frame) {
  const char *base=getenv("LAGOON_WIDE_ENTITY_REPORT");
  if(!base || (!s_outdoor_frame && !room_bounds_enabled(view_room())))return;
  char path[1200];if(snprintf(path,sizeof(path),"%s.bounds.tsv",base)>=(int)sizeof(path))return;
  FILE *f=fopen(path,"ab");if(!f)return;
  fseek(f,0,SEEK_END);
  if(ftell(f)==0)fprintf(f,"frame\troom\tfallback\tmask\tsettled\tknown\tx0\ty0\tx223\ty223\txchanges\tychanges\twidth\theight\n");
  unsigned known=0,xc=0,yc=0;
  for(unsigned y=0;y<224;++y) {
    known+=s_row_known[y]!=0;
    if(y && s_rows[y].x[0]!=s_rows[0].x[0])++xc;
    if(s_rows[y].y[0]!=s_rows[0].y[0]+(int)y)++yc;
  }
  fprintf(f,"%u\t%u\t%d\t%d\t%u\t%u\t%d\t%d\t%d\t%d\t%u\t%u\t%u\t%u\n",
      frame,view_room(),s_present_fallback,s_outdoor_present,s_scene_gate.fields,known,
      s_rows[0].x[0],s_rows[0].y[0],s_rows[223].x[0],s_rows[223].y[0],xc,yc,
      s_extent_width,s_extent_height);
  fclose(f);
}

static void report_scene(unsigned frame) {
  const char *base=getenv("LAGOON_WIDE_ENTITY_REPORT");if(!base)return;
  char path[1200];if(snprintf(path,sizeof(path),"%s.scene.tsv",base)>=(int)sizeof(path))return;
  FILE *f=fopen(path,"ab");if(!f)return;fseek(f,0,SEEK_END);
  if(!ftell(f))fprintf(f,"frame\troom\tloading\tbg_complete\tbg_ready\tchars_ready\tearly_authority\tmap_ready\tmodal\tactive\tfallback\tbrightness\ttm\ttorch_seen\ttorch_render\tretained_active\tretained_room\tretained_valid\tparallax_valid\tretained_actor_valid\tretained_invalidation_kind\tretained_invalidation_address\tactor_refusal_kind\tactor_refusal_address\tactor_captured\tactor_current\tactor_native_anchors\tnative_fallback\tnative_fallback_reasons\traster_calls\traster_not_outdoor\traster_not_ready\traster_scroll_refused\tfirst_h0\tfirst_v0\tfirst_h1\tfirst_v1\tlast_h0\tlast_v0\tlast_h1\tlast_v1\n");
  int map_ready=world_scene_geometry() && native_world_map();
  unsigned actor_kind,actor_address,actor_captured,actor_current;
  LagoonWideEntities_RetainedDiagnostic(&actor_kind,&actor_address,&actor_captured,&actor_current);
  fprintf(f,"%u\t%u\t%u\t%u\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%u\t%u\t%u\t%d\t%d\t%u\t%d\t%d\t%d\t%u\t%u\t%u\t%u\t%u\t%u\t%d",frame,
      word(0x48e),g_ram[0x100e],s_background.completed,background_upload_ready(),
      s_world_chars_ready,s_initial_world_authority,map_ready,has_modal_ui(),s_was_active,
      s_present_fallback,g_ppu->inidisp,g_ppu->screenEnabled[0],s_torches.seen,
      LagoonWideTorches_Match(&s_torches,PpuRenderVram(g_ppu),RtlStateGeneration(),
          word(0x48e),pointer(0x57)),s_using_retained,s_retained.room,
      s_retained.valid,s_retained.parallax.valid,LagoonWideEntities_RetainedSceneValid(),
      s_retained_invalidation_kind,s_retained_invalidation_address,
      actor_kind,actor_address,actor_captured,actor_current,
      LagoonWideEntities_RetainedNativeAnchors());
  fprintf(f,"\t%d\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\n",
      s_native_fallback,s_native_fallback_reasons,s_raster_calls,s_raster_not_outdoor,
      s_raster_not_ready,s_raster_scroll_refused,
      s_first_raster_scroll[0],s_first_raster_scroll[1],s_first_raster_scroll[2],s_first_raster_scroll[3],
      s_last_raster_scroll[0],s_last_raster_scroll[1],s_last_raster_scroll[2],s_last_raster_scroll[3]);fclose(f);
}

/* Keep the completed field's policy with the presentation boundary. The
 * source field is const; the official compositor owns mutable destination. */
void LagoonWide_EndFrame(const uint8_t *field,unsigned number) {
  (void)field;
  s_completed_frame=number;
  refresh_torches();
  s_present_incoming_mosaic=s_incoming_mosaic_frame && s_initial_world_authority &&
      initial_world_source_ready() && s_world_chars_ready &&
      s_world_char_key==world_resource_key() && upload_characters_owned() &&
      LagoonWideEntities_WorldCharacters(PpuRenderVram(g_ppu),s_world_chars,s_world_char_used) &&
      !g_snesrecomp_last_hdmaen;
  s_present_fallback=s_native_fallback || LagoonWideParallaxQueue_Pending(&s_parallax_queue) ||
      !audited_room_ready() || unsafe_modal_ui() ||
      (room_parallax() && !world_scene_geometry()) ||
      (!s_using_retained && LagoonSceneRenderer_AdditionalRoom(g_ram) &&
       ((g_ppu->inidisp&0x80) || (g_ram[0x100e] && !s_initial_world_authority))) ||
      (!s_using_retained && g_ram[0x100e] && (!native_world_map() || !s_world_chars_ready ||
      !LagoonWideEntities_WorldCharacters(PpuRenderVram(g_ppu),s_world_chars,s_world_char_used)));
  s_outdoor_present=s_outdoor_frame && !s_present_fallback;
  if(s_outdoor_present)for(unsigned y=0;y<224;++y)
    if(!s_row_known[y]) {s_present_fallback=1;s_outdoor_present=0;break;}
  LagoonSceneRenderer_EndFrame(number,RtlStateGeneration(),
      s_present_incoming_mosaic?LAGOON_SCENE_INCOMING_MOSAIC:(!s_present_fallback && !s_using_retained && s_was_active &&
      (word(0x48e)==0 || word(0x48e)==1 || word(0x48e)==2 || word(0x48e)==3 || word(0x48e)==4 ||
       word(0x48e)==5 || word(0x48e)==6 || word(0x48e)==7 || word(0x48e)==8 ||
       LagoonSceneRenderer_AdditionalRoom(g_ram)) && !g_snesrecomp_last_hdmaen));
  if(!s_present_fallback && s_was_active && !s_using_retained && g_ppu->inidisp==15)
    retain_completed_scene(); /* Exact completed packets, never partial incoming captures. */
  report_outdoor(number);
  report_scene(number);
}
int LagoonWide_DrawFrame(uint8_t *dst,size_t pitch,const uint8_t *field,
    int width,int height,double alpha) {
  (void)alpha;
  if(!g_config.widescreen)return 0;
  RtlWidescreenPresent(dst,pitch,field,width,height);
  /* The original fullscreen spell owns a separate, finite background layout.
   * Extend only its verified blank canvas, preserving the centered artwork.
   * Never let the world renderer or fallback blanking replace that canvas. */
  if(width>=256 && height>0 && LagoonWideSpell3_DrawMargins(dst,pitch,
      (unsigned)width,(unsigned)height,g_ppu,g_rom,0x100000u,g_ram,
      RtlStateGeneration()))return 1;
  /* A verified menu owns the completed presentation, even if an original
   * loader flag or an outgoing world packet survives this field. Do not let
   * either world presenter replace its exact source-pixel border/content. */
  if(LagoonMenuPresentation_Draw(dst,pitch,field,(size_t)width*4,
      (unsigned)width,(unsigned)height,g_ppu,g_ram,g_config.widescreen))return 1;
  /* The original area-name card is lit mid-load. Show the game's own centre
   * with black margins instead of the black transition hold below. */
  if(area_card(field,(size_t)width*4,width,height)){
    for(unsigned y=0;y<(unsigned)height;++y){
      memset(dst+y*pitch,0,(size_t)width*4);
      if(y<224)memcpy(dst+y*pitch+(size_t)((width-256)/2)*4,field+(size_t)y*width*4+(size_t)((width-256)/2)*4,256*4);
    }
    return 1;
  }
  if(s_present_fallback)
    LagoonWideEntities_BlankField(dst,pitch,(unsigned)width,(unsigned)height);
  else if(s_outdoor_present)for(unsigned y=0;y<(unsigned)height && y<224;++y)
    LagoonWideRaster_MaskRoomRow(dst+y*pitch,(unsigned)width,
        &s_rows[y],s_extent_width,s_extent_height,s_row_known[y]);
  LagoonSceneRenderer_TryPresent(dst,pitch,dst,pitch,(unsigned)width,(unsigned)height,RtlStateGeneration());
  /* A proven incoming field owns its original native center. The independent
   * mosaic class writes margins only after exact native-word agreement; a
   * refused candidate retains the real center with safe blank margins. Never
   * let the outgoing room cache paint over either result during fade-in. */
  if(s_present_incoming_mosaic) {
    LagoonTransition_ObserveIncoming(RtlStateGeneration(),s_completed_frame);
    LagoonZoomTransition77_Reset(&s_zoom_outgoing);
    s_zoom_geometry.valid=0; /* Never carry outgoing placement into a new native source. */
    return 1;
  }
  /* Loader uploads can invalidate the exact world packet halfway through a
   * field. Keep one coherent full-width outgoing canvas during that interval,
   * using the real fade brightness. Incoming world output still needs every
   * original source/layout/character guard before replacing it. */
  LagoonTransition_Apply(dst,pitch,(unsigned)width,(unsigned)height,
      RtlStateGeneration(),!s_present_fallback && s_was_active,
      !!g_ram[0x100e],g_ppu->inidisp,
      LagoonSceneRenderer_ExactRoom(g_ram)?word(0x48e)+1:0,s_completed_frame);
  return 1;
}
