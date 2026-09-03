#pragma once

#include <QString>
#include <QVector>
#include <atomic>
#include <functional>

#include "model/Project.h"

namespace keff {

struct CheckIssue {
    enum class Severity { Error, Warning, Info };

    Severity severity = Severity::Info;
    QString message;
    int bodyId = 0;
};

struct CheckResult {
    QVector<CheckIssue> issues;
    bool cancelled = false;

    int count(CheckIssue::Severity severity) const;
    bool passed() const { return !cancelled && count(CheckIssue::Severity::Error) == 0; }
};

using ProgressCallback = std::function<void(int percent, const QString& stage)>;

CheckResult runCheck(const Project& project, const ProgressCallback& progress, const std::atomic<bool>* cancel);

}
