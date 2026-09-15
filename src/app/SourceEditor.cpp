#include "app/SourceEditor.h"

#include <QHeaderView>
#include <QHBoxLayout>
#include <QPushButton>
#include <QStandardItemModel>

#include "data/NuclearLibrary.h"
#include "data/ReferenceData.h"

namespace keff {

namespace {

QString g(double v) { return QString::number(v, 'g', 5); }

QLabel* axisLabel(const QString& text) {
    auto* l = new QLabel(text);
    l->setProperty("muted", true);
    return l;
}

}

SourceEditor::SourceEditor(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    particleSection_ = new Section(QStringLiteral("Particle and intensity"), nullptr, true);
    auto* particleHost = new QWidget;
    particleGrid_ = new FormGrid(particleHost);
    particle_ = new QComboBox;
    particle_->addItems(particleNames());
    particleGrid_->addRow(QStringLiteral("Particle"), particle_);
    ionZ_ = makeIntSpin(1, 118);
    ionA_ = makeIntSpin(1, 300);
    ionRow_ = evenRow({axisLabel(QStringLiteral("Z")), ionZ_, axisLabel(QStringLiteral("A")), ionA_});
    particleGrid_->addRow(QStringLiteral("Ion"), ionRow_);
    intensity_ = new SciEdit;
    intensity_->setToolTip(QStringLiteral("Particles emitted per second, for example 1e6."));
    particleGrid_->addRow(QStringLiteral("Particles per second"), intensity_);
    particleSection_->body()->addWidget(particleHost);
    root->addWidget(particleSection_);

    directionSection_ = new Section(QStringLiteral("Direction"), nullptr, true);
    auto* directionHost = new QWidget;
    directionGrid_ = new FormGrid(directionHost);
    angle_ = new QComboBox;
    angle_->addItems({QStringLiteral("Isotropic"), QStringLiteral("Single direction"), QStringLiteral("Cone"), QStringLiteral("Cosine")});
    angle_->setToolTip(QStringLiteral("Isotropic: all directions. Cone: spread around a direction. Cosine: surface-like emission."));
    directionGrid_->addRow(QStringLiteral("Emission"), angle_);
    dirX_ = makeSpin(-1e6, 1e6, 4);
    dirY_ = makeSpin(-1e6, 1e6, 4);
    dirZ_ = makeSpin(-1e6, 1e6, 4);
    directionRow_ = evenRow({axisLabel(QStringLiteral("X")), dirX_, axisLabel(QStringLiteral("Y")), dirY_, axisLabel(QStringLiteral("Z")), dirZ_}, 5);
    directionGrid_->addWide(QStringLiteral("Direction"), directionRow_);
    coneAngle_ = makeSpin(0.1, 180.0, 2, QStringLiteral("°"));
    directionGrid_->addRow(QStringLiteral("Cone half-angle"), coneAngle_);
    beamRadius_ = makeSpin(0.0, 1e6, 4, QStringLiteral("cm"));
    beamRadius_->setToolTip(QStringLiteral("0 gives a thin pencil beam."));
    directionGrid_->addRow(QStringLiteral("Beam radius"), beamRadius_);
    directionSection_->body()->addWidget(directionHost);
    root->addWidget(directionSection_);

    energySection_ = new Section(QStringLiteral("Energy"), nullptr, true);
    auto* energyHost = new QWidget;
    energyGrid_ = new FormGrid(energyHost);
    spectrum_ = new QComboBox;
    spectrum_->addItems({QStringLiteral("Single energy"), QStringLiteral("Energy list"), QStringLiteral("Watt fission"),
                         QStringLiteral("Thermal (Maxwell)"), QStringLiteral("Fission of a nuclide"), QStringLiteral("Emission of a nuclide")});
    energyGrid_->addRow(QStringLiteral("Spectrum"), spectrum_);
    spectrumPages_ = new QStackedWidget;
    energy_ = makeSpin(1e-11, 1e5, 6, QStringLiteral("MeV"));
    spectrumPages_->addWidget(energy_);
    auto* linePage = new QWidget;
    auto* ll = new QVBoxLayout(linePage);
    ll->setContentsMargins(0, 0, 0, 0);
    ll->setSpacing(6);
    lines_ = new QTableWidget(0, 2);
    lines_->setHorizontalHeaderLabels({QStringLiteral("Energy (MeV)"), QStringLiteral("Probability")});
    lines_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    lines_->verticalHeader()->hide();
    lines_->setMinimumHeight(90);
    lines_->setMaximumHeight(140);
    ll->addWidget(lines_);
    auto* lb = new QHBoxLayout;
    auto* addLine = new QPushButton(QStringLiteral("Add"));
    auto* removeLine = new QPushButton(QStringLiteral("Remove"));
    lb->addWidget(addLine, 1);
    lb->addWidget(removeLine, 1);
    ll->addLayout(lb);
    spectrumPages_->addWidget(linePage);
    wattA_ = makeSpin(1e-6, 1e3, 5, QStringLiteral("MeV"));
    wattB_ = makeSpin(1e-6, 1e3, 5, QStringLiteral("/MeV"));
    spectrumPages_->addWidget(evenRow({axisLabel(QStringLiteral("a")), wattA_, axisLabel(QStringLiteral("b")), wattB_}));
    temperature_ = makeSpin(1.0, 1e9, 2, QStringLiteral("K"));
    spectrumPages_->addWidget(temperature_);
    fissionNuclide_ = new QComboBox;
    fissionNuclide_->setEditable(true);
    fissionNuclide_->addItems({QStringLiteral("U235"), QStringLiteral("U238"), QStringLiteral("Pu239"), QStringLiteral("Pu241"), QStringLiteral("U233")});
    spectrumPages_->addWidget(fissionNuclide_);
    emissionNuclide_ = new QLineEdit;
    emissionNuclide_->setPlaceholderText(QStringLiteral("e.g. Co60, Cs137"));
    spectrumPages_->addWidget(emissionNuclide_);
    energyGrid_->addFull(spectrumPages_);
    energyGrid_->addFull(mutedLabel(QStringLiteral("Fission spectra are read from the nuclear data. Emission lines are read from the decay data (depletion chain). With emission, the intensity is the activity in Bq and the particle selects which emissions are used.")));
    energySection_->body()->addWidget(energyHost);
    root->addWidget(energySection_);

    timeSection_ = new Section(QStringLiteral("Time window"), nullptr, true);
    auto* timeHost = new QWidget;
    timeGrid_ = new FormGrid(timeHost);
    timed_ = new QCheckBox(QStringLiteral("Emit only between a start and stop time"));
    timeGrid_->addFull(timed_);
    start_ = makeSpin(-1e9, 1e9, 6, QStringLiteral("s"));
    stop_ = makeSpin(-1e9, 1e9, 6, QStringLiteral("s"));
    timeRow_ = evenRow({axisLabel(QStringLiteral("Start")), start_, axisLabel(QStringLiteral("Stop")), stop_});
    timeGrid_->addFull(timeRow_);
    timeHint_ = mutedLabel({});
    timeGrid_->addFull(timeHint_);
    timeSection_->body()->addWidget(timeHost);
    root->addWidget(timeSection_);

    particleSection_->setExpanded(true);
    relaxMinimumSizes(this);

    connect(particle_, &QComboBox::currentIndexChanged, this, [this](int i) {
        if (updating_) return;
        source_.particle = static_cast<ParticleType>(i);
        updateVisibility();
        changed();
    });
    connect(ionZ_, qOverload<int>(&QSpinBox::valueChanged), this, [this](int v) { if (!updating_) { source_.heavyIonZ = v; changed(); } });
    connect(ionA_, qOverload<int>(&QSpinBox::valueChanged), this, [this](int v) { if (!updating_) { source_.heavyIonA = v; changed(); } });
    connect(intensity_, &SciEdit::valueEdited, this, [this](double v) { if (!updating_) { source_.intensity = v; changed(); } });
    connect(angle_, &QComboBox::currentIndexChanged, this, [this](int i) {
        if (updating_) return;
        source_.angle = static_cast<AngleType>(i);
        updateVisibility();
        changed();
    });
    auto dirChanged = [this] {
        if (updating_) return;
        source_.direction = {dirX_->value(), dirY_->value(), dirZ_->value()};
        changed();
    };
    connect(dirX_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, dirChanged);
    connect(dirY_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, dirChanged);
    connect(dirZ_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, dirChanged);
    connect(coneAngle_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) { if (!updating_) { source_.coneHalfAngle = v; changed(); } });
    connect(beamRadius_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) { if (!updating_) { source_.beamRadius = v; changed(); } });
    connect(spectrum_, &QComboBox::currentIndexChanged, this, [this](int i) {
        if (updating_) return;
        source_.spectrum = static_cast<SpectrumType>(i);
        spectrumPages_->setCurrentIndex(i);
        changed();
    });
    connect(energy_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) { if (!updating_) { source_.energyMeV = v; changed(); } });
    connect(wattA_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) { if (!updating_) { source_.wattA = v; changed(); } });
    connect(wattB_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) { if (!updating_) { source_.wattB = v; changed(); } });
    connect(temperature_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) { if (!updating_) { source_.temperatureK = v; changed(); } });
    connect(fissionNuclide_, &QComboBox::currentTextChanged, this, [this](const QString& t) { if (!updating_) { source_.fissionNuclide = t.trimmed(); changed(); } });
    connect(emissionNuclide_, &QLineEdit::editingFinished, this, [this] {
        if (updating_) return;
        source_.emissionNuclide = emissionNuclide_->text().trimmed();
        changed();
    });
    connect(timed_, &QCheckBox::toggled, this, [this](bool on) {
        if (updating_) return;
        source_.timed = on;
        updateVisibility();
        changed();
    });
    connect(start_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) { if (!updating_) { source_.startTime = v; changed(); } });
    connect(stop_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) { if (!updating_) { source_.stopTime = v; changed(); } });
    connect(addLine, &QPushButton::clicked, this, [this] {
        if (updating_) return;
        source_.lines.append({1.0, 1.0});
        load();
        changed();
    });
    connect(removeLine, &QPushButton::clicked, this, [this] {
        const int r = lines_->currentRow();
        if (r < 0 || updating_) return;
        source_.lines.removeAt(r);
        load();
        changed();
    });
    connect(lines_, &QTableWidget::itemChanged, this, [this](QTableWidgetItem*) {
        if (updating_) return;
        source_.lines.clear();
        for (int r = 0; r < lines_->rowCount(); ++r)
            source_.lines.append({lines_->item(r, 0)->text().toDouble(), lines_->item(r, 1)->text().toDouble()});
        changed();
    });
}

