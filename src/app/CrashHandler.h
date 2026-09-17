#pragma once

#include <QString>

namespace keff::crash {

QString logDirectory();
void install();
QString takePendingReport();
void writeReportForTest(const QString& reason);

}
