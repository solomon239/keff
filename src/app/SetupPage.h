#pragma once

#include <QCheckBox>
#include <QComboBox>
#include <QListWidget>
#include <QSpinBox>

#include "app/Document.h"
#include "app/MaterialEditor.h"
#include "app/Widgets.h"

namespace keff {

class SetupPage : public QWidget {
    Q_OBJECT
public:
    explicit SetupPage(Document* doc, QWidget* parent = nullptr);

signals:
    void changeTypeRequested();

private:
    void refresh();
    void refreshTallyEditor();
    void addTally();
    void removeTally();
    void editTally(const QString& text, const std::function<void(TallyDef&)>& change, int mergeKey);

    Document* doc_;
    bool refreshing_ = false;
    Section* typeSection_;
    Section* runSection_;
    Section* backgroundSection_;
    Section* tallySection_;
    QLabel* modeText_;
    QDoubleSpinBox* particles_;
    QSpinBox* batches_;
    QSpinBox* inactive_;
    QDoubleSpinBox* startTime_;
    QDoubleSpinBox* endTime_;
    QSpinBox* steps_;
    QSpinBox* seed_;
    QCheckBox* decay_;
    QCheckBox* reactions_;
    QCheckBox* brems_;
    QCheckBox* electrons_;
    QCheckBox* ions_;
    QCheckBox* ionLargeAngle_;
    MaterialEditor* background_;
    QListWidget* tallyList_;
    QPushButton* removeTally_;
    QWidget* tallyEditor_;
    QLineEdit* tallyName_;
    QComboBox* tallyScore_;
    QCheckBox* particleBoxes_[6];
    SciEdit* eMin_;
    SciEdit* eMax_;
    QSpinBox* resolution_;
    QSpinBox* groups_;
    QSpinBox* reactionMt_;
    QComboBox* doseGeometry_;
    QComboBox* component_;
    QLabel* tallyHint_;
};

}
