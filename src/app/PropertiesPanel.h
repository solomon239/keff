#pragma once

#include <QCheckBox>
#include <QLineEdit>
#include <QListWidget>
#include <QScrollArea>
#include <QStackedWidget>

#include "app/Document.h"
#include "app/MaterialEditor.h"
#include "app/SourceEditor.h"
#include "app/Widgets.h"

namespace keff {

class PropertiesPanel : public QWidget {
    Q_OBJECT
public:
    explicit PropertiesPanel(Document* doc, QWidget* parent = nullptr);
    void addMotion();
    QList<Section*> sections() const { return sections_; }

private:
    void refresh();
    int currentId() const;
    void removeMotion();
    void updateSummaries(const Body& body);

    Document* doc_;
    bool refreshing_ = false;
    QStackedWidget* stack_;
    QLabel* multiLabel_;
    QWidget* editor_;
    QLabel* kindIcon_;
    QLabel* kindLabel_;
    QLineEdit* name_;
    Section* geometrySection_;
    FormGrid* geometryGrid_;
    QVector<QDoubleSpinBox*> paramSpins_;
    Section* placementSection_;
    FormGrid* placementGrid_;
    QDoubleSpinBox* pos_[3];
    QDoubleSpinBox* rot_[3];
    Section* materialSection_;
    MaterialEditor* materialEditor_;
    Section* sourceSection_;
    QCheckBox* useAsSource_;
    SourceEditor* sourceEditor_;
    Section* motionSection_;
    QListWidget* motionList_;
    QPushButton* addMotion_;
    QPushButton* removeMotion_;
    QLabel* motionHint_;
    QList<Section*> sections_;
    int shownId_ = 0;
    int shownKind_ = -1;
    int shownMaterialId_ = 0;
};

}
