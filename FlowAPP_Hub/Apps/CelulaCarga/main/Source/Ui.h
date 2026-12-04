#pragma once

#include <lvgl/lvgl.h>

namespace celulacarga {

/** window_manager_create_ext()'s WindowCreateWidgetsFn. */
void uiCreateWidgets(lv_obj_t* parent, void* userData);

/** window_manager_create_ext()'s WindowDestroyWidgetsFn. */
void uiDestroyWidgets(void* userData);

} // namespace celulacarga