void SourceEditor::setSource(const SourceDef& source, BodyKind kind, const Capabilities& caps) {
    source_ = source;
    kind_ = kind;
    caps_ = caps;
    load();
}

void SourceEditor::load() {
    updating_ = true;
    particle_->setCurrentIndex(static_cast<int>(source_.particle));
    ionZ_->setValue(source_.heavyIonZ);
    ionA_->setValue(source_.heavyIonA);
    intensity_->setValue(source_.intensity);
    angle_->setCurrentIndex(static_cast<int>(source_.angle));
    dirX_->setValue(source_.direction.x);
    dirY_->setValue(source_.direction.y);
    dirZ_->setValue(source_.direction.z);
    coneAngle_->setValue(source_.coneHalfAngle);
    beamRadius_->setValue(source_.beamRadius);
    spectrum_->setCurrentIndex(static_cast<int>(source_.spectrum));
    spectrumPages_->setCurrentIndex(static_cast<int>(source_.spectrum));
    energy_->setValue(source_.energyMeV);
    wattA_->setValue(source_.wattA);
    wattB_->setValue(source_.wattB);
    temperature_->setValue(source_.temperatureK);
    fissionNuclide_->setCurrentText(source_.fissionNuclide);
    emissionNuclide_->setText(source_.emissionNuclide);
    lines_->setRowCount(source_.lines.size());
    for (int r = 0; r < source_.lines.size(); ++r) {
        lines_->setItem(r, 0, new QTableWidgetItem(QString::number(source_.lines[r].energyMeV, 'g', 8)));
        lines_->setItem(r, 1, new QTableWidgetItem(QString::number(source_.lines[r].probability, 'g', 8)));
    }
    timed_->setChecked(source_.timed);
    start_->setValue(source_.startTime);
    stop_->setValue(source_.stopTime);
    updating_ = false;
    updateVisibility();
}

