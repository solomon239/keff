#include "model/AdvancedTransport.h"

#include <QJsonArray>

namespace keff {

namespace {

QJsonObject varianceToJson(const VarianceReductionSettings& v) {
    QJsonObject o;
    o["survival"] = v.survivalBiasing;
    o["cutoff"] = v.weightCutoff;
    o["survive"] = v.weightSurvive;
    o["ww"] = v.weightWindows;
    o["nx"] = v.meshX;
    o["ny"] = v.meshY;
    o["nz"] = v.meshZ;
    o["groups"] = v.energyGroups;
    o["emin"] = v.energyMinEv;
    o["emax"] = v.energyMaxEv;
    o["upper"] = v.upperRatio;
    o["surv_ratio"] = v.survivalRatio;
    o["max_lb"] = v.maxLowerBoundRatio;
    o["max_split"] = v.maxSplit;
    o["interval"] = v.updateInterval;
    o["realizations"] = v.maxRealizations;
    o["threshold"] = v.errorThreshold;
    QJsonArray lower;
    for (double x : v.lowerBounds) lower.append(x);
    o["lower"] = lower;
    o["ckpt_surface"] = v.checkpointSurface;
    o["ckpt_collision"] = v.checkpointCollision;
    o["bias"] = v.sourceBiasing;
    o["bx"] = v.biasX;
    o["by"] = v.biasY;
    o["bz"] = v.biasZ;
    o["bangle"] = v.biasHalfAngle;
    o["bfrac"] = v.biasFraction;
    return o;
}

VarianceReductionSettings varianceFromJson(const QJsonObject& o) {
    VarianceReductionSettings v;
    v.survivalBiasing = o.value("survival").toBool(v.survivalBiasing);
    v.weightCutoff = o.value("cutoff").toDouble(v.weightCutoff);
    v.weightSurvive = o.value("survive").toDouble(v.weightSurvive);
    v.weightWindows = o.value("ww").toBool(v.weightWindows);
    v.meshX = o.value("nx").toInt(v.meshX);
    v.meshY = o.value("ny").toInt(v.meshY);
    v.meshZ = o.value("nz").toInt(v.meshZ);
    v.energyGroups = o.value("groups").toInt(v.energyGroups);
    v.energyMinEv = o.value("emin").toDouble(v.energyMinEv);
    v.energyMaxEv = o.value("emax").toDouble(v.energyMaxEv);
    v.upperRatio = o.value("upper").toDouble(v.upperRatio);
    v.survivalRatio = o.value("surv_ratio").toDouble(v.survivalRatio);
    v.maxLowerBoundRatio = o.value("max_lb").toDouble(v.maxLowerBoundRatio);
    v.maxSplit = o.value("max_split").toInt(v.maxSplit);
    v.updateInterval = o.value("interval").toInt(v.updateInterval);
    v.maxRealizations = o.value("realizations").toInt(v.maxRealizations);
    v.errorThreshold = o.value("threshold").toDouble(v.errorThreshold);
    for (const QJsonValue& x : o.value("lower").toArray()) v.lowerBounds.append(x.toDouble());
    v.checkpointSurface = o.value("ckpt_surface").toBool(v.checkpointSurface);
    v.checkpointCollision = o.value("ckpt_collision").toBool(v.checkpointCollision);
    v.sourceBiasing = o.value("bias").toBool(v.sourceBiasing);
    v.biasX = o.value("bx").toDouble(v.biasX);
    v.biasY = o.value("by").toDouble(v.biasY);
    v.biasZ = o.value("bz").toDouble(v.biasZ);
    v.biasHalfAngle = o.value("bangle").toDouble(v.biasHalfAngle);
    v.biasFraction = o.value("bfrac").toDouble(v.biasFraction);
    return v;
}

}

QJsonObject AdvancedSettings::toJson() const {
    QJsonObject o;
    o["variance"] = varianceToJson(variance);
    o["temperature"] = temperatureK;
    o["temperature_method"] = temperatureMethod == TemperatureMethod::Interpolation ? QStringLiteral("interpolation") : QStringLiteral("nearest");
    o["temperature_tolerance"] = temperatureTolerance;
    o["dbrc"] = dbrc;
    o["dbrc_nuclides"] = QJsonArray::fromStringList(dbrcNuclides);
    o["dbrc_emin"] = dbrcMinEv;
    o["dbrc_emax"] = dbrcMaxEv;
    o["neutron_photons"] = neutronPhotons;
    return o;
}

AdvancedSettings AdvancedSettings::fromJson(const QJsonObject& o) {
    AdvancedSettings a;
    a.variance = varianceFromJson(o.value("variance").toObject());
    a.temperatureK = o.value("temperature").toDouble(a.temperatureK);
    a.temperatureMethod = o.value("temperature_method").toString() == QStringLiteral("interpolation") ? TemperatureMethod::Interpolation : TemperatureMethod::Nearest;
    a.temperatureTolerance = o.value("temperature_tolerance").toDouble(a.temperatureTolerance);
    a.dbrc = o.value("dbrc").toBool(a.dbrc);
    for (const QJsonValue& x : o.value("dbrc_nuclides").toArray()) a.dbrcNuclides << x.toString();
    a.dbrcMinEv = o.value("dbrc_emin").toDouble(a.dbrcMinEv);
    a.dbrcMaxEv = o.value("dbrc_emax").toDouble(a.dbrcMaxEv);
    a.neutronPhotons = o.value("neutron_photons").toBool(a.neutronPhotons);
    return a;
}

}
