#include "lagoon_area_card.h"
#include <string.h>

enum { CARD_MAX_ROWS=40, CARD_MIN_PIXELS=12, CARD_MAX_PIXELS=4096, CARD_CENTER_SLACK=16 };

int LagoonAreaCard_Identify(const uint8_t *native,size_t pitch){
  if(!native||pitch<256*4)return 0;
  unsigned count=0,colors=0,min_x=256,max_x=0,min_y=224,max_y=0;
  uint32_t palette[3]={0,0,0};
  for(unsigned y=0;y<224;++y){
    const uint8_t *row=native+(size_t)y*pitch;
    for(unsigned x=0;x<256;++x){
      uint32_t c;memcpy(&c,row+x*4,4);c&=0xffffffu;
      if(!c)continue;
      unsigned i=0;while(i<colors&&palette[i]!=c)++i;
      if(i==colors){if(colors==3)return 0;palette[colors++]=c;}
      if(++count>CARD_MAX_PIXELS)return 0;
      if(x<min_x)min_x=x;if(x>max_x)max_x=x;
      if(y<min_y)min_y=y;if(y>max_y)max_y=y;
      if(max_y-min_y>=CARD_MAX_ROWS)return 0;
    }
  }
  if(count<CARD_MIN_PIXELS)return 0;
  int left=(int)min_x,right=255-(int)max_x;
  return left-right<=CARD_CENTER_SLACK&&right-left<=CARD_CENTER_SLACK;
}
