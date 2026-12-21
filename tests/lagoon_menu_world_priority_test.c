/* Protocol test: synthetic menu callback, real DrawFrame/transition cache.
 * Actual menu identity/resources have their separate captured-panel test. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "lagoon_widescreen.h"
#include "lagoon_wide_entities.h"
#include "lagoon_wide_spell3.h"
#include "lagoon_menu_presentation.h"
#include "lagoon_scene_renderer.h"
#include "lagoon_transition_present.h"
#include "lagoon_wide_raster.h"
#include "common_rtl.h"
#include "config.h"
#include "widescreen.h"
#include "snes/ppu.h"
uint8 g_ram[0x20000]; const uint8 *g_rom; Ppu *g_ppu; Config g_config;
static int s_present_fallback,s_was_active,s_outdoor_present,s_present_incoming_mosaic;
static LagoonWideRasterRow s_rows[224];
static uint8_t s_row_known[224];
static unsigned s_extent_width,s_extent_height,s_completed_frame;
static unsigned word(unsigned a){return g_ram[a]|g_ram[a+1]<<8;}
static unsigned menu,scene_calls,blank_calls;
static uint32_t field[800*224],dst[800*224];static Ppu ppu;
uint64_t RtlStateGeneration(void){return 7;}
void RtlWidescreenPresent(uint8_t*d,size_t p,const uint8_t*s,int w,int h){for(int y=0;y<h;y++)memcpy(d+y*p,s+y*w*4,w*4);}
int LagoonWideSpell3_DrawMargins(uint8_t*d,size_t p,unsigned w,unsigned h,const Ppu*p2,const uint8_t*r,size_t z,const uint8_t*ram,uint64_t g){(void)d;(void)p;(void)w;(void)h;(void)p2;(void)r;(void)z;(void)ram;(void)g;return 0;}
int LagoonMenuPresentation_Draw(uint8_t*d,size_t p,const uint8_t*s,size_t sp,unsigned w,unsigned h,const Ppu*ppu2,const uint8_t*r,int wide){(void)s;(void)sp;(void)ppu2;(void)r;if(!menu||!wide)return 0;for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++)((uint32_t*)(d+y*p))[x]=0xff102030;return 1;}
void LagoonWideEntities_BlankField(uint8_t*d,size_t p,unsigned w,unsigned h){blank_calls++;unsigned left=(w-256)/2;for(unsigned y=0;y<h;y++){memset(d+y*p,0,left*4);memset(d+y*p+(left+256)*4,0,(w-left-256)*4);}}
int LagoonSceneRenderer_TryPresent(uint8_t*d,size_t p,const uint8_t*r,size_t rp,unsigned w,unsigned h,uint64_t g){(void)d;(void)p;(void)r;(void)rp;(void)w;(void)h;(void)g;scene_calls++;return 0;}
int LagoonSceneRenderer_ExactRoom(const uint8_t*r){(void)r;return 1;}
#include "lagoon_zoom_transition77.h"
static LagoonZoomTransition77 s_zoom_outgoing;static struct{unsigned valid;}s_zoom_geometry;
#include "../src/lagoon_area_card.c"
static int area_card(const uint8_t *f,size_t p,int w,int h){
  return f&&g_ppu&&g_ram[0x100e]&&!(g_ppu->inidisp&0x80)&&(g_ppu->inidisp&15)&&w>=256&&h>=224&&
      LagoonAreaCard_Identify(f+(size_t)((w-256)/2)*4,p);
}
#include "lagoon_draw_frame_under_test.inc"
int main(void){
 g_ppu=&ppu;g_ppu->inidisp=15;unsigned checks=0;
 s_extent_width=s_extent_height=2048;
 for(unsigned y=0;y<224;y++){
  s_rows[y]=(LagoonWideRasterRow){{512,512},{512+(int)y,512+(int)y}};
  s_row_known[y]=2;
 }
 for(unsigned w=256;w<=800;w+=34)for(unsigned vector=0;vector<4;vector++){
  unsigned fallback=!(vector&1),loading=!(vector&2);
  size_t pitch=w*4;g_config.widescreen=1;s_present_fallback=fallback;s_was_active=1;s_outdoor_present=1;s_present_incoming_mosaic=0;s_completed_frame=2;g_ram[0x100e]=loading?255:0;g_ram[0x48e]=1;
  for(unsigned i=0;i<w*224;i++)field[i]=0xff345678;
  LagoonTransition_Reset();assert(!LagoonTransition_Apply((uint8_t*)field,pitch,w,224,7,1,0,15,1,1));
  menu=1;scene_calls=blank_calls=0;
  assert(LagoonWide_DrawFrame((uint8_t*)dst,pitch,(uint8_t*)field,w,224,1));
  for(unsigned i=0;i<w*224;i++)assert(dst[i]==0xff102030);
  assert(!scene_calls&&!blank_calls);
  /* Unknown/mutated panels retain normal world/fallback/loader policy. */
  menu=0;s_present_fallback=1;s_outdoor_present=0;
  assert(LagoonWide_DrawFrame((uint8_t*)dst,pitch,(uint8_t*)field,w,224,1));assert(scene_calls==1&&blank_calls==1);
  for(unsigned i=0;i<w*224;i++)assert(dst[i]==0xff345678);
  /* The original loader's blank then bright register bounce cannot bring
   * the completed doorway back over incomplete incoming graphics. */
  g_ram[0x100e]=255;g_ppu->inidisp=128;s_completed_frame=3;
  assert(LagoonWide_DrawFrame((uint8_t*)dst,pitch,(uint8_t*)field,w,224,1));
  for(unsigned i=0;i<w*224;i++)assert(dst[i]==0xff000000);
  g_ppu->inidisp=15;s_completed_frame=4;
  assert(LagoonWide_DrawFrame((uint8_t*)dst,pitch,(uint8_t*)field,w,224,1));
  for(unsigned i=0;i<w*224;i++)assert(dst[i]==0xff000000);
  /* The original area-name card is the one lit loader field that is shown:
   * black except a short centred word. Its native centre owns the output,
   * with black margins, even after the held black above. */
  {unsigned c0=(w-256)/2;for(unsigned i=0;i<w*224;i++)field[i]=0xff000000;
   for(unsigned y=104;y<112;y++)for(unsigned x=c0+100;x<c0+156;x+=2)field[y*w+x]=0xffe0e0e0;
   field[110*w+c0+3]=0;scene_calls=blank_calls=0;
   for(unsigned x=0;x<c0;x++)field[50*w+x]=0xff00ff00; /* margin garbage is never shown */
   assert(LagoonWide_DrawFrame((uint8_t*)dst,pitch,(uint8_t*)field,w,224,1));
   for(unsigned y=0;y<224;y++)for(unsigned x=0;x<w;x++)
     assert(dst[y*w+x]==(x>=c0&&x<c0+256?field[y*w+x]:0));
   assert(!scene_calls&&!blank_calls);
   /* Not loading, forced blank, or a fuller picture: the card path refuses. */
   g_ram[0x100e]=0;assert(!area_card((uint8_t*)field,pitch,(int)w,224));g_ram[0x100e]=255;
   g_ppu->inidisp=0x8f;assert(!area_card((uint8_t*)field,pitch,(int)w,224));g_ppu->inidisp=15;
   field[10*w+c0+128]=0xffe0e0e0;assert(!area_card((uint8_t*)field,pitch,(int)w,224));
   for(unsigned i=0;i<w*224;i++)field[i]=0xff000000;
   for(unsigned y=104;y<112;y++)for(unsigned x=c0+20;x<c0+76;x++)field[y*w+x]=0xffe0e0e0; /* off-centre */
   assert(!area_card((uint8_t*)field,pitch,(int)w,224));
   for(unsigned y=104;y<112;y++)for(unsigned x=c0+100;x<c0+156;x++)field[y*w+x]=0xff000000|(x*7919u&0xffffff); /* many colours */
   assert(!area_card((uint8_t*)field,pitch,(int)w,224));}
  /* Proven incoming source with a refused independent mosaic packet still
   * preserves the current native center; no old-room canvas may replace it. */
  s_present_incoming_mosaic=1;for(unsigned i=0;i<w*224;i++)field[i]=0xffabcdef;
  assert(LagoonWide_DrawFrame((uint8_t*)dst,pitch,(uint8_t*)field,w,224,1));
  unsigned left=(w-256)/2;for(unsigned y=0;y<224;y++)for(unsigned x=0;x<w;x++)
    assert(dst[y*w+x]==(x>=left&&x<left+256?0xffabcdef:0));
  /* Incoming authority is persistent: a later refused field retains its
   * actual native center and cannot revive either old doorway or held black. */
  s_present_incoming_mosaic=0;s_completed_frame=5;
  for(unsigned i=0;i<w*224;i++)field[i]=0xffcdefab;
  assert(LagoonWide_DrawFrame((uint8_t*)dst,pitch,(uint8_t*)field,w,224,1));
  for(unsigned y=0;y<224;y++)for(unsigned x=0;x<w;x++)
    assert(dst[y*w+x]==(x>=left&&x<left+256?0xffcdefab:0));
  g_config.widescreen=0;menu=1;scene_calls=0;assert(!LagoonWide_DrawFrame((uint8_t*)dst,pitch,(uint8_t*)field,w,224,1));assert(!scene_calls);checks++;
 }
 printf("PASS %u protocols: original area-name card shown mid-load with black margins; verified menu and proven incoming native center own output across loading/idle, active/fallback,256..800; refused mosaic keeps native center/blank margins across later refusal; loader blank never rebrightens old doorway; unknown/disabled fallback preserved\n",checks);return 0;
}