void SourceEditor::updateVisibility() {
    const bool beam = kind_ == BodyKind::BeamSource;
    if (auto* spectrumModel = qobject_cast<QStandardItemModel*>(spectrum_->model())) {
        const bool photon = source_.particle == ParticleType::Photon;
        for (int i = 2; i <= 4; ++i) {
            QStandardItem* item = spectrumModel->item(i);
            if (!item) continue;
            item->setEnabled(!photon);
            item->setToolTip(photon ? QStringLiteral("Watt, Maxwell and fission spectra describe neutrons. Photon sources use a single energy or an energy list.") : QString());
        }
        if (photon && source_.spectrum != SpectrumType::Monoenergetic && source_.spectrum != SpectrumType::Discrete && source_.spectrum != SpectrumType::Emission) {
            const bool was = updating_;
            updating_ = true;
            source_.spectrum = SpectrumType::Monoenergetic;
            spectrum_->setCurrentIndex(0);
            spectrumPages_->setCurrentIndex(0);
            updating_ = was;
        }
    }
    particleGrid_->setRowVisible(ionRow_, source_.particle == ParticleType::HeavyIon);
    directionSection_->setTitle(beam ? QStringLiteral("Beam") : QStringLiteral("Direction"));
    directionGrid_->setRowVisible(angle_, !beam);
    const bool needsDirection = beam || source_.angle != AngleType::Isotropic;
    directionGrid_->setRowVisible(directionRow_, needsDirection);
    directionGrid_->setRowVisible(coneAngle_, !beam && source_.angle == AngleType::Cone);
    directionGrid_->setRowVisible(beamRadius_, beam);
    timed_->setEnabled(caps_.timeFunction);
    timed_->setToolTip(caps_.timeFunction ? QString() : timeFunctionUnavailableReason());
    timeRow_->setVisible(source_.timed && caps_.timeFunction);
    timeHint_->setText(caps_.timeFunction ? QString() : timeFunctionUnavailableReason());
    timeHint_->setVisible(!caps_.timeFunction);
    updateSummaries();
}

