#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "cJSON.h"
#define JIMMY_SCHEMA 2
#define IMAGE_BYTES 38880
#define CUSTOM_SLOT_SIZE 65536
#define CUSTOM_MAGIC 0x494e4b32u
typedef struct {bool present;char location[25],condition[16],unit[2];int temperature,high,low;uint32_t observed_at,expires_at;} weather_t;
typedef struct {bool present;char title[65],location[33];uint32_t start,end,observed_at,expires_at;} meeting_t;
typedef struct {bool present;char headline[73],body[121];uint32_t observed_at,expires_at;} note_t;
typedef struct {uint32_t schema;weather_t weather;meeting_t meeting;note_t note;} dashboard_t;
typedef struct {uint32_t magic,hash,expires_at,length;} custom_header_t;
typedef struct {int32_t slot;uint32_t expires_at,hash;} custom_meta_t;
bool jimmy_fresh(uint32_t now,uint32_t observed,uint32_t expires);
bool jimmy_meeting_leads(const dashboard_t *d,uint32_t now);
bool jimmy_patch(const dashboard_t *old,const cJSON *json,uint32_t now,dashboard_t *next,char *error,size_t cap);
cJSON *jimmy_json(const dashboard_t *d,uint32_t now);
