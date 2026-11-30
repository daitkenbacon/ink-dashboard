#include "feeds.h"
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <stdio.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "nvs_flash.h"
static feed_config_t config;
static calendar_cache_t caches[2];
static SemaphoreHandle_t mu;
static bool online;
static unsigned generation;
static uint32_t successes[3];
static int errors[3];
static void (*publish)(const weather_t *,const meeting_t *);
void feeds_get_config(feed_config_t *out){xSemaphoreTake(mu,portMAX_DELAY);*out=config;xSemaphoreGive(mu);}
void feeds_network(bool up){xSemaphoreTake(mu,portMAX_DELAY);online=up;xSemaphoreGive(mu);}
void feeds_init(void (*apply)(const weather_t *,const meeting_t *)){
 mu=xSemaphoreCreateMutex();publish=apply;config.schema=1;strcpy(config.unit,"F");strcpy(config.timezone,"UTC0");
 strcpy(config.calendar[0].label,"Personal");strcpy(config.calendar[1].label,"Work");
 nvs_handle_t n;if(nvs_open_from_partition("inkdata","feeds",NVS_READONLY,&n)==ESP_OK){size_t z=sizeof(config);feed_config_t *c=calloc(1,sizeof(*c));if(c&&nvs_get_blob(n,"config",c,&z)==ESP_OK&&z==sizeof(*c)&&c->schema==1)config=*c;free(c);nvs_close(n);}
 setenv("TZ",config.timezone,1);tzset();
}
bool feeds_save(const cJSON *json){
 feed_config_t *c=malloc(sizeof(*c));if(!c)return false;xSemaphoreTake(mu,portMAX_DELAY);*c=config;
 bool ok=feed_config_patch(c,json);nvs_handle_t n;
 if(ok){ok=nvs_open_from_partition("inkdata","feeds",NVS_READWRITE,&n)==ESP_OK;if(ok){ok=nvs_set_blob(n,"config",c,sizeof(*c))==ESP_OK&&nvs_commit(n)==ESP_OK;nvs_close(n);}}
 if(ok){config=*c;generation++;setenv("TZ",config.timezone,1);tzset();}
 memset(c,0,sizeof(*c));free(c);xSemaphoreGive(mu);return ok;
}
cJSON *feeds_settings(void){
 cJSON *o=cJSON_CreateObject();xSemaphoreTake(mu,portMAX_DELAY);
 cJSON_AddBoolToObject(o,"weather",config.weather);cJSON_AddNumberToObject(o,"latitude",config.latitude);cJSON_AddNumberToObject(o,"longitude",config.longitude);cJSON_AddStringToObject(o,"location",config.location);cJSON_AddStringToObject(o,"unit",config.unit);cJSON_AddStringToObject(o,"timezone",config.timezone);
 cJSON *a=cJSON_AddArrayToObject(o,"calendars");for(int i=0;i<2;i++){cJSON *v=cJSON_CreateObject();cJSON_AddBoolToObject(v,"enabled",config.calendar[i].enabled);cJSON_AddStringToObject(v,"url",config.calendar[i].url);cJSON_AddStringToObject(v,"label",config.calendar[i].label);cJSON_AddBoolToObject(v,"key_saved",config.calendar[i].key[0]!=0);cJSON_AddItemToArray(a,v);}xSemaphoreGive(mu);return o;
}
cJSON *feeds_status(void){
 cJSON *o=cJSON_CreateObject();xSemaphoreTake(mu,portMAX_DELAY);cJSON_AddBoolToObject(o,"weather_enabled",config.weather);
 cJSON *a=cJSON_AddArrayToObject(o,"sources");for(int i=0;i<3;i++){cJSON *v=cJSON_CreateObject();cJSON_AddStringToObject(v,"source",i==0?"weather":i==1?"personal":"work");cJSON_AddNumberToObject(v,"last_success",successes[i]);cJSON_AddNumberToObject(v,"last_error",errors[i]);cJSON_AddBoolToObject(v,"enabled",i==0?config.weather:config.calendar[i-1].enabled);cJSON_AddItemToArray(a,v);}xSemaphoreGive(mu);return o;
}
/* Redirects are manual: never forward a calendar key to another origin. */
typedef struct {char location[2048];} response_headers_t;
static esp_err_t headers(esp_http_client_event_t *event){
 response_headers_t *h=event->user_data;
 if(event->event_id==HTTP_EVENT_ON_HEADER&&event->header_key&&!strcasecmp(event->header_key,"Location")){
  if(event->header_value&&strlen(event->header_value)<sizeof(h->location))strcpy(h->location,event->header_value);
 }
 return ESP_OK;
}
static char *download(const char *url,const char *body,int *error){
 char *buf=malloc(8193);if(!buf){*error=-2;return NULL;}
 response_headers_t response={0};
 esp_http_client_config_t c={.event_handler=headers,.user_data=&response,.url=url,.crt_bundle_attach=esp_crt_bundle_attach,.timeout_ms=15000,.buffer_size=1024,.buffer_size_tx=1024,.disable_auto_redirect=true,.keep_alive_enable=false};
 esp_http_client_handle_t h=esp_http_client_init(&c);if(!h){free(buf);*error=-2;return NULL;}
 if(body){esp_http_client_set_method(h,HTTP_METHOD_POST);esp_http_client_set_header(h,"Content-Type","application/json");}
 bool ok=false;int length=body?strlen(body):0;
 for(int hop=0;hop<2;hop++){
  if(esp_http_client_open(h,length)!=ESP_OK)break;
  if(length&&esp_http_client_write(h,body,length)!=length)break;
  if(esp_http_client_fetch_headers(h)<0)break;
  int code=esp_http_client_get_status_code(h);*error=code;
  if((code==302||code==303)&&body&&hop==0){
   const char *location=response.location;const char *allowed="https://script.googleusercontent.com/";if(strncmp(location,allowed,strlen(allowed)))break;
   char *next=strdup(location);if(!next)break;esp_http_client_close(h);
   esp_http_client_set_url(h,next);free(next);esp_http_client_set_method(h,HTTP_METHOD_GET);esp_http_client_delete_header(h,"Content-Type");length=0;continue;
  }
  if(code!=200)break;
  size_t used=0;int got=0;while(used<8192&&(got=esp_http_client_read(h,buf+used,8192-used))>0)used+=got;
  if(got<0||used==8192||!esp_http_client_is_complete_data_received(h))break;
  buf[used]=0;ok=true;*error=0;break;
 }
 esp_http_client_close(h);esp_http_client_cleanup(h);
 if(!ok){if(!*error||*error==200)*error=-3;free(buf);return NULL;}return buf;
}
static void task(void *unused){
 uint32_t due[3]={0};unsigned seen=~0u;uint32_t next_select=0;bool was_online=false;uint32_t online_after=0;
 feed_config_t *c=malloc(sizeof(*c));calendar_cache_t *candidate=malloc(sizeof(*candidate));
 if(!c||!candidate){free(c);free(candidate);vTaskDelete(NULL);return;}
 for(;;){
  uint32_t tick=esp_timer_get_time()/1000000,now=time(NULL);bool net;unsigned gen;
  xSemaphoreTake(mu,portMAX_DELAY);*c=config;gen=generation;net=online;xSemaphoreGive(mu);
  if(net&&!was_online){online_after=tick+30;}
  was_online=net;
  if(gen!=seen){memset(due,0,sizeof(due));memset(caches,0,sizeof(caches));seen=gen;}
  for(int i=0;i<3;i++){
   if(!(i==0?c->weather:c->calendar[i-1].enabled)||tick<due[i]||!net||tick<online_after||now<1700000000)continue;
   if(esp_get_free_heap_size()<60000||heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)<20000){xSemaphoreTake(mu,portMAX_DELAY);errors[i]=-5;xSemaphoreGive(mu);due[i]=tick+30;continue;}
   int err=-1;char *body=NULL,*raw=NULL;char url[512];
   if(i==0){snprintf(url,sizeof(url),"https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f&current=temperature_2m,weather_code&daily=temperature_2m_max,temperature_2m_min&temperature_unit=%s&timezone=auto&timeformat=unixtime&forecast_days=1",c->latitude,c->longitude,c->unit[0]=='F'?"fahrenheit":"celsius");}
   else{snprintf(url,sizeof(url),"%s",c->calendar[i-1].url);cJSON *j=cJSON_CreateObject();cJSON_AddStringToObject(j,"key",c->calendar[i-1].key);body=cJSON_PrintUnformatted(j);cJSON_Delete(j);}
   if(i==0||body)raw=download(url,body,&err);
   if(body){memset(body,0,strlen(body));free(body);}
   cJSON *j=raw?cJSON_ParseWithOpts(raw,NULL,true):NULL;free(raw);bool ok=false;weather_t w={0};
   if(j){ok=i==0?feed_weather(j,c,now,&w):feed_calendar(j,now,candidate);if(!ok)err=-4;}cJSON_Delete(j);
   xSemaphoreTake(mu,portMAX_DELAY);bool current=gen==generation;
   if(current){errors[i]=ok?0:err;if(ok)successes[i]=now;}xSemaphoreGive(mu);
   if(current&&ok){if(i==0)publish(&w,NULL);else caches[i-1]=*candidate;}
   due[i]=tick+(ok?(i==0?900:300):60);vTaskDelay(pdMS_TO_TICKS(1000));
  }
  if(now>=1700000000&&tick>=next_select&&(c->calendar[0].enabled||c->calendar[1].enabled)){
   /* Do not erase a saved agenda before either source has fetched successfully. */
   if(caches[0].valid||caches[1].valid){meeting_t m=feed_next(caches,c,now);xSemaphoreTake(mu,portMAX_DELAY);bool current=gen==generation;xSemaphoreGive(mu);if(current)publish(NULL,&m);}
   next_select=tick+15;
  }
  vTaskDelay(pdMS_TO_TICKS(1000));
 }
}
void feeds_start(void){xTaskCreate(task,"ink_feeds",8192,NULL,2,NULL);}
