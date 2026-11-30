#pragma once
#include "jimmy_model.h"
void jimmy_render_page(const dashboard_t *d,uint32_t now,uint8_t *buf,int page_y);
uint32_t jimmy_visual_state(const dashboard_t *d,uint32_t now);
