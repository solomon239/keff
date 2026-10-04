#pragma once

#include <QString>
#include <QStringList>

#include "model/Project.h"

namespace keff::examples {

QStringList names();
Project build(const QString& name);

}
