#include "app/MaterialEditor.h"

#include <QCompleter>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QSplitter>
#include <QStringListModel>
#include <QStyledItemDelegate>

#include "app/Icons.h"
#include "app/Theme.h"
#include "data/NuclearLibrary.h"
#include "data/ReferenceData.h"

namespace keff {

namespace {

class SpeciesDelegate : public QStyledItemDelegate {
public:
    SpeciesDelegate(QStringList choices, QObject* parent) : QStyledItemDelegate(parent), choices_(std::move(choices)) {}
    void setChoices(QStringList c) { choices_ = std::move(c); }
    QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem&, const QModelIndex&) const override {
        auto* edit = new QLineEdit(parent);
        auto* completer = new QCompleter(choices_, edit);
        completer->setCaseSensitivity(Qt::CaseInsensitive);
        completer->setFilterMode(Qt::MatchStartsWith);
        edit->setCompleter(completer);
        edit->setPlaceholderText(QStringLiteral("e.g. U235 or Fe"));
        return edit;
    }

private:
    QStringList choices_;
};

class PercentDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem&, const QModelIndex&) const override {
        auto* s = makeSpin(0.0, 1.0e9, 6);
        s->setParent(parent);
        s->setButtonSymbols(QAbstractSpinBox::NoButtons);
        return s;
    }
    void setEditorData(QWidget* editor, const QModelIndex& index) const override {
        static_cast<QDoubleSpinBox*>(editor)->setValue(index.data(Qt::EditRole).toDouble());
    }
    void setModelData(QWidget* editor, QAbstractItemModel* model, const QModelIndex& index) const override {
        model->setData(index, static_cast<QDoubleSpinBox*>(editor)->value(), Qt::EditRole);
    }
};

QString formatPercent(double v) { return QString::number(v, 'g', 6); }

}

PresetDialog::PresetDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(QStringLiteral("Material Library"));
    resize(820, 560);
    auto* root = new QVBoxLayout(this);
    auto* top = new QHBoxLayout;
    search_ = new QLineEdit;
    search_->setPlaceholderText(QStringLiteral("Search materials, for example water, concrete, stainless steel…"));
    search_->setClearButtonEnabled(true);
    category_ = new QComboBox;
    category_->addItem(QStringLiteral("All categories"));
    category_->addItems(ReferenceData::instance().presetCategories());
    top->addWidget(search_, 1);
    top->addWidget(category_);
    root->addLayout(top);
    auto* split = new QSplitter(Qt::Horizontal);
    tree_ = new QTreeWidget;
    tree_->setColumnCount(2);
    tree_->setHeaderLabels({QStringLiteral("Material"), QStringLiteral("Density (g/cm³)")});
    tree_->setRootIsDecorated(false);
    tree_->setAlternatingRowColors(true);
    tree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    split->addWidget(tree_);
    preview_ = new QLabel;
    preview_->setWordWrap(true);
    preview_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    preview_->setTextFormat(Qt::RichText);
    preview_->setMinimumWidth(240);
    split->addWidget(preview_);
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 2);
    root->addWidget(split, 1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    accept_ = buttons->addButton(QStringLiteral("Apply Material"), QDialogButtonBox::AcceptRole);
    accept_->setProperty("primary", true);
    accept_->setEnabled(false);
    root->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(search_, &QLineEdit::textChanged, this, &PresetDialog::refill);
    connect(category_, &QComboBox::currentIndexChanged, this, &PresetDialog::refill);
    connect(tree_, &QTreeWidget::itemSelectionChanged, this, &PresetDialog::showPreview);
    connect(tree_, &QTreeWidget::itemDoubleClicked, this, [this] {
        if (accept_->isEnabled()) accept();
    });
    refill();
}

void PresetDialog::refill() {
    tree_->clear();
    const QString needle = search_->text().trimmed();
    const QString cat = category_->currentIndex() > 0 ? category_->currentText() : QString();
    for (const PresetMaterial& p : ReferenceData::instance().presets()) {
        if (!cat.isEmpty() && p.category != cat) continue;
        if (!needle.isEmpty() && !p.name.contains(needle, Qt::CaseInsensitive)) continue;
        auto* item = new QTreeWidgetItem(tree_);
        item->setText(0, p.name);
        item->setText(1, QString::number(p.density, 'g', 5));
        item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
    }
    showPreview();
}

