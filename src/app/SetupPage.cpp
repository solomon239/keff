#include "app/SetupPage.h"

#include <QFormLayout>
#include <QLocale>
#include <QHBoxLayout>
#include <QPushButton>
#include <QScrollArea>

#include "app/AdvancedTransportSection.h"
#include "app/Icons.h"
#include "model/Capabilities.h"

namespace keff {

namespace {

QString modeDescription(SimMode mode) {
    switch (mode) {
    case SimMode::SteadyState:
        return QStringLiteral("Calculates the equilibrium radiation field. The problem is time independent.");
    case SimMode::Eigenvalue:
        return QStringLiteral("Calculates k-effective for a fissile system. Moving bodies are permitted; the run then proceeds in time steps.");
    case SimMode::Transient:
        return QStringLiteral("Calculates the time-dependent response, including moving bodies, timed sources and radioactive decay.");
    }
    return {};
}

}

SetupPage::SetupPage(Document* doc, QWidget* parent) : QWidget(parent), doc_(doc) {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    outer->addWidget(scroll);
    auto* page = new QWidget;
    auto* pageLayout = new QVBoxLayout(page);
    pageLayout->setContentsMargins(28, 24, 28, 28);
    auto* column = new QWidget;
    auto* col = new QVBoxLayout(column);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(10);
    pageLayout->addWidget(centeredColumn(column, 820));
    pageLayout->addStretch(1);
    scroll->setWidget(page);

    auto makeCard = [&](const QString& title) {
        auto* s = new Section(title);
        s->setCard(true);
        col->addWidget(s);
        return s;
    };

    typeSection_ = makeCard(QStringLiteral("Simulation type"));
    modeText_ = mutedLabel({});
    auto* change = new QPushButton(QStringLiteral("Change Type…"));
    change->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    typeSection_->body()->addWidget(modeText_);
    typeSection_->body()->addWidget(change);

    runSection_ = makeCard(QStringLiteral("Run settings"));
    auto* runHost = new QWidget;
    auto* form = new FormGrid(runHost);
    particles_ = makeSpin(1, 1e10, 0);
    particles_->setObjectName(QStringLiteral("setup_particles"));
    particles_->setToolTip(QStringLiteral("Number of particles simulated per batch. The statistical uncertainty decreases with the total number of histories; run time increases proportionally."));
    batches_ = makeIntSpin(1, 1000000);
    batches_->setObjectName(QStringLiteral("setup_batches"));
    inactive_ = makeIntSpin(0, 1000000);
    inactive_->setObjectName(QStringLiteral("setup_inactive"));
    startTime_ = makeSpin(-1e9, 1e9, 6, QStringLiteral("s"));
    startTime_->setObjectName(QStringLiteral("setup_startTime"));
    endTime_ = makeSpin(-1e9, 1e9, 6, QStringLiteral("s"));
    endTime_->setObjectName(QStringLiteral("setup_endTime"));
    steps_ = makeIntSpin(1, 100000);
    steps_->setObjectName(QStringLiteral("setup_steps"));
    seed_ = makeIntSpin(1, 2147483647);
    seed_->setObjectName(QStringLiteral("setup_seed"));
    seed_->setToolTip(QStringLiteral("The same seed reproduces the same random number sequence."));
    form->addRow(QStringLiteral("Particles per batch"), particles_);
    form->addRow(QStringLiteral("Number of batches"), batches_);
    form->addRow(QStringLiteral("Inactive batches"), inactive_);
    form->addRow(QStringLiteral("Time starts at"), startTime_);
    form->addRow(QStringLiteral("Time ends at"), endTime_);
    form->addRow(QStringLiteral("Number of time steps"), steps_);
    form->addRow(QStringLiteral("Random seed"), seed_);
    decay_ = new QCheckBox(QStringLiteral("Follow radioactive decay"));
    decay_->setObjectName(QStringLiteral("setup_decay"));
    reactions_ = new QCheckBox(QStringLiteral("Include nuclear reactions between particles and nuclei"));
    reactions_->setObjectName(QStringLiteral("setup_reactions"));
    reactions_->setToolTip(QStringLiteral("Protons and alpha particles hitting nuclei from lithium to calcium can release neutrons, protons and alpha particles (for example alpha particles on beryllium). Needs Transport protons, alpha particles and heavy ions, and the neutron data of the target isotopes. Cross sections were computed with TALYS up to 12 MeV for alpha particles and 20 MeV for protons; gamma rays from the reactions are not followed."));
    form->addFull(decay_);
    form->addFull(reactions_);
    brems_ = new QCheckBox(QStringLiteral("Electron bremsstrahlung (thick-target model)"));
    brems_->setObjectName(QStringLiteral("setup_brems"));
    form->addFull(brems_);
    electrons_ = new QCheckBox(QStringLiteral("Transport electrons and positrons (condensed history)"));
    electrons_->setObjectName(QStringLiteral("setup_electrons"));
    form->addFull(electrons_);
    ions_ = new QCheckBox(QStringLiteral("Transport protons, alpha particles and heavy ions"));
    ions_->setObjectName(QStringLiteral("setup_ions"));
    form->addFull(ions_);
    ionLargeAngle_ = new QCheckBox(QStringLiteral("Large-angle Coulomb scattering of ions (Rutherford)"));
    ionLargeAngle_->setObjectName(QStringLiteral("setup_ionLargeAngle"));
    form->addFull(ionLargeAngle_);
    runSection_->body()->addWidget(runHost);

    backgroundSection_ = makeCard(QStringLiteral("Background material"));
    backgroundSection_->body()->addWidget(mutedLabel(QStringLiteral("Fills all space not occupied by a body. Air by default.")));
    background_ = new MaterialEditor;
    background_->setObjectName(QStringLiteral("setup_background"));
    background_->setHoleAllowed(false);
    background_->setCompact(true);
    backgroundSection_->body()->addWidget(background_);

    tallySection_ = makeCard(QStringLiteral("Results to collect"));
    tallySection_->body()->addWidget(mutedLabel(QStringLiteral("Define the quantities to record. Each item is stored as a mesh result for display after the run.")));
    tallyList_ = new QListWidget;
    tallyList_->setObjectName(QStringLiteral("setup_tallyList"));
    tallyList_->setMaximumHeight(130);
    tallySection_->body()->addWidget(tallyList_);
    auto* tb = new QHBoxLayout;
    auto* addButton = new QPushButton(QStringLiteral("Add Result"));
    addButton->setIcon(icons::icon(icons::Id::Add));
    removeTally_ = new QPushButton(QStringLiteral("Remove"));
    tb->addWidget(addButton, 1);
    tb->addWidget(removeTally_, 1);
    tallySection_->body()->addLayout(tb);
    tallyEditor_ = new QWidget;
    tallyEditor_->setObjectName(QStringLiteral("setup_tallyEditor"));
    auto* tf = new FormGrid(tallyEditor_);
    tallyName_ = new QLineEdit;
    tallyName_->setObjectName(QStringLiteral("setup_tallyName"));
    tallyScore_ = new QComboBox;
    tallyScore_->setObjectName(QStringLiteral("setup_tallyScore"));
    for (const QString& sc : tallyScores()) tallyScore_->addItem(tallyScoreLabel(sc), sc);
    tf->addRow(QStringLiteral("Name"), tallyName_);
    tf->addRow(QStringLiteral("Quantity"), tallyScore_);
    reactionMt_ = makeIntSpin(1, 999);
    reactionMt_->setToolTip(QStringLiteral("ENDF reaction number (MT) of the nuclide data, for example 102 for radiative capture, 18 for fission, 16 for (n,2n), 103 for (n,p). Nuclides without this reaction contribute nothing."));
    tf->addRow(QStringLiteral("Reaction (MT)"), reactionMt_);
    doseGeometry_ = new QComboBox;
    doseGeometry_->addItem(QStringLiteral("ISO, isotropic"), QStringLiteral("ISO"));
    doseGeometry_->addItem(QStringLiteral("AP, front to back"), QStringLiteral("AP"));
    doseGeometry_->addItem(QStringLiteral("PA, back to front"), QStringLiteral("PA"));
    doseGeometry_->addItem(QStringLiteral("LLAT, from the left"), QStringLiteral("LLAT"));
    doseGeometry_->addItem(QStringLiteral("RLAT, from the right"), QStringLiteral("RLAT"));
    doseGeometry_->addItem(QStringLiteral("ROT, rotational"), QStringLiteral("ROT"));
    doseGeometry_->setToolTip(QStringLiteral("Irradiation geometry of the ICRP 116 effective dose per fluence coefficients. Neutrons and photons are converted; other particle types have no table in this version."));
    tf->addRow(QStringLiteral("Dose geometry"), doseGeometry_);
    component_ = new QComboBox;
    component_->addItem(QStringLiteral("X component"), 0);
    component_->addItem(QStringLiteral("Y component"), 1);
    component_->addItem(QStringLiteral("Z component"), 2);
    component_->setToolTip(QStringLiteral("Component of the current density vector, the flux weighted by the direction of flight."));
    tf->addRow(QStringLiteral("Current component"), component_);
    auto* particleRow = new QWidget;
    auto* pl = new QHBoxLayout(particleRow);
    pl->setContentsMargins(0, 0, 0, 0);
    const QStringList names = particleNames();
    auto* pg = new QVBoxLayout;
    auto* pg2 = new QVBoxLayout;
    for (int i = 0; i < 6; ++i) {
        particleBoxes_[i] = new QCheckBox(names[i]);
        if (i == 3) particleBoxes_[i]->setToolTip(QStringLiteral("Photon flux, total, scatter and absorption results are produced in fixed-source runs with a photon source."));
        else if (i != 0) particleBoxes_[i]->setToolTip(QStringLiteral("Flux and energy deposition of this particle are produced when the matching transport option in Run settings is on and a source of this kind is present."));
        (i < 3 ? pg : pg2)->addWidget(particleBoxes_[i]);
    }
    pl->addLayout(pg);
    pl->addLayout(pg2);
    tf->addWide(QStringLiteral("Particles"), particleRow);
    eMin_ = new SciEdit;
    eMax_ = new SciEdit;
    eMin_->setToolTip(QStringLiteral("Lowest particle energy included, in electronvolts (eV). Example: 1e-5"));
    eMax_->setToolTip(QStringLiteral("Highest particle energy included, in electronvolts (eV). Example: 2e7"));
    tf->addWide(QStringLiteral("Energy range (eV)"), evenRow({eMin_, new QLabel(QStringLiteral("to")), eMax_}));
    resolution_ = makeIntSpin(4, 400);
    resolution_->setToolTip(QStringLiteral("Number of cells along the longest side of the assembly in the 3D result."));
    tf->addRow(QStringLiteral("Grid cells"), resolution_);
    groups_ = makeIntSpin(1, 200);
    groups_->setToolTip(QStringLiteral("Number of energy groups, uniformly spaced in log energy between the limits above. One group records a single result for the whole range; more groups allow selecting a group in the results viewer."));
    tf->addRow(QStringLiteral("Energy groups"), groups_);
    tallySection_->body()->addWidget(tallyEditor_);
    tallyHint_ = mutedLabel(QStringLiteral("Select a result above to edit it, or add a new result."));
    tallySection_->body()->addWidget(tallyHint_);
    new AdvancedTransportSection(doc_, col, this);
    relaxMinimumSizes(page);

    connect(change, &QPushButton::clicked, this, &SetupPage::changeTypeRequested);
    auto setting = [this](const QString& text, const std::function<void(SimSettings&)>& fn, int key) {
        doc_->edit(text, [fn](Project& p) { fn(p.settings); }, key);
    };
    connect(particles_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [=, this](double v) { if (!refreshing_) setting(QStringLiteral("Change particles"), [v](SimSettings& s) { s.particlesPerBatch = static_cast<long long>(v); }, 8001); });
    connect(batches_, qOverload<int>(&QSpinBox::valueChanged), this, [=, this](int v) { if (!refreshing_) setting(QStringLiteral("Change batches"), [v](SimSettings& s) { s.batches = v; }, 8002); });
    connect(inactive_, qOverload<int>(&QSpinBox::valueChanged), this, [=, this](int v) { if (!refreshing_) setting(QStringLiteral("Change inactive batches"), [v](SimSettings& s) { s.inactiveBatches = v; }, 8003); });
    connect(startTime_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [=, this](double v) { if (!refreshing_) setting(QStringLiteral("Change start time"), [v](SimSettings& s) { s.startTime = v; }, 8004); });
    connect(endTime_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [=, this](double v) { if (!refreshing_) setting(QStringLiteral("Change end time"), [v](SimSettings& s) { s.endTime = v; }, 8005); });
    connect(steps_, qOverload<int>(&QSpinBox::valueChanged), this, [=, this](int v) { if (!refreshing_) setting(QStringLiteral("Change time steps"), [v](SimSettings& s) { s.timeSteps = v; }, 8006); });
    connect(seed_, qOverload<int>(&QSpinBox::valueChanged), this, [=, this](int v) { if (!refreshing_) setting(QStringLiteral("Change seed"), [v](SimSettings& s) { s.seed = v; }, 8007); });
    connect(decay_, &QCheckBox::toggled, this, [=, this](bool v) { if (!refreshing_) setting(QStringLiteral("Toggle decay"), [v](SimSettings& s) { s.includeDecay = v; }, -1); });
    connect(electrons_, &QCheckBox::toggled, this, [=, this](bool v) { if (!refreshing_) setting(QStringLiteral("Toggle electron transport"), [v](SimSettings& s) { s.transportElectrons = v; }, -1); });
    connect(ions_, &QCheckBox::toggled, this, [=, this](bool v) { if (!refreshing_) setting(QStringLiteral("Toggle ion transport"), [v](SimSettings& s) { s.transportIons = v; }, -1); });
    connect(ionLargeAngle_, &QCheckBox::toggled, this, [=, this](bool v) { if (!refreshing_) setting(QStringLiteral("Toggle ion large-angle scattering"), [v](SimSettings& s) { s.ionSingleScattering = v; }, -1); });
    connect(brems_, &QCheckBox::toggled, this, [=, this](bool v) { if (!refreshing_) setting(QStringLiteral("Toggle bremsstrahlung"), [v](SimSettings& s) { s.bremsstrahlung = v; }, -1); });
    connect(reactions_, &QCheckBox::toggled, this, [=, this](bool v) { if (!refreshing_) setting(QStringLiteral("Toggle nuclear reactions"), [v](SimSettings& s) { s.nuclearReactions = v; }, -1); });
    connect(background_, &MaterialEditor::materialChanged, this, [this](const Material& m) {
        if (refreshing_) return;
        doc_->edit(QStringLiteral("Change background material"), [&](Project& p) { p.background = m; }, 8010);
    });
    connect(addButton, &QPushButton::clicked, this, &SetupPage::addTally);
    connect(removeTally_, &QPushButton::clicked, this, &SetupPage::removeTally);
    connect(tallyList_, &QListWidget::currentRowChanged, this, [this](int) { refreshTallyEditor(); });
    connect(tallyName_, &QLineEdit::textEdited, this, [this](const QString& t) { editTally(QStringLiteral("Rename result"), [t](TallyDef& d) { d.name = t; }, 8100); });
    connect(tallyScore_, &QComboBox::currentIndexChanged, this, [this](int) {
        const QString s = tallyScore_->currentData().toString();
        editTally(QStringLiteral("Change quantity"), [s](TallyDef& d) { d.score = s; }, -1);
    });
    for (int i = 0; i < 6; ++i) {
        connect(particleBoxes_[i], &QCheckBox::toggled, this, [this](bool) {
            QStringList list;
            for (int k = 0; k < 6; ++k)
                if (particleBoxes_[k]->isChecked()) list << particleBoxes_[k]->text();
            editTally(QStringLiteral("Change particles"), [list](TallyDef& d) { d.particles = list; }, -1);
        });
    }
    connect(eMin_, &SciEdit::valueEdited, this, [this](double v) { editTally(QStringLiteral("Change energy range"), [v](TallyDef& d) { d.energyMinEv = v; }, 8101); });
    connect(eMax_, &SciEdit::valueEdited, this, [this](double v) { editTally(QStringLiteral("Change energy range"), [v](TallyDef& d) { d.energyMaxEv = v; }, 8102); });
    connect(reactionMt_, qOverload<int>(&QSpinBox::valueChanged), this, [this](int v) { editTally(QStringLiteral("Change reaction"), [v](TallyDef& d) { d.reactionMt = v; }, 8105); });
    connect(doseGeometry_, &QComboBox::currentIndexChanged, this, [this](int) {
        const QString g = doseGeometry_->currentData().toString();
        editTally(QStringLiteral("Change dose geometry"), [g](TallyDef& d) { d.doseGeometry = g; }, -1);
    });
    connect(component_, &QComboBox::currentIndexChanged, this, [this](int) {
        const int c = component_->currentData().toInt();
        editTally(QStringLiteral("Change current component"), [c](TallyDef& d) { d.component = c; }, -1);
    });
    connect(groups_, qOverload<int>(&QSpinBox::valueChanged), this, [this](int v) { editTally(QStringLiteral("Change energy groups"), [v](TallyDef& d) { d.energyGroups = v; }, 8104); });
    connect(resolution_, qOverload<int>(&QSpinBox::valueChanged), this, [this](int v) { editTally(QStringLiteral("Change grid"), [v](TallyDef& d) { d.resolution = v; }, 8103); });
    connect(doc_, &Document::projectChanged, this, &SetupPage::refresh);
    refresh();
}

void SetupPage::editTally(const QString& text, const std::function<void(TallyDef&)>& change, int mergeKey) {
    if (refreshing_) return;
    const int row = tallyList_->currentRow();
    if (row < 0) return;
    doc_->edit(text, [&](Project& p) {
        if (row < p.tallies.size()) change(p.tallies[row]);
    }, mergeKey < 0 ? -1 : mergeKey + row * 1000);
}

void SetupPage::addTally() {
    int row = 0;
    doc_->edit(QStringLiteral("Add result"), [&](Project& p) {
        TallyDef t;
        QString base = t.name;
        int n = 1;
        auto exists = [&](const QString& name) {
            for (const TallyDef& d : p.tallies) if (d.name == name) return true;
            return false;
        };
        while (exists(n == 1 ? base : QStringLiteral("%1 %2").arg(base).arg(n))) ++n;
        if (n > 1) t.name = QStringLiteral("%1 %2").arg(base).arg(n);
        if (p.mode == SimMode::Eigenvalue) {
            t.score = QStringLiteral("fission");
            t.name = n > 1 ? QStringLiteral("Fission rate %1").arg(n) : QStringLiteral("Fission rate");
        }
        p.tallies.append(t);
        row = p.tallies.size() - 1;
    });
    tallyList_->setCurrentRow(row);
}

void SetupPage::removeTally() {
    const int row = tallyList_->currentRow();
    if (row < 0) return;
    doc_->edit(QStringLiteral("Remove result"), [&](Project& p) { if (row < p.tallies.size()) p.tallies.removeAt(row); });
}

void SetupPage::refresh() {
    refreshing_ = true;
    const Project& p = doc_->project();
    const Capabilities caps = Capabilities::of(p);
    modeText_->setText(modeDescription(p.mode));
    typeSection_->setSummary(modeName(p.mode));
    runSection_->setSummary(p.isTimeDependent() ? QStringLiteral("%1 particles × %2 batches · %3 steps").arg(QLocale().toString(qlonglong(p.settings.particlesPerBatch))).arg(p.settings.batches).arg(p.settings.timeSteps)
                                                : QStringLiteral("%1 particles × %2 batches").arg(QLocale().toString(qlonglong(p.settings.particlesPerBatch))).arg(p.settings.batches));
    backgroundSection_->setSummary(p.background.label().isEmpty() ? QStringLiteral("Not set") : p.background.label(), p.background.label().isEmpty());
    tallySection_->setSummary(p.tallies.isEmpty() ? QStringLiteral("None") : QStringLiteral("%1 result(s)").arg(p.tallies.size()), p.tallies.isEmpty());
    particles_->setValue(double(p.settings.particlesPerBatch));
    batches_->setValue(p.settings.batches);
    inactive_->setValue(p.settings.inactiveBatches);
    startTime_->setValue(p.settings.startTime);
    endTime_->setValue(p.settings.endTime);
    steps_->setValue(p.settings.timeSteps);
    seed_->setValue(p.settings.seed);
    decay_->setChecked(p.settings.includeDecay);
    reactions_->setChecked(p.settings.nuclearReactions);
    brems_->setChecked(p.settings.bremsstrahlung);
    electrons_->setChecked(p.settings.transportElectrons);
    ions_->setChecked(p.settings.transportIons);
    ionLargeAngle_->setChecked(p.settings.ionSingleScattering);
    setReason(ions_, p.mode != SimMode::Eigenvalue, QStringLiteral("Ion transport applies to fixed-source runs. Eigenvalue runs follow neutrons only."),
              QStringLiteral("Slows protons, alpha particles and heavy ions down along straight steps with NIST PSTAR and ASTAR stopping powers (Bragg additivity for compounds), Bethe-Bloch above the tables, Bohr energy straggling and multiple scattering. Delta rays are deposited where they are made and nuclear reactions are not followed."));
    setReason(ionLargeAngle_, p.mode != SimMode::Eigenvalue && p.settings.transportIons, p.mode == SimMode::Eigenvalue ? QStringLiteral("Ion transport applies to fixed-source runs. Eigenvalue runs follow neutrons only.") : QStringLiteral("Turn on Transport protons, alpha particles and heavy ions first."),
              QStringLiteral("Adds single Coulomb scattering off nuclei for angles above a cut set by the multiple-scattering width of each step (screened Rutherford cross section, Geant4 G4IonCoulombCrossSection and G4IonCoulombScatteringModel, with the multiple-scattering width from the cut-off transport moment of G4WentzelOKandVIxSection). It produces the rare large-angle and backward deflections of alpha particles in a thin foil. Recoiling nuclei deposit their energy where they are made. Turn off to use Gaussian multiple scattering only."));
    setReason(electrons_, p.mode != SimMode::Eigenvalue, QStringLiteral("Electron transport applies to fixed-source runs. Eigenvalue runs follow neutrons only."),
              QStringLiteral("Follows electrons and positrons step by step (restricted energy loss, delta rays, bremsstrahlung photons, multiple scattering, annihilation) using Geant4 formulas and OpenMC bremsstrahlung data. Also applies to photon sources: photoelectrons, Compton electrons and pairs are then transported instead of being absorbed on the spot or replaced by the thick-target model."));
    bool photonRun = p.mode != SimMode::Eigenvalue;
    bool anyPhotonSource = false;
    for (const Body& b : p.bodies)
        if (b.source.enabled && b.source.particle == ParticleType::Photon) anyPhotonSource = true;
    photonRun = photonRun && anyPhotonSource;
    setReason(brems_, photonRun, QStringLiteral("Applies to fixed-source runs with a photon source. Add a photon source to a body to use it."),
              QStringLiteral("Electrons and positrons are not followed. With this option they emit bremsstrahlung photons along their direction of motion (thick-target model). Without it their energy is deposited where they are produced."));
    setReason(inactive_, caps.inactiveBatches, inactiveUnavailableReason(), QStringLiteral("Early batches used only to let the fission source settle. They are not counted in the results."));
    for (QWidget* w : {static_cast<QWidget*>(startTime_), static_cast<QWidget*>(endTime_), static_cast<QWidget*>(steps_)})
        setReason(w, caps.timeRange, timeRangeUnavailableReason());
    setReason(decay_, caps.decay, decayUnavailableReason(), QStringLiteral("Follows the decay chain of every nuclide-emission source: the activity falls with the half-life, and daughter nuclides grow in and add their own lines (Bateman equations, solved with CRAM)."));
    if (background_->material().toJson() != p.background.toJson()) background_->setMaterial(p.background);

    const int previous = tallyList_->currentRow();
    {
        const QSignalBlocker block(tallyList_);
        tallyList_->clear();
        for (const TallyDef& t : p.tallies) tallyList_->addItem(t.name == tallyScoreLabel(t.score) ? t.name : QStringLiteral("%1  ·  %2").arg(t.name, tallyScoreLabel(t.score)));
        if (!p.tallies.isEmpty()) tallyList_->setCurrentRow(std::clamp(previous, 0, int(p.tallies.size()) - 1));
    }
    refreshing_ = false;
    refreshTallyEditor();
}

void SetupPage::refreshTallyEditor() {
    const bool was = refreshing_;
    refreshing_ = true;
    const int row = tallyList_->currentRow();
    const Project& p = doc_->project();
    const bool valid = row >= 0 && row < p.tallies.size();
    tallyEditor_->setVisible(valid);
    tallyHint_->setVisible(!valid);
    removeTally_->setEnabled(valid);
    if (valid) {
        const TallyDef& t = p.tallies[row];
        if (tallyName_->text() != t.name) tallyName_->setText(t.name);
        tallyScore_->setCurrentIndex(std::max(0, tallyScore_->findData(t.score)));
        for (int i = 0; i < 6; ++i) particleBoxes_[i]->setChecked(t.particles.contains(particleBoxes_[i]->text()));
        if (!eMin_->hasFocus()) eMin_->setValue(t.energyMinEv);
        if (!eMax_->hasFocus()) eMax_->setValue(t.energyMaxEv);
        resolution_->setValue(t.resolution);
        groups_->setValue(t.energyGroups);
        reactionMt_->setValue(t.reactionMt);
        doseGeometry_->setCurrentIndex(std::max(0, doseGeometry_->findData(t.doseGeometry)));
        component_->setCurrentIndex(std::max(0, component_->findData(t.component)));
        const QString why = QStringLiteral("Applies only when the quantity is %1.");
        const bool isReaction = t.score == QLatin1String("reaction"), isDose = t.score == QLatin1String("dose"), isCurrent = t.score == QLatin1String("current");
        reactionMt_->setEnabled(isReaction);
        doseGeometry_->setEnabled(isDose);
        component_->setEnabled(isCurrent);
        if (isReaction) reactionMt_->setToolTip(QStringLiteral("ENDF reaction number (MT) of the nuclide data, for example 102 for radiative capture, 18 for fission, 16 for (n,2n), 103 for (n,p). Nuclides without this reaction contribute nothing."));
        else reactionMt_->setToolTip(why.arg(QStringLiteral("a reaction rate by MT number")));
        if (isDose) doseGeometry_->setToolTip(QStringLiteral("Irradiation geometry of the ICRP 116 effective dose per fluence coefficients. Neutrons and photons are converted; other particle types have no table in this version."));
        else doseGeometry_->setToolTip(why.arg(QStringLiteral("effective dose")));
        if (isCurrent) component_->setToolTip(QStringLiteral("Component of the current density vector, the flux weighted by the direction of flight."));
        else component_->setToolTip(why.arg(QStringLiteral("current density")));
    }
    refreshing_ = was;
}

}
