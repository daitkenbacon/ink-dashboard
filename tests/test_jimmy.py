from pathlib import Path
import subprocess,tempfile
from PIL import Image
r=Path(__file__).resolve().parents[1];src=r/'firmware/main';cj=Path(__import__('os').environ['IDF_PATH'])/'components/json/cJSON'
code=r'''
#include <assert.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <time.h>
#include "jimmy_model.h"
#include "jimmy_render.h"
static dashboard_t patch(dashboard_t d,const char *s,uint32_t now,bool want){cJSON *o=cJSON_Parse(s);dashboard_t n;char e[160];bool ok=jimmy_patch(&d,o,now,&n,e,sizeof(e));cJSON_Delete(o);assert(ok==want);return ok?n:d;}
static void render(const char *path,dashboard_t *d,uint32_t now){FILE *f=fopen(path,"wb");assert(f);fprintf(f,"P4\n648 480\n");struct{uint8_t before[32],buf[1296],after[32];}g;for(int y=0;y<480;y+=16){memset(&g,0xa5,sizeof(g));jimmy_render_page(d,now,g.buf,y);for(int j=0;j<32;j++){assert(g.before[j]==0xa5&&g.after[j]==0xa5);}for(int j=0;j<1296;j++)g.buf[j]=~g.buf[j];fwrite(g.buf,1,1296,f);}fclose(f);}
int main(int argc,char **argv){setenv("TZ","CST6CDT,M3.2.0,M11.1.0",1);tzset();uint32_t now=1795707000;dashboard_t d={.schema=JIMMY_SCHEMA};
 d=patch(d,"{\"note\":{\"headline\":\"Your afternoon is clear.\",\"body\":\"A good window for deep work.\"}}",now,true);
 assert(d.note.present&&d.note.expires_at==now+3600);
 patch(d,"{}",now,false);patch(d,"{\"wat\":1}",now,false);patch(d,"{\"note\":{},\"note\":null}",now,false);
 patch(d,"{\"note\":{\"headline\":\"x\",\"ttl\":1.5}}",now,false);patch(d,"{\"note\":{\"headline\":\"x\",\"ttl\":0}}",now,false);
 patch(d,"{\"note\":{\"headline\":\"x\",\"extra\":true}}",now,false);patch(d,"{\"note\":{\"headline\":\"snow ☃\"}}",now,false);
 patch(d,"{\"note\":null}",100,false);
 char json[600];snprintf(json,sizeof(json),"{\"weather\":{\"location\":\"Springfield\",\"condition\":\"partly_cloudy\",\"unit\":\"F\",\"temperature\":58,\"high\":62,\"low\":43,\"observed_at\":%u,\"expires_at\":%u}}",now,now+7200);d=patch(d,json,now,true);assert(d.note.present);
 snprintf(json,sizeof(json),"{\"meeting\":{\"title\":\"Design review\",\"location\":\"Zoom\",\"start\":%u,\"end\":%u}}",now+3600,now+5400);d=patch(d,json,now,true);assert(!jimmy_meeting_leads(&d,now));assert(jimmy_meeting_leads(&d,now+1800));assert(jimmy_meeting_leads(&d,now+3600));assert(!jimmy_meeting_leads(&d,now+5400));assert(!jimmy_fresh(now+3600,d.note.observed_at,d.note.expires_at));
 cJSON *o=jimmy_json(&d,now);assert(cJSON_IsObject(o));assert(!strcmp(cJSON_GetObjectItem(o,"timezone")->valuestring,getenv("TZ")));cJSON_Delete(o);
 render(argv[1],&d,now);render(argv[2],&d,now+1800);render(argv[3],&d,now+8000);
 dashboard_t blank=patch(d,"{\"weather\":null,\"meeting\":null,\"note\":null}",now,true);assert(!blank.note.present&&!blank.weather.present&&!blank.meeting.present);render(argv[4],&blank,now);
 memset(d.note.headline,'W',sizeof(d.note.headline)-1);d.note.headline[sizeof(d.note.headline)-1]=0;memset(d.note.body,'W',sizeof(d.note.body)-1);d.note.body[sizeof(d.note.body)-1]=0;d.weather.temperature=-150;d.weather.high=200;d.weather.low=-150;strcpy(d.weather.condition,"storm");render(argv[5],&d,now);
 puts("PASS: partial updates, atomic rejection, clear, freshness, meeting boundaries, 5 renderer fixtures and guards");}
'''
out=r/'test-output';out.mkdir(exist_ok=True)
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'test.c').write_text(code)
 subprocess.run(['clang','-g','-fsanitize=address,undefined','-I',str(src),'-I',str(cj),str(p/'test.c'),str(src/'jimmy_model.c'),str(src/'jimmy_render.c'),str(src/'jimmy_fonts.c'),str(cj/'cJSON.c'),'-lm','-o',str(p/'test')],check=True)
 names=['note','meeting','expired','empty','long-text']
 subprocess.run([str(p/'test')]+[str(out/(n+'.pbm')) for n in names],check=True)
 for n in names:Image.open(out/(n+'.pbm')).save(out/(n+'.png'))