void PresetDialog::showPreview() {
    const auto items = tree_->selectedItems();
    accept_->setEnabled(!items.isEmpty());
    if (items.isEmpty()) {
        selected_.clear();
        preview_->setText(QStringLiteral("<span style='color:#a3a3a3'>Select a material to display its composition.</span>"));
        return;
    }
    selected_ = items.first()->text(0);
    const Material m = Material::fromPreset(selected_);
    QString html = QStringLiteral("<h3>%1</h3><p>Density %2 g/cm³<br>Composition (atom %):</p><table cellspacing='4'>").arg(selected_.toHtmlEscaped()).arg(m.density, 0, 'g', 5);
    QVector<MaterialComponent> sorted = m.components;
    std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.percent > b.percent; });
    for (int i = 0; i < sorted.size() && i < 14; ++i)
        html += QStringLiteral("<tr><td>%1</td><td align='right'>%2</td></tr>").arg(sorted[i].species, formatPercent(sorted[i].percent));
    if (sorted.size() > 14) html += QStringLiteral("<tr><td colspan='2'>… and %1 more</td></tr>").arg(sorted.size() - 14);
    html += QStringLiteral("</table>");
    preview_->setText(html);
}

MaterialEditor::MaterialEditor(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(8);

    auto* top = new QHBoxLayout;
    top->setSpacing(10);
    presetButton_ = new QPushButton;
    presetButton_->setToolTip(QStringLiteral("Select a material from the library, for example water, concrete or steel."));
    presetButton_->setMinimumWidth(0);
    presetButton_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    auto* presetLayout = new QHBoxLayout(presetButton_);
    presetLayout->setContentsMargins(12, 0, 12, 0);
    presetLayout->setSpacing(8);
    auto* presetIcon = new QLabel;
    presetIcon->setPixmap(icons::icon(icons::Id::Search).pixmap(16, 16));
    presetIcon->setAttribute(Qt::WA_TransparentForMouseEvents);
    presetLabel_ = new ElidedLabel;
    presetLabel_->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    presetLabel_->setAttribute(Qt::WA_TransparentForMouseEvents);
    presetLayout->addWidget(presetIcon);
    presetLayout->addWidget(presetLabel_, 1);
    holeBox_ = new QCheckBox(QStringLiteral("Hole"));
    holeBox_->setToolTip(QStringLiteral("A hole removes material from every body it is grouped with.\nSelect the hole and the body, then apply Group."));
    top->addWidget(presetButton_, 1);
    holeBox_->setMinimumWidth(holeBox_->fontMetrics().horizontalAdvance(QStringLiteral("Hole")) + 34);
    top->addWidget(holeBox_);
    root->addLayout(top);

    body_ = new QWidget;
    auto* bl = new QVBoxLayout(body_);
    bl->setContentsMargins(0, 0, 0, 0);
    bl->setSpacing(0);
    root->addWidget(body_);

    compositionSection_ = new Section(QStringLiteral("Composition and density"), nullptr, true);
    inputTabs_ = new QTabWidget;
    inputTabs_->setDocumentMode(true);
    auto* isoPage = new QWidget;
    auto* il = new QVBoxLayout(isoPage);
    il->setContentsMargins(0, 10, 0, 0);
    il->setSpacing(8);
    auto* modeGrid = new FormGrid;
    percentMode_ = new QComboBox;
    percentMode_->addItems({QStringLiteral("Atom percent"), QStringLiteral("Weight percent")});
    modeGrid->addRow(QStringLiteral("Amounts as"), percentMode_);
    il->addLayout(modeGrid);
    components_ = new QTableWidget(0, 2);
    components_->setHorizontalHeaderLabels({QStringLiteral("Isotope or element"), QStringLiteral("Percent")});
    components_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    components_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    components_->verticalHeader()->hide();
    components_->setMinimumHeight(110);
    components_->setMaximumHeight(200);
    components_->setItemDelegateForColumn(0, new SpeciesDelegate({}, components_));
    components_->setItemDelegateForColumn(1, new PercentDelegate(components_));
    il->addWidget(components_);
    auto* rowButtons = new QHBoxLayout;
    auto* add = new QPushButton(QStringLiteral("Add"));
    add->setIcon(icons::icon(icons::Id::Add));
    auto* remove = new QPushButton(QStringLiteral("Remove"));
    remove->setIcon(icons::icon(icons::Id::Remove));
    rowButtons->addWidget(add, 1);
    rowButtons->addWidget(remove, 1);
    il->addLayout(rowButtons);
    il->addWidget(mutedLabel(QStringLiteral("Enter an isotope such as U235, or an element such as O for natural isotopic composition.")));
    inputTabs_->addTab(isoPage, QStringLiteral("Isotopes"));

    auto* formulaPage = new QWidget;
    auto* fl = new QVBoxLayout(formulaPage);
    fl->setContentsMargins(0, 10, 0, 0);
    fl->setSpacing(8);
    formula_ = new QLineEdit;
    formula_->setPlaceholderText(QStringLiteral("H2O   or   12C 1, 1H 2"));
    fl->addWidget(formula_);
    formulaStatus_ = mutedLabel({});
    fl->addWidget(formulaStatus_);
    fl->addWidget(mutedLabel(QStringLiteral("A chemical formula (H2O, UO2, Ca(OH)2) or isotopes with counts (12C 1, 1H 2). The mass number precedes the symbol, for example 235U.")));
    fl->addStretch(1);
    inputTabs_->addTab(formulaPage, QStringLiteral("Formula"));
    compositionSection_->body()->addWidget(inputTabs_);

    auto* densityGrid = new FormGrid;
    density_ = makeSpin(0.0, 1.0e6, 6);
    densityUnit_ = new QComboBox;
    densityUnit_->addItems({QStringLiteral("g/cm³"), QStringLiteral("kg/m³"), QStringLiteral("atoms/b·cm")});
    densityUnit_->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    densityUnit_->setMinimumWidth(densityUnit_->fontMetrics().horizontalAdvance(QStringLiteral("atoms/b·cm")) + 44);
    densityGrid->addRow(QStringLiteral("Density"), evenRow({density_, densityUnit_}));
    compositionSection_->body()->addLayout(densityGrid);
    bl->addWidget(compositionSection_);

    thermalSection_ = new Section(QStringLiteral("Thermal scattering"), nullptr, true);
    thermal_ = new QTableWidget(0, 2);
    thermal_->setHorizontalHeaderLabels({QStringLiteral("Atom"), QStringLiteral("Table")});
    thermal_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    thermal_->verticalHeader()->hide();
    thermal_->setMaximumHeight(120);
    thermalSection_->body()->addWidget(thermal_);
    auto* thermalButtons = new QHBoxLayout;
    addThermal_ = new QPushButton(QStringLiteral("Add Table"));
    addThermal_->setIcon(icons::icon(icons::Id::Add));
    auto* removeThermal = new QPushButton(QStringLiteral("Remove"));
    thermalButtons->addWidget(addThermal_, 1);
    thermalButtons->addWidget(removeThermal, 1);
    thermalSection_->body()->addLayout(thermalButtons);
    thermalHint_ = mutedLabel(QStringLiteral("For bound atoms such as hydrogen in water or carbon in graphite. Tables are read from the configured nuclear data library."));
    thermalSection_->body()->addWidget(thermalHint_);
    bl->addWidget(thermalSection_);

    summarySection_ = new Section(QStringLiteral("Resulting composition"), nullptr, true);
    summary_ = new QTableWidget(0, 3);
    summary_->setHorizontalHeaderLabels({QStringLiteral("Isotope"), QStringLiteral("Atom %"), QStringLiteral("Weight %")});
    summary_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    summary_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    summary_->horizontalHeader()->setMinimumSectionSize(60);
    summary_->verticalHeader()->hide();
    summary_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    summary_->setSelectionMode(QAbstractItemView::NoSelection);
    summary_->setMinimumHeight(90);
    summary_->setMaximumHeight(180);
    summarySection_->body()->addWidget(summary_);
    summaryInfo_ = mutedLabel({});
    summarySection_->body()->addWidget(summaryInfo_);
    bl->addWidget(summarySection_);

    messages_ = new QLabel;
    messages_->setWordWrap(true);
    messages_->setTextFormat(Qt::RichText);
    messages_->setContentsMargins(0, 6, 0, 0);
    bl->addWidget(messages_);
    compositionSection_->setExpanded(true);
    relaxMinimumSizes(this);

    connect(presetButton_, &QPushButton::clicked, this, &MaterialEditor::chooseAndApplyPreset);
    connect(holeBox_, &QCheckBox::toggled, this, [this](bool on) {
        if (updating_) return;
        material_.hole = on;
        rebuildFromMaterial();
        emitChange();
    });
    connect(percentMode_, &QComboBox::currentIndexChanged, this, [this](int i) {
        if (updating_) return;
        material_.percentMode = i == 1 ? PercentMode::Weight : PercentMode::Atom;
        material_.presetName.clear();
        refreshSummary();
        emitChange();
    });
    connect(inputTabs_, &QTabWidget::currentChanged, this, [this](int i) {
        if (updating_) return;
        material_.input = i == 1 ? CompositionInput::Formula : CompositionInput::Isotopes;
        material_.presetName.clear();
        refreshSummary();
        emitChange();
    });
    connect(add, &QPushButton::clicked, this, [this] {
        updating_ = true;
        addComponentRow(QString(), 0.0);
        updating_ = false;
        components_->editItem(components_->item(components_->rowCount() - 1, 0));
    });
    connect(remove, &QPushButton::clicked, this, [this] {
        const int row = components_->currentRow();
        if (row < 0) return;
        components_->removeRow(row);
        collectComponents();
        refreshSummary();
        emitChange();
    });
    connect(components_, &QTableWidget::itemChanged, this, [this](QTableWidgetItem*) {
        if (updating_) return;
        collectComponents();
        material_.presetName.clear();
        refreshSummary();
        emitChange();
    });
    connect(formula_, &QLineEdit::textEdited, this, [this](const QString& text) {
        material_.formula = text;
        material_.presetName.clear();
        refreshSummary();
        emitChange();
    });
    connect(density_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) {
        if (updating_) return;
        material_.density = v;
        refreshSummary();
        emitChange();
    });
    connect(densityUnit_, &QComboBox::currentIndexChanged, this, [this](int i) {
        if (updating_) return;
        material_.densityUnit = i == 1 ? DensityUnit::KgPerM3 : (i == 2 ? DensityUnit::AtomPerBarnCm : DensityUnit::GramPerCm3);
        refreshSummary();
        emitChange();
    });
    connect(addThermal_, &QPushButton::clicked, this, [this] {
        const ResolvedMaterial r = resolveMaterial(material_);
        QString nuclide = r.nuclides.isEmpty() ? QString() : r.nuclides.first().name;
        for (const ResolvedNuclide& n : r.nuclides)
            if (n.name == QLatin1String("H1")) nuclide = n.name;
        updating_ = true;
        addThermalRow(nuclide, QString());
        updating_ = false;
        collectThermal();
        emitChange();
    });
    connect(removeThermal, &QPushButton::clicked, this, [this] {
        const int row = thermal_->currentRow();
        if (row < 0) return;
        thermal_->removeRow(row);
        collectThermal();
        refreshSummary();
        emitChange();
    });
    connect(&NuclearLibrary::instance(), &NuclearLibrary::changed, this, [this] { rebuildFromMaterial(); });
    rebuildFromMaterial();
}

