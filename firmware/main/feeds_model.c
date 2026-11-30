#include "feeds.h"
#include <string.h>
#include <stdio.h>
#include <math.h>
static const cJSON *get(const cJSON *o,const char *k){return cJSON_GetObjectItemCaseSensitive(o,k);}
static bool num(const cJSON *v,double lo,double hi){return cJSON_IsNumber(v)&&isfinite(v->valuedouble)&&v->valuedouble>=lo&&v->valuedouble<=hi;}
static bool integer(const cJSON *v,double lo,double hi){return num(v,lo,hi)&&v->valuedouble==floor(v->valuedouble);}
static bool text(const cJSON *v,char *dst,size_t n){if(!cJSON_IsString(v)||strlen(v->valuestring)>=n)return false;for(const unsigned char *p=(void*)v->valuestring;*p;p++)if(*p<32||*p>126)return false;strcpy(dst,v->valuestring);return true;}
bool feed_url_valid(const char *url){
 const char *prefix="https://script.google.com/macros/s/";size_t n=strlen(prefix),z=strlen(url);
 if(z<n+6||z>=FEED_URL_MAX||strncmp(url,prefix,n)||strcmp(url+z-5,"/exec"))return false;
 for(size_t i=n;i<z-5;i++)if(!((url[i]>='A'&&url[i]<='Z')||(url[i]>='a'&&url[i]<='z')||(url[i]>='0'&&url[i]<='9')||url[i]=='-'||url[i]=='_'))return false;
 return true;
}
bool feed_config_patch(feed_config_t *c,const cJSON *j){
 if(!cJSON_IsObject(j))return false;
 feed_config_t n=*c;const cJSON *v=get(j,"weather");
 if(v){if(!cJSON_IsBool(v))return false;n.weather=cJSON_IsTrue(v);}
 v=get(j,"latitude");if(v){if(!num(v,-90,90))return false;n.latitude=v->valuedouble;}
 v=get(j,"longitude");if(v){if(!num(v,-180,180))return false;n.longitude=v->valuedouble;}
 v=get(j,"location");if(v&&!text(v,n.location,sizeof(n.location)))return false;
 v=get(j,"unit");if(v&&(!text(v,n.unit,sizeof(n.unit))||(strcmp(n.unit,"F")&&strcmp(n.unit,"C"))))return false;
 v=get(j,"timezone");if(v){if(!text(v,n.timezone,sizeof(n.timezone))||!n.timezone[0])return false;}
 v=get(j,"calendars");if(v){
  if(!cJSON_IsArray(v)||cJSON_GetArraySize(v)!=2)return false;
  for(int i=0;i<2;i++){const cJSON *o=cJSON_GetArrayItem(v,i),*a;if(!cJSON_IsObject(o))return false;
   a=get(o,"enabled");if(a){if(!cJSON_IsBool(a))return false;n.calendar[i].enabled=cJSON_IsTrue(a);}
   a=get(o,"url");if(a&&!text(a,n.calendar[i].url,sizeof(n.calendar[i].url)))return false;
   a=get(o,"key");if(a){if(!cJSON_IsString(a))return false;if(a->valuestring[0]&&!text(a,n.calendar[i].key,sizeof(n.calendar[i].key)))return false;}
   a=get(o,"label");if(a&&!text(a,n.calendar[i].label,sizeof(n.calendar[i].label)))return false;
   if(n.calendar[i].enabled&&(!feed_url_valid(n.calendar[i].url)||strlen(n.calendar[i].key)<32))return false;
  }
 }
 if(n.weather&&(!n.location[0]||!n.unit[0]))return false;
 n.schema=1;*c=n;return true;
}
bool feed_weather(const cJSON *j,const feed_config_t *c,uint32_t now,weather_t *out){
 const cJSON *cur=get(j,"current"),*daily=get(j,"daily"),*units=get(j,"current_units");
 const cJSON *t=get(cur,"temperature_2m"),*code=get(cur,"weather_code"),*ts=get(cur,"time");
 const cJSON *hi=cJSON_GetArrayItem(get(daily,"temperature_2m_max"),0),*lo=cJSON_GetArrayItem(get(daily,"temperature_2m_min"),0);
 const cJSON *u=get(units,"temperature_2m");
 if(!cJSON_IsString(u)||strcmp(u->valuestring,c->unit[0]=='F'?"\xc2\xb0" "F":"\xc2\xb0" "C"))return false;
 if(!num(t,-150,200)||!num(hi,-150,200)||!num(lo,-150,200)||hi->valuedouble<lo->valuedouble||!integer(code,0,99)||!integer(ts,1700000000,now+300)||ts->valuedouble+3600<=now)return false;
 weather_t w={.present=true,.temperature=lround(t->valuedouble),.high=lround(hi->valuedouble),.low=lround(lo->valuedouble),.observed_at=(uint32_t)ts->valuedouble,.expires_at=(uint32_t)ts->valuedouble+3600};
 snprintf(w.location,sizeof(w.location),"%s",c->location);snprintf(w.unit,sizeof(w.unit),"%s",c->unit);
 int k=code->valueint;const char *condition=k==0?"clear":k<=2?"partly_cloudy":k==3?"cloudy":k==45||k==48?"fog":k>=95?"storm":(k>=71&&k<=77)||k==85||k==86?"snow":(k>=51&&k<=67)||(k>=80&&k<=82)?"rain":"unknown";
 snprintf(w.condition,sizeof(w.condition),"%s",condition);*out=w;return true;
}
bool feed_calendar(const cJSON *j,uint32_t now,calendar_cache_t *out){
 const cJSON *version=get(j,"version"),*ts=get(j,"generated_at"),*a=get(j,"events");
 if(!integer(version,1,1)||!integer(ts,1700000000,now+300)||ts->valuedouble+900<=now||!cJSON_IsArray(a)||cJSON_GetArraySize(a)>FEED_EVENTS)return false;
 calendar_cache_t c={.valid=true,.fetched_at=(uint32_t)ts->valuedouble};
 for(const cJSON *v=a->child;v;v=v->next){feed_event_t *e=&c.events[c.count];
  const cJSON *start=get(v,"start"),*end=get(v,"end");
  if(!text(get(v,"id"),e->id,sizeof(e->id))||!text(get(v,"title"),e->title,sizeof(e->title))||!e->title[0]||!text(get(v,"location"),e->location,sizeof(e->location))||!integer(start,1700000000,4102444800u)||!integer(end,start->valuedouble+1,4102444800u)||end->valuedouble-start->valuedouble>86400)return false;
  e->start=(uint32_t)start->valuedouble;e->end=(uint32_t)end->valuedouble;c.count++;
 }
 *out=c;return true;
}
meeting_t feed_next(const calendar_cache_t caches[2],const feed_config_t *config,uint32_t now){
 meeting_t best={0};
 for(int i=0;i<2;i++){const calendar_cache_t *c=&caches[i];if(!config->calendar[i].enabled||!c->valid||c->fetched_at>now+300||now>=c->fetched_at+1800)continue;
  for(unsigned k=0;k<c->count;k++){const feed_event_t *e=&c->events[k];if(e->end<=now||(best.present&&e->start>=best.start))continue;
   best=(meeting_t){.present=true,.start=e->start,.end=e->end,.observed_at=c->fetched_at,.expires_at=c->fetched_at+1800};if(best.expires_at>e->end)best.expires_at=e->end;
   snprintf(best.title,sizeof(best.title),"%s",e->title);snprintf(best.location,sizeof(best.location),"%.11s%s%.17s",config->calendar[i].label,e->location[0]?" / ":"",e->location);
  }
 }return best;
}
