#pragma once

#include <QString>

#include "import/GeometryImport.h"

class QWidget;

namespace keff {

bool askImportOptions(QWidget* parent, const QString& path, geometry_import::Options* options);

}
