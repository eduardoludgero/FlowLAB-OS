#include "TeacherReport.h"

#include <cstdio>

namespace celulacarga {

namespace {

void appendLine(std::string& text, const char* line) {
    text += line;
    text += '\n';
}

const char* assayLabel(AssayType assay) {
    switch (assay) {
        case AssayType::Traction: return "Tracao";
        case AssayType::Flexure: return "Flexao";
        case AssayType::Bending: return "Dobramento";
        case AssayType::Compression: return "Compressao";
        case AssayType::Adhesion: return "Aderencia";
        case AssayType::PullOut: return "Arrancamento";
        case AssayType::Friction: return "Atrito";
        case AssayType::Shear: return "Cisalhamento";
        case AssayType::Peel: return "Descolamento";
        case AssayType::DeepDrawing: return "Embutimento";
        case AssayType::Crushing: return "Esmagamento";
        case AssayType::Fatigue: return "Fadiga";
        default: return "Outro";
    }
}

const char* shapeLabel(uint8_t shape) {
    switch (shape) {
        case 0: return "Circular";
        case 1: return "Quadrado";
        case 2: return "Retangular";
        default: return "Outro";
    }
}

const char* stopMethodLabel(StopMethod method) {
    switch (method) {
        case StopMethod::Time: return "Tempo";
        case StopMethod::Force: return "Forca";
        case StopMethod::Displacement: return "Deslocamento";
        case StopMethod::Rupture: return "Ruptura";
        default: return "Tempo";
    }
}

} // namespace

std::string buildCsvHeader(AssayType assay, const ConfigSchema& schema, const ConfigValue* values,
                           const LoadCellProfile& cell, const SpecimenGeometry& geometry, AccessMode mode) {
    std::string header;
    char line[256];
    const bool teacher = (mode == AccessMode::Teacher);

    snprintf(line, sizeof(line), "# Ensaio;%s", assayLabel(assay));
    appendLine(header, line);
    appendLine(header, teacher ? "# Modo;Professor" : "# Modo;Aluno");

    snprintf(line, sizeof(line), "# Celula de carga;%.3g kg;%.3g mV/V;%.6f N/count",
             static_cast<double>(cell.capacityKg), static_cast<double>(cell.sensitivityMvPerV),
             static_cast<double>(loadCellForceNPerCount(cell)));
    appendLine(header, line);

    const StopMethod method = stopMethodFromIndex(configChoice(schema, values, ConfigFieldId::StopMode));
    const float stopValue = configNumber(schema, values, ConfigFieldId::StopValue);
    switch (method) {
        case StopMethod::Time:
            snprintf(line, sizeof(line), "# Criterio de parada;%s;valor [s]=%.3g",
                     stopMethodLabel(method), static_cast<double>(stopValue));
            break;
        case StopMethod::Force:
            snprintf(line, sizeof(line), "# Criterio de parada;%s;valor [N]=%.3g",
                     stopMethodLabel(method), static_cast<double>(stopValue));
            break;
        case StopMethod::Displacement:
            snprintf(line, sizeof(line), "# Criterio de parada;%s;valor [mm]=%.3g",
                     stopMethodLabel(method), static_cast<double>(stopValue));
            break;
        case StopMethod::Rupture:
            snprintf(line, sizeof(line),
                     "# Criterio de parada;%s;queda [%%]=%.3g;confirmacao [ms]=%.3g;forca_minima_pico [N]=%.3g",
                     stopMethodLabel(method), static_cast<double>(stopValue),
                     static_cast<double>(configNumber(schema, values, ConfigFieldId::RuptureConfirm)),
                     static_cast<double>(configNumber(schema, values, ConfigFieldId::RuptureMinForce)));
            break;
    }
    appendLine(header, line);

    char dimensions[128];
    switch (geometry.shape) {
        case 1:
            snprintf(dimensions, sizeof(dimensions), "lado [mm]=%.3g", static_cast<double>(geometry.dimA));
            break;
        case 2:
            snprintf(dimensions, sizeof(dimensions), "largura [mm]=%.3g;espessura [mm]=%.3g",
                     static_cast<double>(geometry.dimA), static_cast<double>(geometry.dimB));
            break;
        case 0:
        default:
            snprintf(dimensions, sizeof(dimensions), "diametro [mm]=%.3g", static_cast<double>(geometry.dimA));
            break;
    }
    if (assay == AssayType::Traction) {
        snprintf(line, sizeof(line), "# Corpo de prova;%s;%s;comprimento_inicial [mm]=%.3g",
                 shapeLabel(geometry.shape), dimensions, static_cast<double>(geometry.gaugeLengthMm));
    } else if (assay == AssayType::Flexure || assay == AssayType::Bending) {
        snprintf(line, sizeof(line), "# Corpo de prova;%s;%s;vao [mm]=%.3g",
                 shapeLabel(geometry.shape), dimensions, static_cast<double>(geometry.spanMm));
    } else {
        snprintf(line, sizeof(line), "# Corpo de prova;%s;%s", shapeLabel(geometry.shape), dimensions);
    }
    appendLine(header, line);

    if (teacher) {
        if (assay == AssayType::Traction) {
            snprintf(line, sizeof(line), "# Geometria;area [mm2]=%.4f", static_cast<double>(geometry.areaMm2));
        } else {
            snprintf(line, sizeof(line),
                     "# Geometria;area [mm2]=%.4f;inercia [mm4]=%.4f;distancia_fibra [mm]=%.4f",
                     static_cast<double>(geometry.areaMm2), static_cast<double>(geometry.inertiaMm4),
                     static_cast<double>(geometry.outerFiberMm));
        }
        appendLine(header, line);
    }

    if (teacher && assay == AssayType::Traction) {
        appendLine(header, "tempo [s];forca [N];deslocamento [mm];area [mm2];tensao [MPa];deformacao [];modulo_elasticidade [MPa]");
    } else if (teacher && (assay == AssayType::Flexure || assay == AssayType::Bending)) {
        appendLine(header, "tempo [s];forca [N];deslocamento [mm];inercia [mm4];distancia_fibra [mm];momento_fletor [N.mm];tensao_flexao [MPa];modulo_elasticidade [MPa]");
    } else {
        appendLine(header, "tempo [s];forca [N];deslocamento [mm]");
    }
    return header;
}

std::string buildTeacherCsvRow(const Sample& sample, AssayType assay, const SpecimenGeometry& geometry) {
    char line[256];
    if (assay == AssayType::Traction) {
        const float stress = tractionStressMPa(sample.forceN, geometry);
        const float strain = tractionStrain(sample.displacementMm, geometry);
        const float modulus = tractionElasticModulusMPa(sample.forceN, sample.displacementMm, geometry);
        snprintf(line, sizeof(line), "%.3f;%.2f;%.4f;%.4f;%.4f;%.6f;%.2f\n",
                 static_cast<double>(sample.timeSec), static_cast<double>(sample.forceN),
                 static_cast<double>(sample.displacementMm), static_cast<double>(geometry.areaMm2),
                 static_cast<double>(stress), static_cast<double>(strain), static_cast<double>(modulus));
    } else if (assay == AssayType::Flexure || assay == AssayType::Bending) {
        const float moment = flexureMomentNmm(sample.forceN, geometry);
        const float stress = flexureStressMPa(sample.forceN, geometry);
        const float modulus = flexureElasticModulusMPa(sample.forceN, sample.displacementMm, geometry);
        snprintf(line, sizeof(line), "%.3f;%.2f;%.4f;%.4f;%.4f;%.2f;%.4f;%.2f\n",
                 static_cast<double>(sample.timeSec), static_cast<double>(sample.forceN),
                 static_cast<double>(sample.displacementMm), static_cast<double>(geometry.inertiaMm4),
                 static_cast<double>(geometry.outerFiberMm), static_cast<double>(moment),
                 static_cast<double>(stress), static_cast<double>(modulus));
    } else {
        snprintf(line, sizeof(line), "%.3f;%.2f;%.4f\n",
                 static_cast<double>(sample.timeSec), static_cast<double>(sample.forceN),
                 static_cast<double>(sample.displacementMm));
    }
    return std::string(line);
}

} // namespace celulacarga
