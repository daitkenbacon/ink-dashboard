#pragma once
#include "jimmy_model.h"
#define FEED_EVENTS 12
#define FEED_URL_MAX 256
#define FEED_KEY_MAX 96
typedef struct {bool enabled;char url[FEED_URL_MAX],key[FEED_KEY_MAX],label[12];} calendar_config_t;
typedef struct {uint32_t schema;bool weather;double latitude,longitude;char location[25],unit[2],timezone[80];calendar_config_t calendar[2];} feed_config_t;
typedef struct {char id[41],title[65],location[33];uint32_t start,end;} feed_event_t;
typedef struct {bool valid;uint32_t fetched_at;unsigned count;feed_event_t events[FEED_EVENTS];} calendar_cache_t;
bool feed_weather(const cJSON *json,const feed_config_t *config,uint32_t now,weather_t *out);
bool feed_calendar(const cJSON *json,uint32_t now,calendar_cache_t *out);
meeting_t feed_next(const calendar_cache_t caches[2],const feed_config_t *config,uint32_t now);
bool feed_config_patch(feed_config_t *cfg,const cJSON *json);
bool feed_url_valid(const char *url);
void feeds_init(void (*apply)(const weather_t *,const meeting_t *));
void feeds_start(void);
void feeds_network(bool up);
void feeds_get_config(feed_config_t *out);
bool feeds_save(const cJSON *json);
cJSON *feeds_status(void);
cJSON *feeds_settings(void);
