from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]
s=(root/'firmware/main/main.c').read_text()
helper=s[s.index('static void maintain_wifi('):s.index('static void serial_task(')]
code=r'''
#include <stdbool.h>
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
static bool wifi_up,wifi_started,wifi_configured;
static int wifi_connect_error;
static uint32_t wifi_attempts,wifi_pause_until;
static int64_t wifi_next_attempt,wifi_last_attempt,clock_us;
static unsigned connects,disconnects;
static int64_t esp_timer_get_time(void){return clock_us;}
static int esp_wifi_connect(void){connects++;return 0;}
static void esp_wifi_disconnect(void){disconnects++;}
HELPER
int main(void){
 clock_us=1000000;maintain_wifi();assert(!connects);
 wifi_configured=true;maintain_wifi();assert(!connects);
 wifi_started=true;maintain_wifi();assert(connects==1);
 clock_us=2000000;maintain_wifi();assert(connects==1);
 clock_us=6000000;maintain_wifi();assert(connects==2);
 clock_us=40000000;maintain_wifi();assert(connects==3&&disconnects==1);
 wifi_up=true;clock_us=60000000;maintain_wifi();assert(connects==3);
 wifi_up=false;wifi_pause_until=80;clock_us=70000000;maintain_wifi();assert(connects==3);
 clock_us=81000000;maintain_wifi();assert(connects==4&&disconnects==2);
 puts("PASS: startup ordering, bounded retries, stuck attempt recovery, disconnect and diagnostic pause");
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'test.c').write_text(code.replace('HELPER',helper))
 subprocess.run(['clang','-Wall','-Werror','-fsanitize=address,undefined',str(p/'test.c'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
