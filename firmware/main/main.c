#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_sntp.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_heap_caps.h"
#include "esp_http_server.h"
#include "nvs_flash.h"
#include "esp_partition.h"
#include "jimmy_model.h"
#include "jimmy_render.h"
#include "vpn_gate.h"
#include "feeds.h"
#include "driver/uart.h"
#include "lwip/sockets.h"
#include "cJSON.h"
#include "microlink.h"
#include "display/GUI_Paint.h"
#include "display/EPD_5in83_V2.h"

#define MAX_CARDS 4
#define REFRESH_SECONDS 180
typedef struct {char id[17],title[25],status[17],message[121]; uint32_t updated,ttl;} card_t;
static card_t cards[MAX_CARDS];
static SemaphoreHandle_t lock, custom_io;
static dashboard_t dashboard={.schema=JIMMY_SCHEMA};
static custom_meta_t custom={.slot=-1};
static const esp_partition_t *images;
static int shown_custom=-1;
static uint32_t shown_at=0;
static bool custom_active(uint32_t now){return custom.slot>=0&&now>=1700000000&&now<custom.expires_at;}
static bool save_custom(const custom_meta_t *v){nvs_handle_t n;if(nvs_open_from_partition("inkdata","desk",NVS_READWRITE,&n)!=ESP_OK)return false;esp_err_t e=nvs_set_blob(n,"custom",v,sizeof(*v));if(e==ESP_OK)e=nvs_commit(n);nvs_close(n);return e==ESP_OK;}
static uint32_t hash_bytes(uint32_t h,const uint8_t *b,size_t n){for(size_t i=0;i<n;i++)h=(h^b[i])*16777619u;return h;}
static bool custom_valid(void){
 if(!images||custom.slot<0||custom.slot>1){return false;}
 custom_header_t h;size_t off=custom.slot*CUSTOM_SLOT_SIZE;
 if(esp_partition_read(images,off,&h,sizeof(h))!=ESP_OK||h.magic!=CUSTOM_MAGIC||h.length!=IMAGE_BYTES||h.hash!=custom.hash||h.expires_at!=custom.expires_at)return false;
 uint8_t b[512];uint32_t hash=2166136261u;for(size_t pos=0;pos<IMAGE_BYTES;pos+=sizeof(b)){size_t n=IMAGE_BYTES-pos;if(n>sizeof(b))n=sizeof(b);if(esp_partition_read(images,off+sizeof(h)+pos,b,n)!=ESP_OK)return false;hash=hash_bytes(hash,b,n);}return hash==h.hash;
}
static esp_err_t preview(httpd_req_t *r);
static microlink_t *ml;
static volatile bool wifi_up, wifi_started, wifi_configured;
static volatile int wifi_reason, wifi_config_error, wifi_connect_error;
static volatile uint32_t wifi_attempts;
static int64_t wifi_next_attempt, wifi_last_attempt;
static volatile uint32_t wifi_pause_until;
static volatile bool vpn_rebind_pending;
static volatile bool vpn_authorized=false,vpn_auth_required=false;
static void vpn_state_changed(microlink_t *link,microlink_state_t state,void *unused){
 if(state==ML_STATE_AUTH_FAILED||state==ML_STATE_NEEDS_LOGIN){vpn_auth_required=true;vpn_authorized=false;}
 else if(state==ML_STATE_CONNECTED){vpn_authorized=true;vpn_auth_required=false;}
}
static bool vpn_service_ready(void){
 if(!ml||!wifi_up||!vpn_authorized||vpn_auth_required)return false;
 microlink_state_t s=microlink_get_state(ml);
 return s==ML_STATE_CONNECTED||s==ML_STATE_REGISTERING||s==ML_STATE_RECONNECTING;
}
static esp_netif_t *sta;
static bool dirty=true,persist_dirty=false;
static uint32_t revision=0,shown_revision=0,refreshes=0;
static int64_t last_refresh=0,last_save=0;
static uint32_t last_image_hash=0;
static const char *states[]={"idle","wifi_wait","connecting","registering","connected","reconnecting","error","auth_failed","needs_login"};
extern const char index_html[] asm("_binary_dashboard_html_start");

