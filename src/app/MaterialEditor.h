#pragma once

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QLineEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QTableWidget>
#include <QTreeWidget>

#include "app/Widgets.h"
#include "model/Material.h"

namespace keff {

class PresetDialog : public QDialog {
    Q_OBJECT
public:
    explicit PresetDialog(QWidget* parent = nullptr);
    QString selectedName() const { return selected_; }

private:
    void refill();
    void showPreview();

    QLineEdit* search_;
    QComboBox* category_;
    QTreeWidget* tree_;
    QLabel* preview_;
    QPushButton* accept_;
    QString selected_;
};

class MaterialEditor : public QWidget {
    Q_OBJECT
public:
    explicit MaterialEditor(QWidget* parent = nullptr);

    void setMaterial(const Material& material);
    void setHoleAllowed(bool allowed);
    void setCompact(bool compact);
    const Material& material() const { return material_; }

signals:
    void materialChanged(const Material& material);

private:
    void rebuildFromMaterial();
    void refreshSummary();
    void emitChange();
    void addComponentRow(const QString& species, double percent);
    void collectComponents();
    void addThermalRow(const QString& nuclide, const QString& table);
    void collectThermal();
    void chooseAndApplyPreset();
    QStringList speciesChoices() const;

    Material material_;
    bool updating_ = false;
    QPushButton* presetButton_;
    ElidedLabel* presetLabel_;
    Section* compositionSection_;
    Section* thermalSection_;
    Section* summarySection_;
    QCheckBox* holeBox_;
    QWidget* body_;
    QTabWidget* inputTabs_;
    QComboBox* percentMode_;
    QTableWidget* components_;
    QLineEdit* formula_;
    QLabel* formulaStatus_;
    QDoubleSpinBox* density_;
    QComboBox* densityUnit_;
    QTableWidget* thermal_;
    QPushButton* addThermal_;
    QLabel* thermalHint_;
    QTableWidget* summary_;
    QLabel* summaryInfo_;
    QLabel* messages_;
    bool holeAllowed_ = true;
};

}
