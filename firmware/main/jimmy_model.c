#include "jimmy_model.h"
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
static const cJSON *get(const cJSON *o,const char *k){return cJSON_GetObjectItemCaseSensitive(o,k);}
static bool keys(const cJSON *o,const char *allowed){
 if(!cJSON_IsObject(o))return false;
 for(const cJSON *a=o->child;a;a=a->next){
  if(!a->string||!a->string[0]||strchr(a->string,'|')){return false;}
  char key[64];snprintf(key,sizeof(key),"|%s|",a->string);
  if(strlen(a->string)>48||!strstr(allowed,key))return false;
  for(const cJSON *b=a->next;b;b=b->next)if(b->string&&!strcmp(a->string,b->string))return false;
 }return true;
}
static bool string(const cJSON *o,const char *key,char *dst,size_t cap,bool required){
 const cJSON *v=get(o,key);if(!v&&!required){dst[0]=0;return true;}
 if(!cJSON_IsString(v)||strlen(v->valuestring)>=cap||(required&&!v->valuestring[0]))return false;
 for(const unsigned char *p=(void*)v->valuestring;*p;p++)if(*p<32||*p>126)return false;
 strcpy(dst,v->valuestring);return true;
}
static bool integer(const cJSON *o,const char *key,double min,double max,uint32_t *out){
 const cJSON *v=get(o,key);if(!cJSON_IsNumber(v)||!isfinite(v->valuedouble)||v->valuedouble<min||v->valuedouble>max||floor(v->valuedouble)!=v->valuedouble)return false;*out=(uint32_t)v->valuedouble;return true;
}
static bool temp(const cJSON *o,const char *key,int *out){const cJSON *v=get(o,key);if(!cJSON_IsNumber(v)||v->valuedouble < -150||v->valuedouble>200||floor(v->valuedouble)!=v->valuedouble)return false;*out=(int)v->valuedouble;return true;}
bool jimmy_fresh(uint32_t now,uint32_t observed,uint32_t expires){return now>=1700000000 && observed>=1700000000 && observed<=now+300 && now<expires;}
bool jimmy_meeting_leads(const dashboard_t *d,uint32_t now){const meeting_t *m=&d->meeting;return m->present&&jimmy_fresh(now,m->observed_at,m->expires_at)&&now+1800>=m->start&&now<m->end;}
bool jimmy_patch(const dashboard_t *old,const cJSON *json,uint32_t now,dashboard_t *next,char *error,size_t cap){
 #define BAD(msg) do {snprintf(error,cap,"%s",msg);return false;}while(0)
 if(now<1700000000)BAD("Clock not synchronized");
 if(!keys(json,"|weather||meeting||note|")||!json->child)BAD("Supply weather, meeting, or note; null clears a section");
 *next=*old;next->schema=JIMMY_SCHEMA;
 const cJSON *v=get(json,"weather");
 if(v){weather_t w={0};if(!cJSON_IsNull(v)){
  if(!keys(v,"|location||condition||unit||temperature||high||low||observed_at||expires_at|")||!string(v,"location",w.location,sizeof(w.location),true)||!string(v,"condition",w.condition,sizeof(w.condition),true)||!string(v,"unit",w.unit,sizeof(w.unit),true)||!temp(v,"temperature",&w.temperature)||!temp(v,"high",&w.high)||!temp(v,"low",&w.low)||w.low>w.high)BAD("Invalid weather fields or temperatures");
  char condition[24];snprintf(condition,sizeof(condition),"|%s|",w.condition);
  if(!strstr("|clear||partly_cloudy||cloudy||rain||snow||storm||fog||unknown|",condition)||!strchr("FC",w.unit[0]))BAD("Invalid weather condition or unit");
  if(!integer(v,"observed_at",1700000000,now+300,&w.observed_at)||!integer(v,"expires_at",now+1,now+86400,&w.expires_at)||w.expires_at<=w.observed_at)BAD("Weather needs valid source observed_at and expires_at (within 24h)");
  w.present=true;
 }next->weather=w;}
 v=get(json,"meeting");
 if(v){meeting_t m={0};if(!cJSON_IsNull(v)){
  if(!keys(v,"|title||location||start||end||observed_at||expires_at|")||!string(v,"title",m.title,sizeof(m.title),true)||!string(v,"location",m.location,sizeof(m.location),false)||!integer(v,"start",1700000000,4102444800u,&m.start)||!integer(v,"end",m.start+1.0,4102444800u,&m.end)||m.end-m.start>86400||m.end<=now)BAD("Meeting needs title, start/end Unix seconds; duration <=24h, end in future");
  m.observed_at=now;m.expires_at=now+21600;if(m.expires_at>m.end)m.expires_at=m.end;
  if(get(v,"observed_at")&&!integer(v,"observed_at",1700000000,now+300,&m.observed_at))BAD("Invalid meeting observed_at");
  if(get(v,"expires_at")&&!integer(v,"expires_at",now+1,now+604800,&m.expires_at))BAD("Invalid meeting expires_at");
  if(m.expires_at>m.end){m.expires_at=m.end;}
  if(m.expires_at<=m.observed_at)BAD("Invalid meeting freshness interval");
  m.present=true;
 }next->meeting=m;}
 v=get(json,"note");
 if(v){note_t n={0};if(!cJSON_IsNull(v)){
  if(!keys(v,"|headline||body||ttl||observed_at|")||!string(v,"headline",n.headline,sizeof(n.headline),true)||!string(v,"body",n.body,sizeof(n.body),false))BAD("Note: printable ASCII headline 1..72, body 0..120");
  uint32_t ttl=3600;n.observed_at=now;
  if(get(v,"ttl")&&!integer(v,"ttl",1,604800,&ttl))BAD("Note ttl must be 1..604800 seconds");
  if(get(v,"observed_at")&&!integer(v,"observed_at",1700000000,now+300,&n.observed_at))BAD("Invalid note observed_at");
  n.expires_at=n.observed_at+ttl;if(n.expires_at<=now)BAD("Note is already expired");n.present=true;
 }next->note=n;}
 return true;
 #undef BAD
}
cJSON *jimmy_json(const dashboard_t *d,uint32_t now){
 cJSON *o=cJSON_CreateObject(),*v;
 #define S(k,val) cJSON_AddStringToObject(v,k,val)
 #define N(k,val) cJSON_AddNumberToObject(v,k,val)
 #define B(k,val) cJSON_AddBoolToObject(v,k,val)
 cJSON_AddNumberToObject(o,"schema",JIMMY_SCHEMA);cJSON_AddStringToObject(o,"timezone",getenv("TZ")?getenv("TZ"):"UTC0");
 if(d->weather.present){const weather_t *w=&d->weather;v=cJSON_AddObjectToObject(o,"weather");S("location",w->location);S("condition",w->condition);S("unit",w->unit);N("temperature",w->temperature);N("high",w->high);N("low",w->low);N("observed_at",w->observed_at);N("expires_at",w->expires_at);B("stale",!jimmy_fresh(now,w->observed_at,w->expires_at));}else cJSON_AddNullToObject(o,"weather");
 if(d->meeting.present){const meeting_t *m=&d->meeting;v=cJSON_AddObjectToObject(o,"meeting");S("title",m->title);S("location",m->location);N("start",m->start);N("end",m->end);N("observed_at",m->observed_at);N("expires_at",m->expires_at);B("stale",!jimmy_fresh(now,m->observed_at,m->expires_at));}else cJSON_AddNullToObject(o,"meeting");
 if(d->note.present){const note_t *n=&d->note;v=cJSON_AddObjectToObject(o,"note");S("headline",n->headline);S("body",n->body);N("observed_at",n->observed_at);N("expires_at",n->expires_at);B("stale",!jimmy_fresh(now,n->observed_at,n->expires_at));}else cJSON_AddNullToObject(o,"note");
 cJSON_AddStringToObject(o,"lead",jimmy_meeting_leads(d,now)?"meeting":"note");return o;
}
