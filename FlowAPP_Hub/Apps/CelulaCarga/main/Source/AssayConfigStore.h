#pragma once

#include "Config.h"

namespace celulacarga {

/**
 * Loads the saved configuration of one assay into `values` and the per-stop-method values.
 * Fields that were never saved, or whose saved value is invalid for the current schema, keep
 * whatever the caller already placed there (normally the defaults).
 *
 * The data is stored per assay id in assay.properties, so Tração and Flexão keep independent
 * configurations and switching from one to the other does not overwrite the other's choices.
 */
void loadAssayConfig(AssayType assay, const ConfigSchema& schema, ConfigValue* values,
                     float* stopMethodValues);

/**
 * Queues the configuration of one assay to be written to flash by the file-ops task. The values
 * are copied, so the caller may continue editing immediately.
 */
bool saveAssayConfig(AssayType assay, const ConfigSchema& schema, const ConfigValue* values,
                     const float* stopMethodValues);

} // namespace celulacarga