void SourceEditor::updateSummaries() {
    particleSection_->setSummary(QStringLiteral("%1 · %2 /s").arg(particleName(source_.particle), g(source_.intensity)));
    const bool beam = kind_ == BodyKind::BeamSource;
    const QString axis = QStringLiteral("(%1, %2, %3)").arg(g(source_.direction.x), g(source_.direction.y), g(source_.direction.z));
    if (beam) directionSection_->setSummary(QStringLiteral("Axis %1").arg(axis));
    else if (source_.angle == AngleType::Isotropic) directionSection_->setSummary(QStringLiteral("Isotropic"));
    else if (source_.angle == AngleType::Monodirectional) directionSection_->setSummary(QStringLiteral("Along %1").arg(axis));
    else if (source_.angle == AngleType::Cone) directionSection_->setSummary(QStringLiteral("Cone %1°").arg(g(source_.coneHalfAngle)));
    else directionSection_->setSummary(QStringLiteral("Cosine"));
    QString energy;
    switch (source_.spectrum) {
    case SpectrumType::Monoenergetic: energy = QStringLiteral("%1 MeV").arg(g(source_.energyMeV)); break;
    case SpectrumType::Discrete: energy = QStringLiteral("%1 line(s)").arg(source_.lines.size()); break;
    case SpectrumType::Watt: energy = QStringLiteral("Watt"); break;
    case SpectrumType::Thermal: energy = QStringLiteral("Thermal %1 K").arg(g(source_.temperatureK)); break;
    case SpectrumType::Fission: energy = QStringLiteral("Fission of %1").arg(source_.fissionNuclide); break;
    case SpectrumType::Emission: energy = source_.emissionNuclide.isEmpty() ? QStringLiteral("Choose a nuclide") : QStringLiteral("Emission of %1").arg(source_.emissionNuclide); break;
    }
    energySection_->setSummary(energy, source_.spectrum == SpectrumType::Emission && source_.emissionNuclide.isEmpty());
    if (!caps_.timeFunction) timeSection_->setSummary(QStringLiteral("Not available"));
    else timeSection_->setSummary(source_.timed ? QStringLiteral("%1 – %2 s").arg(g(source_.startTime), g(source_.stopTime)) : QStringLiteral("Always on"));
}

void SourceEditor::changed() {
    updateSummaries();
    emit sourceChanged(source_);
}

}
