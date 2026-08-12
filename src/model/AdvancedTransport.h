#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace keff {

enum class TemperatureMethod { Nearest, Interpolation };

struct VarianceReductionSettings {
    bool survivalBiasing = false;
    double weightCutoff = 0.25;
    double weightSurvive = 1.0;
    bool weightWindows = false;
    int meshX = 10;
    int meshY = 10;
    int meshZ = 10;
    int energyGroups = 1;
    double energyMinEv = 1.0e-5;
    double energyMaxEv = 2.0e7;
    double upperRatio = 5.0;
    double survivalRatio = 3.0;
    double maxLowerBoundRatio = 1.0;
    int maxSplit = 10;
    int updateInterval = 1;
    int maxRealizations = 5;
    double errorThreshold = 1.0;
    QVector<double> lowerBounds;
    bool checkpointSurface = false;
    bool checkpointCollision = true;
    bool sourceBiasing = false;
    double biasX = 0.0;
    double biasY = 0.0;
    double biasZ = 1.0;
    double biasHalfAngle = 30.0;
    double biasFraction = 0.5;

    bool any() const { return survivalBiasing || weightWindows || sourceBiasing; }
};

struct AdvancedSettings {
    VarianceReductionSettings variance;
    double temperatureK = 293.6;
    TemperatureMethod temperatureMethod = TemperatureMethod::Nearest;
    double temperatureTolerance = 10.0;
    bool dbrc = false;
    QStringList dbrcNuclides;
    double dbrcMinEv = 0.01;
    double dbrcMaxEv = 1000.0;
    bool neutronPhotons = false;

    QJsonObject toJson() const;
    static AdvancedSettings fromJson(const QJsonObject& object);
};

}