extern const unsigned char plugin_zip[] asm("_binary_openclaw_zip_start");
extern const unsigned char plugin_zip_end[] asm("_binary_openclaw_zip_end");
static bool stale(const card_t *c){time_t now=time(NULL);return c->id[0] && (!c->updated || now<1700000000 || (c->ttl && now>c->updated+c->ttl));}
static cJSON *snapshot(bool private) {
 cJSON *o=cJSON_CreateObject(); if(!o)return NULL;
 char ip[16]=""; if(ml)microlink_ip_to_str(microlink_get_vpn_ip(ml),ip);
 int st=ml?microlink_get_state(ml):0;
 cJSON_AddStringToObject(o,"vpn",st>=0&&st<9?states[st]:"unknown");
 cJSON_AddStringToObject(o,"vpn_ip",ip);
 cJSON_AddBoolToObject(o,"wifi",wifi_up);
 cJSON_AddBoolToObject(o,"wifi_configured",wifi_configured);
 cJSON_AddBoolToObject(o,"wifi_started",wifi_started);
 cJSON_AddNumberToObject(o,"wifi_disconnect_reason",wifi_reason);
 cJSON_AddNumberToObject(o,"wifi_config_error",wifi_config_error);
 cJSON_AddNumberToObject(o,"wifi_connect_error",wifi_connect_error);
 cJSON_AddNumberToObject(o,"wifi_attempts",wifi_attempts);
 cJSON_AddNumberToObject(o,"reset_reason",esp_reset_reason());
 cJSON_AddBoolToObject(o,"clock_synced",time(NULL)>=1700000000);
 cJSON_AddItemToObject(o,"feeds",feeds_status());
 cJSON_AddBoolToObject(o,"vpn_http_ready",vpn_service_ready());
 cJSON_AddNumberToObject(o,"heap",esp_get_free_heap_size());
 cJSON_AddNumberToObject(o,"min_heap",esp_get_minimum_free_heap_size());
 cJSON_AddNumberToObject(o,"largest_block",heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
 cJSON_AddNumberToObject(o,"refreshes",refreshes);
 cJSON_AddNumberToObject(o,"uptime",esp_timer_get_time()/1000000);
 int64_t wait=REFRESH_SECONDS-(esp_timer_get_time()-last_refresh)/1000000;
 cJSON_AddNumberToObject(o,"next_refresh_seconds",last_refresh&&wait>0?wait:0);
 if(private){esp_netif_ip_info_t info;if(esp_netif_get_ip_info(sta,&info)==ESP_OK){char lan[16];snprintf(lan,sizeof(lan),IPSTR,IP2STR(&info.ip));cJSON_AddStringToObject(o,"lan_ip",lan);}}
 cJSON_AddBoolToObject(o,"display_fault",display_fault);
 if(private && ml && st==ML_STATE_NEEDS_LOGIN){char url[MICROLINK_AUTH_URL_MAX];if(microlink_get_auth_url(ml,url,sizeof(url))==ESP_OK)cJSON_AddStringToObject(o,"login_url",url);}
 xSemaphoreTake(lock,portMAX_DELAY);
 cJSON_AddNumberToObject(o,"revision",revision);cJSON_AddNumberToObject(o,"shown_revision",shown_revision);
 uint32_t now=time(NULL);cJSON_AddStringToObject(o,"firmware","jimmy-v3.1");
 cJSON_AddItemToObject(o,"dashboard",jimmy_json(&dashboard,now));
 cJSON_AddStringToObject(o,"active_screen",custom_active(now)?"custom":"default");
 cJSON_AddStringToObject(o,"displayed_screen",!refreshes?"unknown":shown_custom>=0?"custom":"default");
 cJSON_AddNumberToObject(o,"shown_at",shown_at);cJSON_AddNumberToObject(o,"custom_expires_at",custom.slot>=0?custom.expires_at:0);
 cJSON_AddNumberToObject(o,"image_bytes",IMAGE_BYTES);
 cJSON *a=cJSON_AddArrayToObject(o,"cards");
 for(int i=0;i<MAX_CARDS;i++)if(cards[i].id[0]){card_t *c=&cards[i];cJSON *v=cJSON_CreateObject();cJSON_AddNumberToObject(v,"slot",i);cJSON_AddStringToObject(v,"id",c->id);cJSON_AddStringToObject(v,"title",c->title);cJSON_AddStringToObject(v,"status",c->status);cJSON_AddStringToObject(v,"message",c->message);cJSON_AddNumberToObject(v,"updated",c->updated);cJSON_AddNumberToObject(v,"ttl",c->ttl);cJSON_AddBoolToObject(v,"stale",stale(c));cJSON_AddItemToArray(a,v);}
 xSemaphoreGive(lock);return o;
}
static void apply_feeds(const weather_t *w,const meeting_t *m){
 xSemaphoreTake(lock,portMAX_DELAY);bool changed=false;
 if(w&&memcmp(&dashboard.weather,w,sizeof(*w))){dashboard.weather=*w;changed=true;}
 if(m&&memcmp(&dashboard.meeting,m,sizeof(*m))){dashboard.meeting=*m;changed=true;}
 if(changed){dirty=persist_dirty=true;revision++;}xSemaphoreGive(lock);
}
static void serial_reply(cJSON *o){char *s=cJSON_PrintUnformatted(o);if(s){printf("INK:%s\n",s);fflush(stdout);free(s);}cJSON_Delete(o);}
static void wifi_event(void *arg,esp_event_base_t base,int32_t id,void *data){
 if(base==IP_EVENT && id==IP_EVENT_STA_GOT_IP){wifi_up=true;wifi_reason=0;vpn_rebind_pending=ml!=NULL;}
 if(base==IP_EVENT && id==IP_EVENT_STA_LOST_IP)wifi_up=false;
 if(base==WIFI_EVENT && id==WIFI_EVENT_STA_START)wifi_started=true;
 if(base==WIFI_EVENT && id==WIFI_EVENT_STA_STOP){wifi_started=false;wifi_up=false;}
 if(base==WIFI_EVENT && id==WIFI_EVENT_STA_DISCONNECTED){
  wifi_up=false;wifi_reason=((wifi_event_sta_disconnected_t*)data)->reason;
 }
}
static void start_wifi(void){
 nvs_handle_t n; wifi_config_t cfg={0};size_t a=sizeof(cfg.sta.ssid),b=sizeof(cfg.sta.password);
 wifi_config_error=nvs_open("ink",NVS_READONLY,&n);
 if(wifi_config_error!=ESP_OK)return;
 wifi_config_error=nvs_get_str(n,"ssid",(char*)cfg.sta.ssid,&a);
 esp_err_t pw=nvs_get_str(n,"wifi_pw",(char*)cfg.sta.password,&b);nvs_close(n);
 if(wifi_config_error==ESP_OK && pw!=ESP_OK && pw!=ESP_ERR_NVS_NOT_FOUND)wifi_config_error=pw;
 if(wifi_config_error!=ESP_OK || !cfg.sta.ssid[0]){memset(&cfg,0,sizeof(cfg));return;}
 wifi_config_error=esp_wifi_set_config(WIFI_IF_STA,&cfg);
 wifi_configured=wifi_config_error==ESP_OK;memset(&cfg,0,sizeof(cfg));
}
static void maintain_wifi(void){
 int64_t now=esp_timer_get_time();
 if(wifi_up){wifi_next_attempt=now+5000000;return;}
 if(!wifi_started||!wifi_configured||now<wifi_next_attempt||now/1000000<wifi_pause_until)return;
 /* Recover a connect attempt which never delivered a disconnect callback. */
 if(wifi_last_attempt&&now-wifi_last_attempt>=30000000)esp_wifi_disconnect();
 wifi_connect_error=esp_wifi_connect();wifi_attempts++;wifi_last_attempt=now;
 unsigned delay=wifi_attempts<3?5:wifi_attempts<6?15:30;
 wifi_next_attempt=now+(int64_t)delay*1000000;
}
static void serial_task(void *unused){
 char line[3072];size_t used=0; bool discard=false;
 for(;;){uint8_t ch;if(uart_read_bytes(UART_NUM_0,&ch,1,pdMS_TO_TICKS(200))<=0)continue;
  if(ch=='\r')continue;
  if(ch!='\n'){if(used<sizeof(line)-1)line[used++]=ch;else discard=true;continue;}
  line[used]=0; cJSON *o=discard?NULL:cJSON_Parse(line);used=0;discard=false;
  cJSON *cmd=cJSON_GetObjectItemCaseSensitive(o,"cmd");
  if(cJSON_IsString(cmd)&&!strcmp(cmd->valuestring,"status"))serial_reply(snapshot(true));
  else if(cJSON_IsString(cmd)&&!strcmp(cmd->valuestring,"get_settings"))serial_reply(feeds_settings());
  else if(cJSON_IsString(cmd)&&!strcmp(cmd->valuestring,"settings")){
   bool ok=feeds_save(cJSON_GetObjectItemCaseSensitive(o,"settings"));printf("INK:{\"settings_saved\":%s}\n",ok?"true":"false");fflush(stdout);
  }
  else if(cJSON_IsString(cmd)&&!strcmp(cmd->valuestring,"wifi")){
   cJSON *s=cJSON_GetObjectItemCaseSensitive(o,"ssid"),*p=cJSON_GetObjectItemCaseSensitive(o,"password");
   if(cJSON_IsString(s)&&cJSON_IsString(p)&&strlen(s->valuestring)>0&&strlen(s->valuestring)<=31&&strlen(p->valuestring)<=63){
    nvs_handle_t n;if(nvs_open("ink",NVS_READWRITE,&n)==ESP_OK){esp_err_t e=nvs_set_str(n,"ssid",s->valuestring);if(e==ESP_OK)e=nvs_set_str(n,"wifi_pw",p->valuestring);if(e==ESP_OK)e=nvs_commit(n);nvs_close(n);if(e==ESP_OK){cJSON_Delete(o);memset(line,0,sizeof(line));printf("INK:{\"saved\":true}\n");fflush(stdout);vTaskDelay(pdMS_TO_TICKS(200));esp_restart();}}
   }else printf("INK:{\"error\":\"Invalid Wi-Fi fields\"}\n");
  }else if(cJSON_IsString(cmd)&&!strcmp(cmd->valuestring,"wifi_reconnect")){
   wifi_pause_until=esp_timer_get_time()/1000000+10;esp_wifi_disconnect();printf("INK:{\"wifi_reconnect_requested\":true}\n");fflush(stdout);
  }else if(cJSON_IsString(cmd)&&!strcmp(cmd->valuestring,"vpn_reconnect")){
   esp_err_t result=ml?microlink_rebind(ml):ESP_ERR_INVALID_STATE;
   printf("INK:{\"vpn_reconnect_requested\":%s}\n",result==ESP_OK?"true":"false");fflush(stdout);
  }else if(cJSON_IsString(cmd)&&!strcmp(cmd->valuestring,"restart")){cJSON_Delete(o);esp_restart();}
  cJSON_Delete(o);memset(line,0,sizeof(line));
 }
}
static vpn_gate_result_t vpn_request(httpd_req_t *r){
 uint32_t assigned=ml?microlink_get_vpn_ip(ml):0;
 char host[48]={0};if(httpd_req_get_hdr_value_str(r,"Host",host,sizeof(host))!=ESP_OK)return VPN_BAD_HOST;
 struct sockaddr_storage ss={0};socklen_t z=sizeof(ss);
 if(getsockname(httpd_req_to_sockfd(r),(struct sockaddr*)&ss,&z))return VPN_WRONG_INTERFACE;
 uint32_t local=0;
 if(ss.ss_family==AF_INET&&z>=sizeof(struct sockaddr_in))local=ntohl(((struct sockaddr_in*)&ss)->sin_addr.s_addr);
 else if(ss.ss_family==AF_INET6&&z>=sizeof(struct sockaddr_in6))local=vpn_ipv4_mapped((const uint8_t*)&((struct sockaddr_in6*)&ss)->sin6_addr);
 return vpn_gate(assigned,local,host,vpn_service_ready(),vpn_auth_required);
}
static esp_err_t fail(httpd_req_t *r,const char *status,const char *msg){httpd_resp_set_status(r,status);httpd_resp_set_type(r,"application/json");return httpd_resp_sendstr(r,msg);}
static bool field(cJSON *o,const char *key,char *dst,size_t cap){cJSON *v=cJSON_GetObjectItemCaseSensitive(o,key);if(!cJSON_IsString(v)||strlen(v->valuestring)>=cap)return false;for(const unsigned char *p=(void*)v->valuestring;*p;p++)if(*p<32||*p>126)return false;strcpy(dst,v->valuestring);return true;}

static esp_err_t accepted(httpd_req_t *r){return fail(r,"202 Accepted","{\"accepted\":true,\"refresh_interval_seconds\":180}");}
static esp_err_t patch_dashboard(httpd_req_t *r){
 if(r->content_len<=0||r->content_len>2048)return fail(r,"413 Content Too Large","{\"error\":\"JSON body must be 1..2048 bytes\"}");
 char *body=malloc(r->content_len+1);if(!body)return fail(r,"503 Service Unavailable","{}");
 int got=0;while(got<r->content_len){int n=httpd_req_recv(r,body+got,r->content_len-got);if(n<=0){free(body);return fail(r,"400 Bad Request","{}");}got+=n;}body[got]=0;
 if(memchr(body,0,got)||strstr(body,"\\u0000")){free(body);return fail(r,"400 Bad Request","{\"error\":\"NUL is not supported\"}");}
 cJSON *o=cJSON_ParseWithOpts(body,NULL,true);free(body);if(!o)return fail(r,"400 Bad Request","{\"error\":\"Invalid JSON\"}");
 dashboard_t next;char error[160];xSemaphoreTake(lock,portMAX_DELAY);
 feed_config_t *cfg=malloc(sizeof(*cfg));if(!cfg){xSemaphoreGive(lock);cJSON_Delete(o);return fail(r,"503 Service Unavailable","{}");}bool owned=false;
 if(cfg){feeds_get_config(cfg);owned=(cfg->weather&&cJSON_HasObjectItem(o,"weather"))||((cfg->calendar[0].enabled||cfg->calendar[1].enabled)&&cJSON_HasObjectItem(o,"meeting"));free(cfg);}
 bool ok=!owned&&jimmy_patch(&dashboard,o,(uint32_t)time(NULL),&next,error,sizeof(error));
 if(owned)snprintf(error,sizeof(error),"Automatic feeds own weather/calendar; disable them in setup before overriding");
 if(ok){dashboard=next;dirty=persist_dirty=true;revision++;}xSemaphoreGive(lock);cJSON_Delete(o);
 if(!ok){cJSON *e=cJSON_CreateObject();cJSON_AddStringToObject(e,"error",error);char *s=cJSON_PrintUnformatted(e);cJSON_Delete(e);esp_err_t result=fail(r,"400 Bad Request",s?s:"{}");free(s);return result;}return accepted(r);
}
static esp_err_t upload_screen(httpd_req_t *r){
 if(!images)return fail(r,"503 Service Unavailable","{\"error\":\"Image storage unavailable\"}");
 if(r->content_len!=IMAGE_BYTES)return fail(r,"400 Bad Request","{\"error\":\"Expected exactly 38880 bytes: 648x480, row-major MSB-first, 1=white\"}");
 char type[64];if(httpd_req_get_hdr_value_str(r,"Content-Type",type,sizeof(type))!=ESP_OK||strcmp(type,"application/octet-stream"))return fail(r,"415 Unsupported Media Type","{\"error\":\"Use application/octet-stream\"}");
 uint32_t now=time(NULL),ttl=3600;if(now<1700000000)return fail(r,"503 Service Unavailable","{\"error\":\"Clock not synchronized\"}");
 size_t tz=httpd_req_get_hdr_value_len(r,"X-Screen-TTL");if(tz){char value[16];if(tz>=sizeof(value)||httpd_req_get_hdr_value_str(r,"X-Screen-TTL",value,sizeof(value))!=ESP_OK)return fail(r,"400 Bad Request","{}");for(char *p=value;*p;p++)if(*p<'0'||*p>'9')return fail(r,"400 Bad Request","{\"error\":\"TTL must be 1..604800 seconds\"}");unsigned long v=strtoul(value,NULL,10);if(v<1||v>604800)return fail(r,"400 Bad Request","{\"error\":\"TTL must be 1..604800 seconds\"}");ttl=v;}
 if(xSemaphoreTake(custom_io,pdMS_TO_TICKS(1000))!=pdTRUE)return fail(r,"503 Service Unavailable","{\"error\":\"Display busy; retry later\"}");
 xSemaphoreTake(lock,portMAX_DELAY);int slot=custom.slot==0?1:0;xSemaphoreGive(lock);
 size_t off=slot*CUSTOM_SLOT_SIZE;esp_err_t e=esp_partition_erase_range(images,off,CUSTOM_SLOT_SIZE);
 uint8_t buf[1024];uint32_t hash=2166136261u;int got=0;
 while(e==ESP_OK&&got<IMAGE_BYTES){int want=IMAGE_BYTES-got;if(want>sizeof(buf))want=sizeof(buf);int n=httpd_req_recv(r,(char*)buf,want);if(n<=0){e=ESP_FAIL;break;}hash=hash_bytes(hash,buf,n);e=esp_partition_write(images,off+sizeof(custom_header_t)+got,buf,n);got+=n;}
 /* Header is committed after complete payload. The old slot remains active on failure. */
 custom_header_t header={CUSTOM_MAGIC,hash,now+ttl,IMAGE_BYTES};
 if(e==ESP_OK)e=esp_partition_write(images,off,&header,sizeof(header));
 if(e==ESP_OK){custom_meta_t next={slot,now+ttl,hash};xSemaphoreTake(lock,portMAX_DELAY);if(save_custom(&next)){custom=next;dirty=true;revision++;}else e=ESP_FAIL;xSemaphoreGive(lock);}
 xSemaphoreGive(custom_io);if(e!=ESP_OK)return fail(r,"500 Internal Server Error","{\"error\":\"Upload incomplete; previous screen retained\"}");return accepted(r);
}
static esp_err_t handler(httpd_req_t *r){
 vpn_gate_result_t access=vpn_request(r);
 if(access==VPN_NOT_READY){httpd_resp_set_hdr(r,"Retry-After","5");return fail(r,"503 Service Unavailable","{\"error\":\"VPN session not ready; retry shortly\",\"code\":\"vpn_not_ready\"}");}
 if(access==VPN_AUTH_REQUIRED)return fail(r,"503 Service Unavailable","{\"error\":\"Device Tailscale authorization needs attention\",\"code\":\"vpn_auth_required\"}");
 if(access==VPN_BAD_HOST)return fail(r,"403 Forbidden","{\"error\":\"Host must match the numeric Tailscale IP\",\"code\":\"vpn_host_mismatch\"}");
 if(access!=VPN_ALLOW)return fail(r,"403 Forbidden","{\"error\":\"Request did not arrive at the VPN interface\",\"code\":\"vpn_interface_required\"}");
 httpd_resp_set_hdr(r,"Cache-Control","no-store");httpd_resp_set_hdr(r,"X-Content-Type-Options","nosniff");
 if(r->method==HTTP_GET && !strcmp(r->uri,"/integrations/openclaw.zip")){httpd_resp_set_type(r,"application/zip");httpd_resp_set_hdr(r,"Content-Disposition","attachment; filename=ink-terminal.zip");return httpd_resp_send(r,(const char*)plugin_zip,plugin_zip_end-plugin_zip);}
 if(r->method==HTTP_GET && !strcmp(r->uri,"/")){httpd_resp_set_type(r,"text/html");return httpd_resp_sendstr(r,index_html);}
 if(r->method==HTTP_GET && !strcmp(r->uri,"/api/state")){cJSON *o=snapshot(false);char *s=cJSON_PrintUnformatted(o);cJSON_Delete(o);if(!s)return fail(r,"503 Service Unavailable","{}");httpd_resp_set_type(r,"application/json");esp_err_t e=httpd_resp_sendstr(r,s);free(s);return e;}
 if(r->method==HTTP_GET && !strcmp(r->uri,"/api/preview.pbm"))return preview(r);
 if(r->method==HTTP_PATCH && !strcmp(r->uri,"/api/dashboard"))return patch_dashboard(r);
 if(r->method==HTTP_POST && !strcmp(r->uri,"/api/screens/custom"))return upload_screen(r);
 if(r->method==HTTP_POST && !strcmp(r->uri,"/api/screens/default")){
  if(r->content_len)return fail(r,"400 Bad Request","{\"error\":\"Empty body required\"}");
  custom_meta_t next={.slot=-1};xSemaphoreTake(lock,portMAX_DELAY);bool ok=save_custom(&next);if(ok){custom=next;dirty=true;revision++;}xSemaphoreGive(lock);return ok?accepted(r):fail(r,"500 Internal Server Error","{}");
 }
 if(strncmp(r->uri,"/api/cards/",11)||!(r->method==HTTP_PUT||r->method==HTTP_DELETE))return fail(r,"404 Not Found","{}");
 const char *id=r->uri+11;size_t len=strlen(id);if(!len||len>16)return fail(r,"400 Bad Request","{\"error\":\"id: 1-16 letters, digits, hyphens\"}");
 for(size_t i=0;i<len;i++)if(!((id[i]>='a'&&id[i]<='z')||(id[i]>='A'&&id[i]<='Z')||(id[i]>='0'&&id[i]<='9')||id[i]=='-'))return fail(r,"400 Bad Request","{\"error\":\"Invalid id\"}");
 card_t next={0};strcpy(next.id,id);next.ttl=3600;
 if(r->method==HTTP_PUT){
  if(r->content_len<=0||r->content_len>768)return fail(r,"413 Content Too Large","{}");
  char body[769];int got=0;while(got<r->content_len){int n=httpd_req_recv(r,body+got,r->content_len-got);if(n<=0)return fail(r,"400 Bad Request","{}");got+=n;}body[got]=0;
  const char *end=NULL;cJSON *o=cJSON_ParseWithOpts(body,&end,true);
  bool ok=o&&field(o,"title",next.title,sizeof(next.title))&&field(o,"status",next.status,sizeof(next.status))&&field(o,"message",next.message,sizeof(next.message));
  cJSON *ttl=cJSON_GetObjectItemCaseSensitive(o,"ttl");if(ttl){if(!cJSON_IsNumber(ttl)||ttl->valuedouble<0||ttl->valuedouble>604800||ttl->valuedouble!=(uint32_t)ttl->valuedouble)ok=false;else next.ttl=(uint32_t)ttl->valuedouble;}
  cJSON_Delete(o);if(!ok)return fail(r,"400 Bad Request","{\"error\":\"Printable ASCII: title<=24, status<=16, message<=120; ttl 0..604800\"}");
  time_t now=time(NULL);next.updated=now>1700000000?(uint32_t)now:0;
 }
 xSemaphoreTake(lock,portMAX_DELAY);int slot=-1,empty=-1;for(int i=0;i<MAX_CARDS;i++){if(!strcmp(cards[i].id,id))slot=i;if(empty<0&&!cards[i].id[0])empty=i;}
 if(r->method==HTTP_DELETE){if(slot>=0){memset(&cards[slot],0,sizeof(card_t));dirty=persist_dirty=true;revision++;}}
 else {if(slot<0)slot=empty;if(slot<0){xSemaphoreGive(lock);return fail(r,"409 Conflict","{\"error\":\"Four cards maximum\"}");}cards[slot]=next;
 /* Legacy cards remain readable; a legacy update becomes a Jimmy note. */
 memset(&dashboard.note,0,sizeof(dashboard.note));dashboard.note.present=true;
 snprintf(dashboard.note.headline,sizeof(dashboard.note.headline),"%s",next.title);
 snprintf(dashboard.note.body,sizeof(dashboard.note.body),"%s",next.message);
 dashboard.note.observed_at=next.updated;dashboard.note.expires_at=next.updated+(next.ttl?next.ttl:604800);
 dirty=persist_dirty=true;revision++;}
 xSemaphoreGive(lock);return fail(r,"202 Accepted","{\"accepted\":true,\"refresh_interval_seconds\":180}");
}

extern void EPD_5in83_V2_Stream(void (*page)(int,UBYTE*,void*),void*);
typedef struct {dashboard_t dashboard;uint32_t now,revision;int custom_slot;bool read_failed;} scene_t;
static void get_scene(scene_t *s){memset(s,0,sizeof(*s));s->now=time(NULL);xSemaphoreTake(lock,portMAX_DELAY);s->dashboard=dashboard;s->revision=revision;s->custom_slot=custom_active(s->now)?custom.slot:-1;xSemaphoreGive(lock);}
static void scene_page(int y,UBYTE *buf,void *ctx){
 scene_t *s=ctx;
 if(s->custom_slot>=0){if(esp_partition_read(images,s->custom_slot*CUSTOM_SLOT_SIZE+sizeof(custom_header_t)+y*81,buf,81*16)!=ESP_OK){memset(buf,255,81*16);s->read_failed=true;}}
 else jimmy_render_page(&s->dashboard,s->now,buf,y);
}
static esp_err_t preview(httpd_req_t *r){
 if(xSemaphoreTake(custom_io,pdMS_TO_TICKS(1000))!=pdTRUE)return fail(r,"503 Service Unavailable","{\"error\":\"Display busy\"}");
 scene_t scene;get_scene(&scene);uint8_t buf[81*16];httpd_resp_set_type(r,"image/x-portable-bitmap");
 esp_err_t e=httpd_resp_send_chunk(r,"P4\n648 480\n",11);
 for(int y=0;e==ESP_OK&&y<480;y+=16){scene_page(y,buf,&scene);if(scene.read_failed){e=ESP_FAIL;break;}for(int i=0;i<sizeof(buf);i++)buf[i]=~buf[i];e=httpd_resp_send_chunk(r,(char*)buf,sizeof(buf));}
 if(e==ESP_OK){e=httpd_resp_send_chunk(r,NULL,0);}
 xSemaphoreGive(custom_io);return e;
}
static void render(void){
 if(xSemaphoreTake(custom_io,pdMS_TO_TICKS(1000))!=pdTRUE)return;
 scene_t scene;get_scene(&scene);uint8_t buf[81*16];xSemaphoreTake(lock,portMAX_DELAY);if(revision==scene.revision)dirty=false;xSemaphoreGive(lock);
 uint32_t hash=2166136261u;
 for(int y=0;y<480;y+=16){scene_page(y,buf,&scene);hash=hash_bytes(hash,buf,sizeof(buf));}
 if(scene.read_failed){xSemaphoreTake(lock,portMAX_DELAY);dirty=true;xSemaphoreGive(lock);xSemaphoreGive(custom_io);return;}
 if(refreshes&&hash==last_image_hash){xSemaphoreTake(lock,portMAX_DELAY);shown_revision=scene.revision;shown_custom=scene.custom_slot;xSemaphoreGive(lock);xSemaphoreGive(custom_io);return;}
 EPD_5in83_V2_Init();if(!display_fault)EPD_5in83_V2_Stream(scene_page,&scene);if(!display_fault)EPD_5in83_V2_Sleep();
 xSemaphoreTake(lock,portMAX_DELAY);last_refresh=esp_timer_get_time();if(!display_fault&&!scene.read_failed){shown_revision=scene.revision;shown_custom=scene.custom_slot;shown_at=scene.now;refreshes++;last_image_hash=hash;}xSemaphoreGive(lock);xSemaphoreGive(custom_io);
}

void app_main(void){
 ESP_ERROR_CHECK(nvs_flash_init());ESP_ERROR_CHECK(nvs_flash_init_partition("inkdata"));lock=xSemaphoreCreateMutex();custom_io=xSemaphoreCreateMutex();
 feeds_init(apply_feeds);
 images=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_ANY,"screens");
 nvs_handle_t desk;if(nvs_open_from_partition("inkdata","desk",NVS_READONLY,&desk)==ESP_OK){size_t z=sizeof(dashboard);if(nvs_get_blob(desk,"dashboard",&dashboard,&z)!=ESP_OK||z!=sizeof(dashboard)||dashboard.schema!=JIMMY_SCHEMA)memset(&dashboard,0,sizeof(dashboard));z=sizeof(custom);if(nvs_get_blob(desk,"custom",&custom,&z)!=ESP_OK||z!=sizeof(custom))custom.slot=-1;nvs_close(desk);}dashboard.schema=JIMMY_SCHEMA;if(!custom_valid())custom.slot=-1;
 nvs_handle_t n;if(nvs_open("ink",NVS_READONLY,&n)==ESP_OK){size_t z=sizeof(cards);if(nvs_get_blob(n,"cards",cards,&z)!=ESP_OK||z!=sizeof(cards))memset(cards,0,sizeof(cards));nvs_close(n);}
 uart_config_t uc={.baud_rate=115200,.data_bits=UART_DATA_8_BITS,.parity=UART_PARITY_DISABLE,.stop_bits=UART_STOP_BITS_1,.flow_ctrl=UART_HW_FLOWCTRL_DISABLE,.source_clk=UART_SCLK_DEFAULT};
 ESP_ERROR_CHECK(uart_param_config(UART_NUM_0,&uc));ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0,2048,0,0,NULL,0));
 ESP_ERROR_CHECK(esp_netif_init());ESP_ERROR_CHECK(esp_event_loop_create_default());sta=esp_netif_create_default_wifi_sta();esp_netif_set_hostname(sta,"ink-dashboard");
 ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT,ESP_EVENT_ANY_ID,wifi_event,NULL));ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT,ESP_EVENT_ANY_ID,wifi_event,NULL));
 wifi_init_config_t wc=WIFI_INIT_CONFIG_DEFAULT();ESP_ERROR_CHECK(esp_wifi_init(&wc));ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));ESP_ERROR_CHECK(esp_wifi_start());esp_wifi_set_ps(WIFI_PS_NONE);start_wifi();
 esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);esp_sntp_setservername(0,"pool.ntp.org");esp_sntp_init();
 xTaskCreate(serial_task,"ink_usb",8192,NULL,3,NULL);
 httpd_config_t hc=HTTPD_DEFAULT_CONFIG();hc.uri_match_fn=httpd_uri_match_wildcard;hc.max_open_sockets=3;hc.lru_purge_enable=true;hc.stack_size=6144;hc.recv_wait_timeout=5;
 httpd_handle_t server;ESP_ERROR_CHECK(httpd_start(&server,&hc));httpd_method_t methods[]={HTTP_GET,HTTP_PUT,HTTP_DELETE,HTTP_PATCH,HTTP_POST};for(int i=0;i<5;i++){httpd_uri_t h={.uri="/*",.method=methods[i],.handler=handler};ESP_ERROR_CHECK(httpd_register_uri_handler(server,&h));}
 DEV_Module_Init();printf("INK:{\"boot\":\"jimmy-v3.1\"}\n");fflush(stdout);
 feeds_start();
 bool previously_connected=false;uint32_t stale_mask=0,visual=0;int day=-1;
 for(;;){
  maintain_wifi();feeds_network(wifi_up);
  if(wifi_up&&ml&&vpn_rebind_pending){vpn_rebind_pending=false;microlink_rebind(ml);}
  if(wifi_up&&!ml){microlink_config_t mc={.device_name="ink-dashboard",.max_peers=8,.streaming_map_fetch=true};ml=microlink_init(&mc);if(ml){microlink_set_state_callback(ml,vpn_state_changed,NULL);microlink_start(ml);}}
  bool connected=vpn_service_ready();
  xSemaphoreTake(lock,portMAX_DELAY);if(connected!=previously_connected){dirty=true;previously_connected=connected;}uint32_t mask=0;for(int i=0;i<4;i++)if(stale(&cards[i]))mask|=1<<i;if(mask!=stale_mask){dirty=true;stale_mask=mask;}
  time_t wall=time(NULL);struct tm tm;localtime_r(&wall,&tm);uint32_t next_visual=jimmy_visual_state(&dashboard,wall);
  if(next_visual!=visual||tm.tm_yday!=day){visual=next_visual;day=tm.tm_yday;dirty=true;revision++;}
  if(custom.slot>=0&&wall>=1700000000&&wall>=custom.expires_at){custom_meta_t next={.slot=-1};if(save_custom(&next)){custom=next;dirty=true;revision++;}}
  int64_t now=esp_timer_get_time();
  if(persist_dirty&&now-last_save>30000000){bool saved=false;if(nvs_open_from_partition("inkdata","desk",NVS_READWRITE,&n)==ESP_OK){saved=nvs_set_blob(n,"dashboard",&dashboard,sizeof(dashboard))==ESP_OK&&nvs_commit(n)==ESP_OK;nvs_close(n);}if(nvs_open("ink",NVS_READWRITE,&n)==ESP_OK){saved=saved&&nvs_set_blob(n,"cards",cards,sizeof(cards))==ESP_OK&&nvs_commit(n)==ESP_OK;nvs_close(n);}if(saved){persist_dirty=false;last_save=now;}}
  bool draw=dirty && (last_refresh==0||now-last_refresh>=REFRESH_SECONDS*1000000LL);xSemaphoreGive(lock);
  /* Preserve RAM during control-plane joins. Allocate the framebuffer only for a refresh. */
  if(!display_fault&&draw&&esp_get_free_heap_size()>20000)render();
  vTaskDelay(pdMS_TO_TICKS(1000));
 }
}