void MaterialEditor::setHoleAllowed(bool allowed) {
    holeAllowed_ = allowed;
    holeBox_->setVisible(allowed);
}

void MaterialEditor::setCompact(bool compact) {
    summary_->setMaximumHeight(compact ? 120 : 170);
}

void MaterialEditor::setMaterial(const Material& material) {
    material_ = material;
    rebuildFromMaterial();
}

QStringList MaterialEditor::speciesChoices() const {
    QStringList list = ReferenceData::instance().elementSymbols();
    const auto& lib = NuclearLibrary::instance();
    if (lib.status().loaded) {
        QStringList nuclides = lib.nuclides();
        std::sort(nuclides.begin(), nuclides.end());
        list += nuclides;
    }
    return list;
}

void MaterialEditor::addComponentRow(const QString& species, double percent) {
    const int row = components_->rowCount();
    components_->insertRow(row);
    auto* a = new QTableWidgetItem(species);
    auto* b = new QTableWidgetItem;
    b->setData(Qt::EditRole, percent);
    b->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    components_->setItem(row, 0, a);
    components_->setItem(row, 1, b);
}

void MaterialEditor::collectComponents() {
    material_.components.clear();
    for (int r = 0; r < components_->rowCount(); ++r) {
        const QString species = components_->item(r, 0)->text().trimmed();
        const double percent = components_->item(r, 1)->data(Qt::EditRole).toDouble();
        material_.components.append({species, percent});
    }
}

