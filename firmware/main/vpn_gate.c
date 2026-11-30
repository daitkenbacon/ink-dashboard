#include "vpn_gate.h"
#include <stdio.h>
#include <string.h>
uint32_t vpn_ipv4_mapped(const uint8_t address[16]){
 static const uint8_t prefix[12]={0,0,0,0,0,0,0,0,0,0,255,255};
 if(!address||memcmp(address,prefix,12))return 0;
 return ((uint32_t)address[12]<<24)|((uint32_t)address[13]<<16)|((uint32_t)address[14]<<8)|address[15];
}
vpn_gate_result_t vpn_gate(uint32_t assigned_ip,uint32_t socket_ip,const char *host,bool authorized,bool auth_required){
 if(!assigned_ip)return VPN_NOT_READY;
 if(socket_ip!=assigned_ip)return VPN_WRONG_INTERFACE;
 char expected[16],with_port[24];snprintf(expected,sizeof(expected),"%lu.%lu.%lu.%lu",(unsigned long)(assigned_ip>>24),(unsigned long)((assigned_ip>>16)&255),(unsigned long)((assigned_ip>>8)&255),(unsigned long)(assigned_ip&255));
 snprintf(with_port,sizeof(with_port),"%s:80",expected);
 if(!host||(strcmp(host,expected)&&strcmp(host,with_port)))return VPN_BAD_HOST;
 if(auth_required)return VPN_AUTH_REQUIRED;
 return authorized?VPN_ALLOW:VPN_NOT_READY;
}
