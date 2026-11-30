from pathlib import Path
import subprocess,tempfile
r=Path(__file__).resolve().parents[1];src=r/'firmware/main';cj=Path(__import__('os').environ['IDF_PATH'])/'components/json/cJSON'
code=r'''
#include "feeds.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
int main(){
 uint32_t now=1800000000;feed_config_t c={.schema=1,.weather=true};strcpy(c.location,"Test");strcpy(c.unit,"F");
 cJSON *j=cJSON_Parse("{\"current_units\":{\"temperature_2m\":\"°F\"},\"current\":{\"temperature_2m\":60.4,\"weather_code\":95,\"time\":1800000000},\"daily\":{\"temperature_2m_max\":[65.5],\"temperature_2m_min\":[40.3]}}");
 weather_t w;assert(feed_weather(j,&c,now,&w));assert(w.temperature==60&&w.high==66&&!strcmp(w.condition,"storm"));assert(!feed_weather(j,&c,now+4000,&w));cJSON_Delete(j);
 j=cJSON_Parse("{\"weather\":true,\"latitude\":100}");feed_config_t old=c;assert(!feed_config_patch(&c,j));assert(!memcmp(&c,&old,sizeof(c)));cJSON_Delete(j);
 assert(feed_url_valid("https://script.google.com/macros/s/example/exec"));assert(!feed_url_valid("https://script.google.com.evil.test/macros/s/example/exec"));assert(!feed_url_valid("http://script.google.com/macros/s/example/exec"));assert(!feed_url_valid("https://script.google.com/macros/s/example/exec?key=secret"));
 j=cJSON_Parse("{\"version\":1,\"generated_at\":1800000000,\"events\":[{\"id\":\"a\",\"title\":\"Test meeting\",\"location\":\"Room\",\"start\":1800000300,\"end\":1800000900}]}");calendar_cache_t caches[2]={0};assert(feed_calendar(j,now,&caches[0]));assert(!feed_calendar(j,now+1000,&caches[1]));cJSON_Delete(j);c.calendar[0].enabled=true;strcpy(c.calendar[0].label,"Work");meeting_t m=feed_next(caches,&c,now);assert(m.present&&m.start==1800000300&&!strcmp(m.location,"Work / Room"));assert(!feed_next(caches,&c,now+1000).present);assert(!feed_next(caches,&c,now+2000).present);
 j=cJSON_Parse("{\"version\":1,\"generated_at\":1800000000,\"events\":[]}");assert(feed_calendar(j,now,&caches[0]));assert(!feed_next(caches,&c,now).present);cJSON_Delete(j);
 puts("PASS: weather freshness/units/rounding, atomic settings, URL restrictions, agenda expiry/cancellation/merge");
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'test.c').write_text(code)
 subprocess.run(['clang','-g','-fsanitize=address,undefined','-I',str(src),'-I',str(cj),str(p/'test.c'),str(src/'feeds_model.c'),str(cj/'cJSON.c'),'-lm','-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