void MaterialEditor::addThermalRow(const QString& nuclide, const QString& table) {
    const int row = thermal_->rowCount();
    thermal_->insertRow(row);
    auto* nuclideBox = new QComboBox;
    const ResolvedMaterial r = resolveMaterial(material_);
    QStringList names;
    for (const ResolvedNuclide& n : r.nuclides) names << n.name;
    if (!nuclide.isEmpty() && !names.contains(nuclide)) names << nuclide;
    nuclideBox->addItems(names);
    nuclideBox->setCurrentText(nuclide);
    auto* tableBox = new QComboBox;
    auto fillTables = [this, nuclideBox, tableBox](const QString& selected) {
        NuclideName id;
        const QString symbol = ReferenceData::parseNuclide(nuclideBox->currentText(), &id) ? id.symbol : QString();
        QStringList tables = NuclearLibrary::instance().thermalTablesFor(symbol);
        if (tables.isEmpty()) tables = NuclearLibrary::instance().thermalTables();
        tableBox->blockSignals(true);
        tableBox->clear();
        tableBox->addItems(tables);
        if (!selected.isEmpty()) {
            if (tableBox->findText(selected) < 0) tableBox->addItem(selected);
            tableBox->setCurrentText(selected);
        }
        tableBox->blockSignals(false);
    };
    fillTables(table);
    thermal_->setCellWidget(row, 0, nuclideBox);
    thermal_->setCellWidget(row, 1, tableBox);
    connect(nuclideBox, &QComboBox::currentTextChanged, this, [this, fillTables](const QString&) {
        if (updating_) return;
        fillTables(QString());
        collectThermal();
        emitChange();
    });
    connect(tableBox, &QComboBox::currentTextChanged, this, [this](const QString&) {
        if (updating_) return;
        collectThermal();
        emitChange();
    });
}

