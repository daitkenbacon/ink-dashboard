from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[1]/'firmware/main'
main=(root/'main.c').read_text()
header=(root.parents[1]/'vendor/microlink/components/microlink/include/microlink.h').read_text()
enum=header.split('/* Connection state */',1)[1].split('} microlink_state_t;',1)[0]+'} microlink_state_t;'
callbacks=main[main.index('static void vpn_state_changed('):main.index('static esp_netif_t *sta;')]
prefix=enum+"\ntypedef struct {microlink_state_t state;} microlink_t;\nstatic microlink_t link_value,*ml=&link_value;\nstatic volatile bool wifi_up,vpn_authorized,vpn_auth_required;\nstatic microlink_state_t microlink_get_state(microlink_t *m){return m->state;}\n"+callbacks
code=r''' 
#include <assert.h>
#include <stdio.h>
#include "vpn_gate.h"
STATE_FIXTURE
int main(void){
 wifi_up=true;link_value.state=ML_STATE_REGISTERING;assert(!vpn_service_ready());
 link_value.state=ML_STATE_CONNECTED;vpn_state_changed(ml,link_value.state,NULL);assert(vpn_service_ready());
 link_value.state=ML_STATE_RECONNECTING;vpn_state_changed(ml,link_value.state,NULL);assert(vpn_service_ready());
 link_value.state=ML_STATE_REGISTERING;assert(vpn_service_ready());
 link_value.state=ML_STATE_AUTH_FAILED;vpn_state_changed(ml,link_value.state,NULL);assert(!vpn_service_ready());
 link_value.state=ML_STATE_REGISTERING;assert(!vpn_service_ready());
 link_value.state=ML_STATE_CONNECTED;vpn_state_changed(ml,link_value.state,NULL);assert(vpn_service_ready());
 wifi_up=false;assert(!vpn_service_ready());wifi_up=true;
 link_value.state=ML_STATE_NEEDS_LOGIN;vpn_state_changed(ml,link_value.state,NULL);assert(!vpn_service_ready());
 const uint32_t vpn=0xc000020a,lan=0xc633640a;
 assert(vpn_gate(vpn,vpn,"192.0.2.10",true,false)==VPN_ALLOW);
 assert(vpn_gate(vpn,vpn,"192.0.2.10:80",true,false)==VPN_ALLOW);
 // Control connection may reconnect while session authorization is retained.
 for(int retry=0;retry<20;retry++)assert(vpn_gate(vpn,vpn,"192.0.2.10",true,false)==VPN_ALLOW);
 assert(vpn_gate(vpn,lan,"192.0.2.10",true,false)==VPN_WRONG_INTERFACE);
 assert(vpn_gate(vpn,vpn,"198.51.100.10",true,false)==VPN_BAD_HOST);
 assert(vpn_gate(vpn,vpn,"example.invalid",true,false)==VPN_BAD_HOST);
 assert(vpn_gate(vpn,vpn,"192.0.2.10:8080",true,false)==VPN_BAD_HOST);
 assert(vpn_gate(vpn,vpn,NULL,true,false)==VPN_BAD_HOST);
 assert(vpn_gate(0,vpn,"192.0.2.10",true,false)==VPN_NOT_READY);
 assert(vpn_gate(vpn,vpn,"192.0.2.10",false,false)==VPN_NOT_READY);
 assert(vpn_gate(vpn,vpn,"192.0.2.10",false,true)==VPN_AUTH_REQUIRED);
 assert(vpn_gate(vpn,vpn,"192.0.2.10",true,true)==VPN_AUTH_REQUIRED);
 uint8_t mapped[16]={0,0,0,0,0,0,0,0,0,0,255,255,192,0,2,10};assert(vpn_ipv4_mapped(mapped)==vpn);
 mapped[0]=0xfd;assert(!vpn_ipv4_mapped(mapped));assert(!vpn_ipv4_mapped(NULL));
 puts("PASS: VPN destination/Host checks, retained authorization, startup/auth denial, IPv4-mapped IPv6");
}
'''
with tempfile.TemporaryDirectory() as tmp:
 p=Path(tmp);(p/'test.c').write_text(code.replace('STATE_FIXTURE',prefix))
 subprocess.run(['clang','-Wall','-Wextra','-Werror','-Wno-unused-parameter','-fsanitize=address,undefined','-I',str(root),str(p/'test.c'),str(root/'vpn_gate.c'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
