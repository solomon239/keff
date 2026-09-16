#include "app/AdvancedTransportSection.h"

#include "model/Capabilities.h"

namespace keff {

namespace {

QSpinBox* groupSpin(int lo, int hi) { return makeIntSpin(lo, hi); }

}

template <class Spin, class Fn>
void AdvancedTransportSection::bindSpin(Spin* spin, const QString& text, int key, Fn apply) {
    if constexpr (std::is_same_v<Spin, QSpinBox>)
        connect(spin, qOverload<int>(&QSpinBox::valueChanged), this, [=, this](int v) { if (!refreshing_) change(text, [=](AdvancedSettings& a) { apply(a, v); }, key); });
    else
        connect(spin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [=, this](double v) { if (!refreshing_) change(text, [=](AdvancedSettings& a) { apply(a, v); }, key); });
}

AdvancedTransportSection::AdvancedTransportSection(Document* doc, QVBoxLayout* col, QWidget* parent) : QObject(parent), doc_(doc) {
    auto makeCard = [&](const QString& title) {
        auto* s = new Section(title);
        s->setCard(true);
        col->addWidget(s);
        return s;
    };

    varianceSection_ = makeCard(QStringLiteral("Variance reduction"));
    varianceSection_->body()->addWidget(mutedLabel(QStringLiteral("Reduces the statistical error of deep-penetration and shielding results without changing their expected value.")));
    auto* vh = new QWidget;
    auto* vf = new FormGrid(vh);
    survival_ = new QCheckBox(QStringLiteral("Survival biasing (implicit capture)"));
    survival_->setToolTip(QStringLiteral("Neutrons are not absorbed; their weight is reduced by the absorption probability instead. Low-weight neutrons are removed by Russian roulette. Photons are not affected."));
    cutoff_ = makeSpin(0.0, 1.0, 4, {}, 0.05);
    survive_ = makeSpin(0.0, 100.0, 4, {}, 0.1);
    cutoff_->setToolTip(QStringLiteral("Russian roulette is played when the particle weight falls below this value."));
    survive_->setToolTip(QStringLiteral("Weight given to particles that survive Russian roulette."));
    windows_ = new QCheckBox(QStringLiteral("Weight windows (generated during the run)"));
    windows_->setObjectName(QStringLiteral("setup_windows"));
    windows_->setToolTip(QStringLiteral("Splits particles that are too heavy and plays roulette on particles that are too light, using bounds on a regular mesh. The bounds are rebuilt from the flux of neutrons or photons during the run (MAGIC method). This costs far more time per history than an analog run."));
    ckptSurface_ = new QCheckBox(QStringLiteral("Apply windows when crossing a surface"));
    ckptSurface_->setToolTip(QStringLiteral("Also checks the weight window after every surface crossing, not only at collisions."));
    ckptCollision_ = new QCheckBox(QStringLiteral("Apply windows at collisions"));
    ckptCollision_->setToolTip(QStringLiteral("Checks the weight window after every collision."));
    meshX_ = groupSpin(1, 400);
    meshY_ = groupSpin(1, 400);
    meshZ_ = groupSpin(1, 400);
    groups_ = groupSpin(1, 200);
    upper_ = makeSpin(1.0, 1000.0, 2, {}, 0.5);
    upper_->setToolTip(QStringLiteral("Upper bound of the window divided by its lower bound."));
    survivalRatio_ = makeSpin(1.0, 1000.0, 2, {}, 0.5);
    survivalRatio_->setToolTip(QStringLiteral("Weight given to roulette survivors, as a multiple of the lower bound."));
    maxSplit_ = groupSpin(2, 1000);
    maxSplit_->setToolTip(QStringLiteral("Largest number of particles one split may create."));
    interval_ = groupSpin(1, 10000);
    interval_->setToolTip(QStringLiteral("The bounds are rebuilt after every this many batches."));
    realizations_ = groupSpin(1, 10000);
    realizations_->setToolTip(QStringLiteral("Number of batches whose flux is combined before the window estimate is restarted."));
    threshold_ = makeSpin(0.0, 1000.0, 2, {}, 0.1);
    threshold_->setToolTip(QStringLiteral("Mesh cells whose relative flux error is above this value get no window."));
    sourceBias_ = new QCheckBox(QStringLiteral("Source biasing (direction)"));
    sourceBias_->setObjectName(QStringLiteral("setup_sourceBias"));
    sourceBias_->setToolTip(QStringLiteral("Emits a fraction of the particles into a cone around an axis and corrects their weight. Valid for isotropic sources."));
    biasX_ = makeSpin(-1.0, 1.0, 3, {}, 0.1);
    biasY_ = makeSpin(-1.0, 1.0, 3, {}, 0.1);
    biasZ_ = makeSpin(-1.0, 1.0, 3, {}, 0.1);
    biasAngle_ = makeSpin(0.1, 90.0, 1, QStringLiteral("°"), 1.0);
    biasFraction_ = makeSpin(0.0, 1.0, 2, {}, 0.05);
    vf->addFull(survival_);
    vf->addRow(QStringLiteral("Weight cutoff"), cutoff_);
    vf->addRow(QStringLiteral("Survival weight"), survive_);
    vf->addFull(windows_);
    vf->addFull(ckptCollision_);
    vf->addFull(ckptSurface_);
    vf->addRow(QStringLiteral("Mesh cells X"), meshX_);
    vf->addRow(QStringLiteral("Mesh cells Y"), meshY_);
    vf->addRow(QStringLiteral("Mesh cells Z"), meshZ_);
    vf->addRow(QStringLiteral("Energy groups"), groups_);
    vf->addRow(QStringLiteral("Upper / lower ratio"), upper_);
    vf->addRow(QStringLiteral("Survival / lower ratio"), survivalRatio_);
    vf->addRow(QStringLiteral("Maximum split"), maxSplit_);
    vf->addRow(QStringLiteral("Update every (batches)"), interval_);
    vf->addRow(QStringLiteral("Batches per estimate"), realizations_);
    vf->addRow(QStringLiteral("Maximum relative error"), threshold_);
    vf->addFull(sourceBias_);
    vf->addRow(QStringLiteral("Axis X"), biasX_);
    vf->addRow(QStringLiteral("Axis Y"), biasY_);
    vf->addRow(QStringLiteral("Axis Z"), biasZ_);
    vf->addRow(QStringLiteral("Cone half-angle"), biasAngle_);
    vf->addRow(QStringLiteral("Fraction into cone"), biasFraction_);
    varianceSection_->body()->addWidget(vh);

    temperatureSection_ = makeCard(QStringLiteral("Temperature"));
    temperatureSection_->body()->addWidget(mutedLabel(QStringLiteral("Temperature of the materials. Cross sections come from the library temperatures nearest to this value, or from both neighbors when interpolation is selected.")));
    auto* th = new QWidget;
    auto* tf = new FormGrid(th);
    temperature_ = makeSpin(0.0, 20000.0, 1, QStringLiteral("K"), 10.0);
    method_ = new QComboBox;
    method_->addItem(QStringLiteral("Nearest library temperature"), QStringLiteral("nearest"));
    method_->addItem(QStringLiteral("Interpolation between library temperatures"), QStringLiteral("interpolation"));
    method_->setToolTip(QStringLiteral("Interpolation selects the lower or upper library temperature at random with a probability that is linear in kT, as OpenMC does."));
    tolerance_ = makeSpin(0.0, 10000.0, 1, QStringLiteral("K"), 5.0);
    tolerance_->setToolTip(QStringLiteral("Largest difference between the requested temperature and the nearest library temperature that is accepted."));
    tf->addRow(QStringLiteral("Temperature"), temperature_);
    tf->addRow(QStringLiteral("Method"), method_);
    tf->addRow(QStringLiteral("Tolerance"), tolerance_);
    temperatureSection_->body()->addWidget(th);

    physicsSection_ = makeCard(QStringLiteral("Resonance scattering and secondary photons"));
    auto* ph = new QWidget;
    auto* pf = new FormGrid(ph);
    dbrc_ = new QCheckBox(QStringLiteral("Resonance elastic scattering (DBRC)"));
    dbrc_->setToolTip(QStringLiteral("Samples the target velocity with the 0 K elastic cross section so that resonance up-scattering is represented (Doppler broadening rejection correction)."));
    dbrcNuclides_ = new QLineEdit;
    dbrcNuclides_->setPlaceholderText(QStringLiteral("U238, Pu239 (empty: every heavy nuclide with 0 K data)"));
    dbrcMin_ = makeSpin(0.0, 1.0e9, 4, QStringLiteral("eV"), 0.01);
    dbrcMax_ = makeSpin(0.0, 1.0e9, 1, QStringLiteral("eV"), 100.0);
    photons_ = new QCheckBox(QStringLiteral("Neutron-induced photon production"));
    photons_->setToolTip(QStringLiteral("Neutron reactions emit photons that are transported and scored. Uses the photon yields in the library files."));
    pf->addFull(dbrc_);
    pf->addRow(QStringLiteral("Nuclides"), dbrcNuclides_);
    pf->addRow(QStringLiteral("Lower energy"), dbrcMin_);
    pf->addRow(QStringLiteral("Upper energy"), dbrcMax_);
    pf->addFull(photons_);
    physicsSection_->body()->addWidget(ph);
    relaxMinimumSizes(varianceSection_);
    relaxMinimumSizes(temperatureSection_);
    relaxMinimumSizes(physicsSection_);

    auto onCheck = [this](QCheckBox* box, const QString& text, void (*apply)(AdvancedSettings&, bool)) {
        connect(box, &QCheckBox::toggled, this, [=, this](bool v) { if (!refreshing_) change(text, [=](AdvancedSettings& a) { apply(a, v); }, -1); });
    };
    onCheck(survival_, QStringLiteral("Toggle survival biasing"), [](AdvancedSettings& a, bool v) { a.variance.survivalBiasing = v; });
    onCheck(ckptSurface_, QStringLiteral("Toggle surface checkpoint"), [](AdvancedSettings& a, bool v) { a.variance.checkpointSurface = v; });
    onCheck(ckptCollision_, QStringLiteral("Toggle collision checkpoint"), [](AdvancedSettings& a, bool v) { a.variance.checkpointCollision = v; });
    onCheck(windows_, QStringLiteral("Toggle weight windows"), [](AdvancedSettings& a, bool v) { a.variance.weightWindows = v; });
    onCheck(sourceBias_, QStringLiteral("Toggle source biasing"), [](AdvancedSettings& a, bool v) { a.variance.sourceBiasing = v; });
    onCheck(dbrc_, QStringLiteral("Toggle resonance scattering"), [](AdvancedSettings& a, bool v) { a.dbrc = v; });
    onCheck(photons_, QStringLiteral("Toggle photon production"), [](AdvancedSettings& a, bool v) { a.neutronPhotons = v; });
    bindSpin(cutoff_, QStringLiteral("Change weight cutoff"), 8201, [](AdvancedSettings& a, double v) { a.variance.weightCutoff = v; });
    bindSpin(survive_, QStringLiteral("Change survival weight"), 8202, [](AdvancedSettings& a, double v) { a.variance.weightSurvive = v; });
    bindSpin(meshX_, QStringLiteral("Change window mesh"), 8203, [](AdvancedSettings& a, int v) { a.variance.meshX = v; });
    bindSpin(meshY_, QStringLiteral("Change window mesh"), 8204, [](AdvancedSettings& a, int v) { a.variance.meshY = v; });
    bindSpin(meshZ_, QStringLiteral("Change window mesh"), 8205, [](AdvancedSettings& a, int v) { a.variance.meshZ = v; });
    bindSpin(groups_, QStringLiteral("Change window energy groups"), 8206, [](AdvancedSettings& a, int v) { a.variance.energyGroups = v; });
    bindSpin(upper_, QStringLiteral("Change window ratio"), 8207, [](AdvancedSettings& a, double v) { a.variance.upperRatio = v; });
    bindSpin(survivalRatio_, QStringLiteral("Change survival ratio"), 8208, [](AdvancedSettings& a, double v) { a.variance.survivalRatio = v; });
    bindSpin(maxSplit_, QStringLiteral("Change maximum split"), 8209, [](AdvancedSettings& a, int v) { a.variance.maxSplit = v; });
    bindSpin(interval_, QStringLiteral("Change update interval"), 8210, [](AdvancedSettings& a, int v) { a.variance.updateInterval = v; });
    bindSpin(realizations_, QStringLiteral("Change batches per estimate"), 8211, [](AdvancedSettings& a, int v) { a.variance.maxRealizations = v; });
    bindSpin(threshold_, QStringLiteral("Change window error limit"), 8212, [](AdvancedSettings& a, double v) { a.variance.errorThreshold = v; });
    bindSpin(biasX_, QStringLiteral("Change bias axis"), 8213, [](AdvancedSettings& a, double v) { a.variance.biasX = v; });
    bindSpin(biasY_, QStringLiteral("Change bias axis"), 8214, [](AdvancedSettings& a, double v) { a.variance.biasY = v; });
    bindSpin(biasZ_, QStringLiteral("Change bias axis"), 8215, [](AdvancedSettings& a, double v) { a.variance.biasZ = v; });
    bindSpin(biasAngle_, QStringLiteral("Change bias angle"), 8216, [](AdvancedSettings& a, double v) { a.variance.biasHalfAngle = v; });
    bindSpin(biasFraction_, QStringLiteral("Change bias fraction"), 8217, [](AdvancedSettings& a, double v) { a.variance.biasFraction = v; });
    bindSpin(temperature_, QStringLiteral("Change temperature"), 8218, [](AdvancedSettings& a, double v) { a.temperatureK = v; });
    bindSpin(tolerance_, QStringLiteral("Change temperature tolerance"), 8219, [](AdvancedSettings& a, double v) { a.temperatureTolerance = v; });
    bindSpin(dbrcMin_, QStringLiteral("Change resonance scattering range"), 8220, [](AdvancedSettings& a, double v) { a.dbrcMinEv = v; });
    bindSpin(dbrcMax_, QStringLiteral("Change resonance scattering range"), 8221, [](AdvancedSettings& a, double v) { a.dbrcMaxEv = v; });
    connect(method_, &QComboBox::currentIndexChanged, this, [this](int) {
        const bool interpolate = method_->currentData().toString() == QStringLiteral("interpolation");
        if (!refreshing_) change(QStringLiteral("Change temperature method"), [interpolate](AdvancedSettings& a) { a.temperatureMethod = interpolate ? TemperatureMethod::Interpolation : TemperatureMethod::Nearest; }, -1);
    });
    connect(dbrcNuclides_, &QLineEdit::editingFinished, this, [this]() {
        if (refreshing_) return;
        QStringList list;
        for (const QString& part : dbrcNuclides_->text().split(QRegularExpression(QStringLiteral("[,; ]+")), Qt::SkipEmptyParts)) list << part;
        change(QStringLiteral("Change resonance scattering nuclides"), [list](AdvancedSettings& a) { a.dbrcNuclides = list; }, -1);
    });
    connect(doc_, &Document::projectChanged, this, &AdvancedTransportSection::refresh);
    refresh();
}

void AdvancedTransportSection::change(const QString& text, const std::function<void(AdvancedSettings&)>& fn, int mergeKey) {
    doc_->edit(text, [fn](Project& p) { fn(p.settings.advanced); }, mergeKey);
}

void AdvancedTransportSection::refresh() {
    refreshing_ = true;
    const Project& p = doc_->project();
    const AdvancedSettings& a = p.settings.advanced;
    const VarianceReductionSettings& v = a.variance;
    const bool eigen = p.mode == SimMode::Eigenvalue;
    survival_->setChecked(v.survivalBiasing);
    cutoff_->setValue(v.weightCutoff);
    survive_->setValue(v.weightSurvive);
    windows_->setChecked(v.weightWindows);
    ckptSurface_->setChecked(v.checkpointSurface);
    ckptCollision_->setChecked(v.checkpointCollision);
    meshX_->setValue(v.meshX);
    meshY_->setValue(v.meshY);
    meshZ_->setValue(v.meshZ);
    groups_->setValue(v.energyGroups);
    upper_->setValue(v.upperRatio);
    survivalRatio_->setValue(v.survivalRatio);
    maxSplit_->setValue(v.maxSplit);
    interval_->setValue(v.updateInterval);
    realizations_->setValue(v.maxRealizations);
    threshold_->setValue(v.errorThreshold);
    sourceBias_->setChecked(v.sourceBiasing && !eigen);
    biasX_->setValue(v.biasX);
    biasY_->setValue(v.biasY);
    biasZ_->setValue(v.biasZ);
    biasAngle_->setValue(v.biasHalfAngle);
    biasFraction_->setValue(v.biasFraction);
    temperature_->setValue(a.temperatureK);
    method_->setCurrentIndex(a.temperatureMethod == TemperatureMethod::Interpolation ? 1 : 0);
    tolerance_->setValue(a.temperatureTolerance);
    dbrc_->setChecked(a.dbrc);
    dbrcNuclides_->setText(a.dbrcNuclides.join(QStringLiteral(", ")));
    dbrcMin_->setValue(a.dbrcMinEv);
    dbrcMax_->setValue(a.dbrcMaxEv);
    photons_->setChecked(a.neutronPhotons);
    for (QWidget* w : QList<QWidget*>{cutoff_, survive_})
        setReason(w, v.survivalBiasing, QStringLiteral("Switch on survival biasing to set the roulette parameters."));
    for (QWidget* w : QList<QWidget*>{meshX_, meshY_, meshZ_, groups_, upper_, survivalRatio_, maxSplit_, interval_, realizations_, threshold_})
        setReason(w, v.weightWindows, QStringLiteral("Switch on weight windows to set the mesh and the window rules."));
    setReason(sourceBias_, !eigen, QStringLiteral("Source biasing applies to fixed-source runs. Eigenvalue runs sample sources from fission."));
    for (QWidget* w : QList<QWidget*>{biasX_, biasY_, biasZ_, biasAngle_, biasFraction_})
        setReason(w, v.sourceBiasing && !eigen, eigen ? QStringLiteral("Source biasing applies to fixed-source runs.") : QStringLiteral("Switch on source biasing to set the cone."));
    for (QWidget* w : QList<QWidget*>{temperature_, method_, tolerance_, dbrc_, photons_}) setReason(w, true, QString());
    for (QWidget* w : QList<QWidget*>{dbrcNuclides_, dbrcMin_, dbrcMax_})
        setReason(w, a.dbrc, QStringLiteral("Switch on resonance elastic scattering to set the nuclides and the energy range."));
    QStringList parts;
    if (v.survivalBiasing) parts << QStringLiteral("survival biasing");
    if (v.weightWindows) parts << QStringLiteral("weight windows");
    if (v.sourceBiasing && !eigen) parts << QStringLiteral("source biasing");
    varianceSection_->setSummary(parts.isEmpty() ? QStringLiteral("Off") : parts.join(QStringLiteral(", ")));
    temperatureSection_->setSummary(QStringLiteral("%1 K · %2").arg(a.temperatureK, 0, 'f', 1).arg(a.temperatureMethod == TemperatureMethod::Interpolation ? QStringLiteral("interpolation") : QStringLiteral("nearest")));
    QStringList physics;
    if (a.dbrc) physics << QStringLiteral("DBRC");
    if (a.neutronPhotons) physics << QStringLiteral("photon production");
    physicsSection_->setSummary(physics.isEmpty() ? QStringLiteral("Off") : physics.join(QStringLiteral(", ")));
    refreshing_ = false;
}

}