void MaterialEditor::collectThermal() {
    material_.thermal.clear();
    for (int r = 0; r < thermal_->rowCount(); ++r) {
        auto* a = qobject_cast<QComboBox*>(thermal_->cellWidget(r, 0));
        auto* b = qobject_cast<QComboBox*>(thermal_->cellWidget(r, 1));
        if (a && b && !b->currentText().isEmpty()) material_.thermal.append({a->currentText(), b->currentText()});
    }
}

void MaterialEditor::rebuildFromMaterial() {
    updating_ = true;
    const bool library = NuclearLibrary::instance().status().loaded;
    holeBox_->setChecked(material_.hole);
    body_->setVisible(!material_.hole);
    presetButton_->setEnabled(!material_.hole);
    presetLabel_->setText(material_.presetName.isEmpty() ? QStringLiteral("Select from library…") : material_.presetName);
    presetButton_->setToolTip(material_.presetName.isEmpty() ? QStringLiteral("Select a material from the library, for example water, concrete or steel.")
                                                             : QStringLiteral("%1 — select to choose another material").arg(material_.presetName));
    inputTabs_->setCurrentIndex(material_.input == CompositionInput::Formula ? 1 : 0);
    percentMode_->setCurrentIndex(material_.percentMode == PercentMode::Weight ? 1 : 0);
    components_->setRowCount(0);
    for (const MaterialComponent& c : material_.components) addComponentRow(c.species, c.percent);
    if (auto* d = dynamic_cast<SpeciesDelegate*>(components_->itemDelegateForColumn(0))) d->setChoices(speciesChoices());
    formula_->setText(material_.formula);
    density_->setValue(material_.density);
    densityUnit_->setCurrentIndex(material_.densityUnit == DensityUnit::KgPerM3 ? 1 : (material_.densityUnit == DensityUnit::AtomPerBarnCm ? 2 : 0));
    thermal_->setRowCount(0);
    for (const ThermalAssignment& t : material_.thermal) addThermalRow(t.nuclide, t.table);
    addThermal_->setEnabled(library && !NuclearLibrary::instance().thermalTables().isEmpty());
    thermalHint_->setText(library ? QStringLiteral("For bound atoms such as hydrogen in water or carbon in graphite. Tables are read from the configured nuclear data library.")
                                  : QStringLiteral("Load a nuclear data library in Settings to select scattering tables."));
    updating_ = false;
    refreshSummary();
}

