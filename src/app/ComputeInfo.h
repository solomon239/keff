#pragma once

#include <QString>

namespace keff {

struct ComputeInfo {
    QString deviceName;
    QString processor;
    int threads = 1;
    bool gpuAvailable = false;
    QString gpuNote;

    static ComputeInfo detect();
};

}
