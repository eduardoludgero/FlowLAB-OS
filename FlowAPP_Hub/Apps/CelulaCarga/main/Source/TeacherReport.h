#pragma once

#include "Config.h"
#include "LoadCellStore.h"
#include "SpecimenMath.h"
#include "Types.h"

#include <string>

namespace celulacarga {

/**
 * Builds the first lines of the teacher CSV: load-cell profile, complete stop-criterion
 * configuration, specimen description/measurements, computed geometry and the data column names.
 */
std::string buildTeacherCsvHeader(AssayType assay, const ConfigSchema& schema, const ConfigValue* values,
                                  const LoadCellProfile& cell, const SpecimenGeometry& geometry);

/** Builds one data row of the teacher CSV with the equation results for the selected specimen. */
std::string buildTeacherCsvRow(const Sample& sample, AssayType assay, const SpecimenGeometry& geometry);

} // namespace celulacarga
