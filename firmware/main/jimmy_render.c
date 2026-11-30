#include "jimmy_render.h"
#include "jimmy_fonts.h"
#include <string.h>
#include <stdio.h>
#include <time.h>
#include <stdlib.h>
#include <ctype.h>
/* Pure strip renderer: no globals, allocations, networking, or full-frame buffer. */
typedef struct {uint8_t *buf;int page_y;} canvas_t;
static void pixel(canvas_t *c,int x,int y,bool white){if(x<0||x>=648||y<c->page_y||y>=c->page_y+16||y>=480)return;uint8_t *p=&c->buf[(y-c->page_y)*81+x/8];if(white)*p|=128>>(x%8);else *p&=~(128>>(x%8));}
static void box(canvas_t *c,int x,int y,int w,int h,int radius,bool white){
 int y0=y>c->page_y?y:c->page_y,y1=y+h<c->page_y+16?y+h:c->page_y+16;
 for(int j=y0;j<y1;j++)for(int i=x;i<x+w;i++){
  int cx=i<x+radius?x+radius:i>=x+w-radius?x+w-radius-1:i;
  int cy=j<y+radius?y+radius:j>=y+h-radius?y+h-radius-1:j;
  if((i-cx)*(i-cx)+(j-cy)*(j-cy)<=radius*radius)pixel(c,i,j,white);
 }
}
static void line(canvas_t *c,int x0,int y0,int x1,int y1,int thick){
 int dx=abs(x1-x0),sx=x0<x1?1:-1,dy=-abs(y1-y0),sy=y0<y1?1:-1,err=dx+dy;
 for(;;){box(c,x0,y0,thick,thick,0,false);if(x0==x1&&y0==y1)break;int e=2*err;if(e>=dy){err+=dy;x0+=sx;}if(e<=dx){err+=dx;y0+=sy;}}
}
static int width(const char *s,const bitmap_font_t *f){int w=0;for(;*s;s++){unsigned char v=*s;w+=f->glyphs[(v>=32&&v<=126?v:'?')-32].advance;}return w;}
static void text(canvas_t *c,int x,int y,const char *s,const bitmap_font_t *f,bool white){
 for(;*s;s++){unsigned char v=*s;const glyph_t *g=&f->glyphs[(v>=32&&v<=126?v:'?')-32];
  if(y+g->y<c->page_y+16&&y+g->y+g->h>c->page_y)for(int j=0;j<g->h;j++)for(int i=0;i<g->w;i++)if(f->bits[g->offset+j*((g->w+7)/8)+i/8]&(128>>(i%8)))pixel(c,x+g->x+i,y+g->y+j,white);
  x+=g->advance;
 }
}
static void wrap(canvas_t *c,int x,int y,int max_width,int rows,int step,const char *s,const bitmap_font_t *f,bool white){
 for(int row=0;row<rows&&*s;row++){
  char b[192];size_t n=0,last_space=0;int w=0;
  while(s[n]&&n<sizeof(b)-4){unsigned char ch=s[n];int a=f->glyphs[(ch>=32&&ch<=126?ch:'?')-32].advance;if(w+a>max_width)break;w+=a;if(ch==' ')last_space=n;n++;}
  if(s[n]&&last_space){n=last_space;}
  if(!n)n=1;
  memcpy(b,s,n);b[n]=0;s+=n;while(*s==' ')s++;
  if(row==rows-1&&*s){while(n&&width(b,f)+width("...",f)>max_width)b[--n]=0;strcat(b,"...");}
  text(c,x,y+row*step,b,f,white);
 }
}
static void clock_text(uint32_t stamp,char *dst,size_t cap,const char *fmt){time_t t=stamp;struct tm tm;localtime_r(&t,&tm);strftime(dst,cap,fmt,&tm);}
static void weather_icon(canvas_t *c,const char *condition){
 if(!strcmp(condition,"unknown")){text(c,412,49,"?",&jf_headline,false);return;}
 bool sun=!strcmp(condition,"clear")||!strcmp(condition,"partly_cloudy");
 if(sun){box(c,394,41,29,29,14,false);box(c,397,44,23,23,11,true);line(c,408,26,408,32,3);line(c,380,54,386,54,3);line(c,387,33,391,37,3);line(c,427,33,423,37,3);}
 if(strcmp(condition,"clear")){
  box(c,394,63,62,27,13,false);box(c,411,48,32,41,15,false);box(c,397,66,56,21,10,true);box(c,414,51,26,34,12,true);box(c,404,72,41,15,0,true);
  if(!strcmp(condition,"rain")||!strcmp(condition,"storm")){line(c,405,98,402,105,2);line(c,424,98,421,105,2);line(c,443,98,440,105,2);}
  if(!strcmp(condition,"snow")){text(c,400,89,"* * *",&jf_meta,false);}
  if(!strcmp(condition,"fog")){line(c,393,97,454,97,2);line(c,402,104,445,104,2);}
 }
}
uint32_t jimmy_visual_state(const dashboard_t *d,uint32_t now){
 uint32_t v=now>=1700000000?1:0;
 if(d->weather.present&&jimmy_fresh(now,d->weather.observed_at,d->weather.expires_at))v|=2;
 if(d->note.present&&jimmy_fresh(now,d->note.observed_at,d->note.expires_at))v|=4;
 if(d->meeting.present&&jimmy_fresh(now,d->meeting.observed_at,d->meeting.expires_at))v|=8;
 if(jimmy_meeting_leads(d,now))v|=16;
 if(d->meeting.present&&now>=d->meeting.start)v|=32;
 if(d->meeting.present&&now>=d->meeting.end)v|=64;
 return v;
}
void jimmy_render_page(const dashboard_t *d,uint32_t now,uint8_t *buf,int page_y){
 memset(buf,255,81*16);canvas_t cv={buf,page_y},*c=&cv;char b[192];uint32_t flags=jimmy_visual_state(d,now);
 if(flags&1){clock_text(now,b,sizeof(b),"%A");for(char *p=b;*p;p++)*p=toupper((unsigned char)*p);text(c,28,17,b,&jf_meta,false);clock_text(now,b,sizeof(b),"%B %d");text(c,28,45,b,&jf_medium,false);}else {text(c,28,20,"DESK COMPANION",&jf_meta,false);text(c,28,53,"Syncing clock",&jf_medium,false);}
 wrap(c,28,94,330,1,16,d->weather.present?d->weather.location:"LOCAL WEATHER",&jf_tiny,false);
 if(d->weather.present){weather_icon(c,d->weather.condition);snprintf(b,sizeof(b),"%d %s",d->weather.temperature,d->weather.unit);text(c,480,12,b,&jf_weather,false);snprintf(b,sizeof(b),"H %d / L %d",d->weather.high,d->weather.low);text(c,480,81,b,&jf_tiny,false);if(!(flags&2))text(c,480,107,"STALE",&jf_tiny,false);else {snprintf(b,sizeof(b),"%s",d->weather.condition);for(char *p=b;*p;p++)if(*p=='_')*p=' ';text(c,480,107,b,&jf_tiny,false);}}
 else {text(c,410,40,"Weather",&jf_body,false);text(c,410,75,"not available",&jf_meta,false);}
 line(c,28,133,619,133,2);
 bool meeting=jimmy_meeting_leads(d,now);
 if(meeting){
  text(c,28,151,now>=d->meeting.start?"NOW":"UP NEXT",&jf_meta,false);
  clock_text(d->meeting.start,b,sizeof(b),"%I:%M");if(b[0]=='0')memmove(b,b+1,strlen(b));text(c,28,178,b,&jf_time,false);
  clock_text(d->meeting.start,b,sizeof(b),"%p %Z");text(c,29,278,b,&jf_meta,false);
  line(c,268,202,268,310,2);wrap(c,296,194,324,2,38,d->meeting.title,&jf_headline,false);
  wrap(c,296,278,324,1,25,d->meeting.location,&jf_body,false);
  clock_text(d->meeting.end,b,sizeof(b),"Until %I:%M %p");text(c,296,309,b,&jf_tiny,false);
  box(c,24,342,600,97,22,false);text(c,45,351,"JIMMY",&jf_tiny,true);
  if(d->note.present&&(flags&4))wrap(c,45,374,555,2,27,d->note.headline,&jf_medium,true);
  else wrap(c,45,374,555,2,27,d->meeting.location[0]?d->meeting.location:"No meeting location supplied",&jf_medium,true);
 }else {
  box(c,28,159,30,24,8,false);box(c,35,166,4,9,1,true);box(c,47,166,4,9,1,true);
  text(c,70,158,d->note.present&&!(flags&4)?"JIMMY / NOTE EXPIRED":"A NOTE FROM JIMMY",&jf_meta,false);
  const char *headline=d->note.present&&(flags&4)?d->note.headline:"A little space for your day.";
  const char *body=d->note.present&&(flags&4)?d->note.body:"Jimmy can send useful notes here.";
  wrap(c,28,194,592,2,40,headline,&jf_headline,false);wrap(c,28,278,592,2,26,body,&jf_body,false);
  box(c,24,342,600,97,22,false);
  if(d->meeting.present&&(flags&8)&&now<d->meeting.end){clock_text(d->meeting.start,b,sizeof(b),"NEXT / %a %I:%M %p");text(c,45,351,b,&jf_tiny,true);wrap(c,45,375,555,1,30,d->meeting.title,&jf_strip,true);}
  else {text(c,45,351,"CALENDAR",&jf_tiny,true);wrap(c,45,375,555,1,30,d->meeting.present?"Meeting information expired":"No meeting shared by Jimmy",&jf_medium,true);}
 }
 text(c,28,449,"JIMMY / DESK",&jf_tiny,false);
 if(flags&1){clock_text(now,b,sizeof(b),"AS OF %I:%M %p %Z");text(c,620-width(b,&jf_tiny),449,b,&jf_tiny,false);}else text(c,445,449,"CLOCK UNSYNCED",&jf_tiny,false);
}