void MaterialEditor::refreshSummary() {
    summary_->setRowCount(0);
    messages_->clear();
    summaryInfo_->clear();
    const QStringList unitNames = {QStringLiteral("g/cm³"), QStringLiteral("kg/m³"), QStringLiteral("atoms/b·cm")};
    const int unitIndex = material_.densityUnit == DensityUnit::KgPerM3 ? 1 : (material_.densityUnit == DensityUnit::AtomPerBarnCm ? 2 : 0);
    const QString composition = material_.label();
    compositionSection_->setSummary(composition.isEmpty() ? QStringLiteral("Not set")
                                                          : QStringLiteral("%1 · %2 %3").arg(composition).arg(material_.density, 0, 'g', 5).arg(unitNames[unitIndex]),
                                    composition.isEmpty());
    thermalSection_->setSummary(material_.thermal.isEmpty() ? QStringLiteral("None") : QStringLiteral("%1 table(s)").arg(material_.thermal.size()));
    summarySection_->setSummary(QString());
    if (material_.hole) return;
    if (material_.input == CompositionInput::Formula) {
        QVector<FormulaEntry> entries;
        QString error;
        if (material_.formula.trimmed().isEmpty()) formulaStatus_->setText({});
        else if (parseFormula(material_.formula, &entries, &error)) {
            QStringList parts;
            for (const FormulaEntry& e : entries) parts << QStringLiteral("%1 × %2").arg(e.species).arg(e.count, 0, 'g', 6);
            formulaStatus_->setText(QStringLiteral("Parsed: ") + parts.join(QStringLiteral(", ")));
        } else {
            formulaStatus_->setText(QStringLiteral("<span style='color:#e5534b'>%1</span>").arg(error));
        }
    }
    const bool hasInput = material_.input == CompositionInput::Formula ? !material_.formula.trimmed().isEmpty() : !material_.components.isEmpty();
    if (!hasInput) {
        messages_->setText(QStringLiteral("<span style='color:#a3a3a3'>Enter a composition or select a material from the library.</span>"));
        return;
    }
    const ResolvedMaterial r = resolveMaterial(material_);
    QStringList html;
    for (const QString& e : r.errors) html << QStringLiteral("<span style='color:#e5534b'>● %1</span>").arg(e.toHtmlEscaped());
    for (const QString& w : r.warnings) html << QStringLiteral("<span style='color:#ffb71b'>● %1</span>").arg(w.toHtmlEscaped());
    if (r.ok) {
        const int shown = std::min<int>(r.nuclides.size(), 60);
        summary_->setRowCount(shown);
        for (int i = 0; i < shown; ++i) {
            const ResolvedNuclide& n = r.nuclides[i];
            summary_->setItem(i, 0, new QTableWidgetItem(n.name));
            auto* a = new QTableWidgetItem(QString::number(n.atomFraction * 100.0, 'g', 6));
            auto* w = new QTableWidgetItem(QString::number(n.weightFraction * 100.0, 'g', 6));
            a->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            w->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            summary_->setItem(i, 1, a);
            summary_->setItem(i, 2, w);
        }
        summarySection_->setSummary(QStringLiteral("%1 isotopes").arg(r.nuclides.size()));
        summaryInfo_->setText(QStringLiteral("%1 isotopes · %2 g/cm³ · %3 atoms/b·cm · mean mass %4 u")
                                  .arg(r.nuclides.size())
                                  .arg(r.massDensity, 0, 'g', 5)
                                  .arg(r.atomDensity, 0, 'g', 5)
                                  .arg(r.meanAtomicMass, 0, 'f', 3));
    }
    messages_->setText(html.join(QStringLiteral("<br>")));
}

void MaterialEditor::emitChange() { emit materialChanged(material_); }

void MaterialEditor::chooseAndApplyPreset() {
    PresetDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted || dialog.selectedName().isEmpty()) return;
    material_ = Material::fromPreset(dialog.selectedName());
    rebuildFromMaterial();
    emitChange();
}

}
