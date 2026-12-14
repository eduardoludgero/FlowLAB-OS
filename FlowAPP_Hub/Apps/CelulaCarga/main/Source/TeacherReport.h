#pragma once

#include "Config.h"
#include "LoadCellStore.h"
#include "SpecimenMath.h"
#include "Types.h"

#include <string>

namespace celulacarga {

/**
 * Builds the first lines of the CSV: mode, load-cell profile, complete stop-criterion configuration,
 * specimen description/measurements and the data column names. Teacher mode also includes the
 * computed geometry block and the equation-result columns; student mode keeps the simple columns.
 */
std::string buildCsvHeader(AssayType assay, const ConfigSchema& schema, const ConfigValue* values,
                           const LoadCellProfile& cell, const SpecimenGeometry& geometry, AccessMode mode);

/** Builds one data row of the teacher CSV with the equation results for the selected specimen. */
std::string buildTeacherCsvRow(const Sample& sample, AssayType assay, const SpecimenGeometry& geometry);

} // namespace celulacarga
