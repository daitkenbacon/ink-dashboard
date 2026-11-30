from pathlib import Path
import json,subprocess,tempfile
r=Path(__file__).resolve().parents[1];vendor=r/'vendor/microlink/components/microlink/src';cj=Path(__import__('os').environ['IDF_PATH'])/'components/json/cJSON'
s=(vendor/'ml_coord.c').read_text();helper=s[s.index('static cJSON *map_section('):s.index('/* MapResponse bodies are a 4-byte length')]
data={'Node':{'Addresses':['192.0.2.10/32'],'Expired':False},'Peers':[{'ID':1,'Addresses':['192.0.2.11/32'],'Name':'synthetic'}], 'PacketFilter':[{'SrcIPs':['192.0.2.11'],'DstPorts':[{'IP':'192.0.2.10','Ports':{'First':80,'Last':80}}]}], 'PacketFilters':{'extra':[]},'DERPMap':{'Regions':{str(i):{'RegionID':i,'RegionCode':'test','Nodes':[{'HostName':'relay.example.invalid','IPv4':'192.0.2.1','IPv6':'2001:db8::1','STUNPort':3478,'DERPPort':443,'STUNOnly':False} for _ in range(3)]} for i in range(100)}}}
raw=json.dumps(data,separators=(',',':'));assert len(raw)<65536
code=r'''
#include <stdlib.h>
#include <stdio.h>
#include <assert.h>
#include <string.h>
#include "cJSON.h"
#include "ml_json_view.h"
#define ML_MAX_DERP_REGIONS 100
static size_t used,peak,limit=20000;static int policy,peers,self,regions;
static void *alloc(size_t n){if(used+n>limit)return NULL;size_t *p=malloc(n+sizeof(size_t));if(!p)return NULL;*p=n;used+=n;if(used>peak)peak=used;return p+1;}
static void release(void *v){if(v){size_t *p=(size_t*)v-1;used-=*p;free(p);}}
typedef struct {int derp_region_count;} microlink_t;
static void ml_filter_update_from_map(cJSON *o){assert(cJSON_GetObjectItem(o,"PacketFilter"));assert(cJSON_GetObjectItem(o,"PacketFilters"));policy++;}
static void log_map_health(cJSON *o){(void)o;}
static void parse_self_node_from_map(microlink_t *ml,cJSON *o){(void)ml;assert(cJSON_GetObjectItem(o,"Node"));self++;}
static void parse_peers_from_map_response(microlink_t *ml,cJSON *o){(void)ml;assert(cJSON_GetArraySize(cJSON_GetObjectItem(o,"Peers"))==1);peers++;}
static void ml_wg_mgr_wake(microlink_t *ml){(void)ml;}
static void parse_derp_region(microlink_t *ml,cJSON *o){assert(cJSON_GetArraySize(cJSON_GetObjectItem(o,"Nodes"))==3);assert(cJSON_GetObjectItem(o,"RegionID")->valueint==regions);ml->derp_region_count++;regions++;}
HELPER
int main(int argc,char **argv){(void)argc;
 FILE *f=fopen(argv[1],"rb");assert(f);fseek(f,0,SEEK_END);size_t len=ftell(f);rewind(f);char *data=malloc(len+1);assert(data);assert(fread(data,1,len,f)==len);fclose(f);data[len]=0;
 cJSON_Hooks hooks={alloc,release};cJSON_InitHooks(&hooks);
 cJSON *full=cJSON_ParseWithLength(data,len);assert(!full);assert(!used);peak=0;
 microlink_t ml={0};assert(!parse_initial_map_bounded(&ml,data,len));assert(policy==1&&self==1&&peers==1&&regions==100&&ml.derp_region_count==100);assert(!used);printf("PASS: 100-region map preserved under %zu-byte DOM budget, peak %zu bytes\n",limit,peak);
 const char *bad[]={"{\"x\":01}","{\"x\":true garbage}","{\"x\":[1,]}","{\"x\":1,}","{\"x\":\"\\q\"}","{\"x\":\"\\uZZZZ\"}","{\"x\":1} []","{\"x\":NaN}","{\"x\":1e}","{\"x\":-}","{\"x\":.5}"};
 for(size_t i=0;i<sizeof(bad)/sizeof(*bad);i++){assert(!jv_validate((jv_span){bad[i],strlen(bad[i])}));assert(parse_initial_map_bounded(&ml,bad[i],strlen(bad[i]))==-1);}assert(policy==1);
 const char *good[]={"{}","{\"x\":[1,-1.2e+3,true,false,null]}","{\"x\":\"\\u0050 \\\" \\\\ /\"}"," {\"nested\":{\"array\":[{}]}} \n"};
 for(size_t i=0;i<sizeof(good)/sizeof(*good);i++)assert(jv_validate((jv_span){good[i],strlen(good[i])}));
 const char *escaped="{\"\\u004eode\": {\"x\":1}}";jv_span v;assert(jv_find((jv_span){escaped,strlen(escaped)},"Node",&v));assert(v.n==7);
 free(data);puts("PASS: strict syntax, escaped keys, nested values, malformed document rejected before policy changes");}
'''.replace('HELPER',helper)
with tempfile.TemporaryDirectory() as tmp:
 p=Path(tmp);(p/'test.c').write_text(code);(p/'map.json').write_text(raw)
 subprocess.run(['clang','-g','-Wno-deprecated-declarations','-fsanitize=address,undefined','-I',str(vendor),'-I',str(cj),str(p/'test.c'),str(cj/'cJSON.c'),'-lm','-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test'),str(p/'map.json')],check=True)
