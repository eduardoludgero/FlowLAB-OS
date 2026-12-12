#pragma once

#include "AppContext.h"

namespace temptest {

/** Builds the window content: a single centred, read-only text area. Runs on the LVGL task. */
void createWidgets(lv_obj_t* parent, void* userData);

/** Deletes the refresh timer and forgets the widget pointers. Runs on the LVGL task. */
void destroyWidgets(void* userData);

} // namespace temptest
