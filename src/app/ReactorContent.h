#pragma once

#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

#include "model/ReactorScene.h"

namespace keff {

struct ReactorPartInfo {
    ReactorPart part;
    QString name;
    QString summary;
    QString function;
    QString operation;
    QList<QPair<QString, QString>> data;
    float focusHeight;
    float focusDistance;
};

enum class TourKind { Information, WithdrawRods, InsertRods, Complete };

struct ReactorTourStep {
    QString title;
    QString body;
    ReactorPart highlight;
    TourKind kind;
    QString task;
};

const QList<ReactorPartInfo>& reactorPartInfo();
const ReactorPartInfo& reactorPartInfo(ReactorPart part);
const QList<ReactorTourStep>& reactorTour();
QString reactorModelDescription();

}
