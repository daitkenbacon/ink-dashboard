#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
/* Accept only the assigned VPN destination and the matching numeric Host.
 * Coordination reconnects are not evidence that an established tunnel is wrong.
 * The caller latches authorization only after CONNECTED, clears on auth failures.
 */
typedef enum {VPN_ALLOW,VPN_NOT_READY,VPN_BAD_HOST,VPN_WRONG_INTERFACE,VPN_AUTH_REQUIRED} vpn_gate_result_t;
vpn_gate_result_t vpn_gate(uint32_t assigned_ip,uint32_t socket_ip,const char *host,bool authorized,bool auth_required);
uint32_t vpn_ipv4_mapped(const uint8_t address[16]);
