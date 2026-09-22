#include "app/ResultsPage.h"

#include <QHBoxLayout>
#include <QScrollArea>
#include <QVBoxLayout>

#include "app/Icons.h"
#include "app/LengthUnits.h"
#include "app/Outline.h"
#include "app/Theme.h"
#include "app/Widgets.h"
#include "transport/ResultsIO.h"

namespace keff {

namespace {

QFrame* summaryCard(const QString& title, const QString& value, const QString& sub, const QColor& accent) {
    auto* f = new QFrame;
    f->setProperty("card", true);
    auto* l = new QVBoxLayout(f);
    l->setContentsMargins(12, 8, 12, 10);
    l->setSpacing(4);
    auto* t = new QLabel(title);
    t->setObjectName(QStringLiteral("statCaption"));
    auto* v = new QLabel(value);
    v->setObjectName(QStringLiteral("statValue"));
    v->setStyleSheet(QStringLiteral("color: %1;").arg(accent.name()));
    auto* s = mutedLabel(sub);
    l->addWidget(t);
    l->addWidget(v);
    l->addWidget(s);
    return f;
}

QString count(long long n) {
    if (n >= 1000000) return QStringLiteral("%1 million").arg(n / 1.0e6, 0, 'f', 2);
    return QLocale().toString(qlonglong(n));
}

}

ResultsPage::ResultsPage(Document* doc, QWidget* parent) : QWidget(parent), doc_(doc) {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    stack_ = new QStackedWidget;
    outer->addWidget(stack_);

    auto* empty = new QWidget;
    auto* el = new QVBoxLayout(empty);
    el->setAlignment(Qt::AlignCenter);
    auto* title = headingLabel(QStringLiteral("No results available"));
    title->setAlignment(Qt::AlignCenter);
    auto* text = mutedLabel(QStringLiteral("Run a simulation from the Check and Run step, or open a saved results file."));
    text->setAlignment(Qt::AlignCenter);
    text->setMaximumWidth(460);
    auto* open = new QPushButton(QStringLiteral("Open Results File…"));
    open->setIcon(icons::icon(icons::Id::Open));
    open->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    el->addWidget(title);
    el->addWidget(text, 0, Qt::AlignHCenter);
    el->addSpacing(8);
    el->addWidget(open, 0, Qt::AlignHCenter);
    stack_->addWidget(empty);

    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* page = new QWidget;
    auto* pl = new QVBoxLayout(page);
    pl->setContentsMargins(28, 24, 28, 28);
    auto* column = new QWidget;
    auto* col = new QVBoxLayout(column);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(14);
    pl->addWidget(centeredColumn(column, 1200));
    pl->addStretch(1);
    scroll->setWidget(page);
    stack_->addWidget(scroll);

    summaryHost_ = new QWidget;
    summaryLayout_ = new QHBoxLayout(summaryHost_);
    summaryLayout_->setContentsMargins(0, 0, 0, 0);
    summaryLayout_->setSpacing(12);
    col->addWidget(summaryHost_);
    warnings_ = new QLabel;
    warnings_->setWordWrap(true);
    warnings_->setTextFormat(Qt::RichText);
    col->addWidget(warnings_);

    auto* bar = new QHBoxLayout;
    overviewButton_ = new QPushButton(QStringLiteral("Overview"));
    mapsButton_ = new QPushButton(QStringLiteral("Maps"));
    cutButton_ = new QPushButton(QStringLiteral("3D Cutaway"));
    for (QPushButton* b : {overviewButton_, mapsButton_, cutButton_}) {
        b->setCheckable(true);
        b->setAutoExclusive(true);
    }
    overviewButton_->setChecked(true);
    auto* save = new QPushButton(QStringLiteral("Save Results…"));
    save->setIcon(icons::icon(icons::Id::Save));
    auto* openAnother = new QPushButton(QStringLiteral("Open…"));
    bar->addWidget(overviewButton_);
    bar->addWidget(mapsButton_);
    bar->addWidget(cutButton_);
    bar->addStretch(1);
    bar->addWidget(openAnother);
    bar->addWidget(save);
    col->addLayout(bar);

    timeBar_ = new QWidget;
    auto* tl = new QHBoxLayout(timeBar_);
    tl->setContentsMargins(0, 0, 0, 0);
    tl->setSpacing(10);
    playButton_ = new QPushButton(QStringLiteral("Play"));
    playButton_->setToolTip(QStringLiteral("Step through the time steps sequentially."));
    timeSlider_ = new QSlider(Qt::Horizontal);
    timeSlider_->setRange(0, 0);
    timeLabel_ = new QLabel;
    timeLabel_->setMinimumWidth(190);
    timeLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    tl->addWidget(playButton_);
    tl->addWidget(timeSlider_, 1);
    tl->addWidget(timeLabel_);
    timeBar_->setVisible(false);
    col->addWidget(timeBar_);
    playTimer_ = new QTimer(this);
    playTimer_->setInterval(350);

    views_ = new QStackedWidget;
    auto* overview = new QWidget;
    auto* ol = new QVBoxLayout(overview);
    ol->setContentsMargins(0, 0, 0, 0);
    ol->setSpacing(12);
    auto* plots = new QHBoxLayout;
    plots->setSpacing(12);
    kPlot_ = new PlotWidget;
    kPlot_->setTitle(QStringLiteral("k-effective by batch"));
    kPlot_->setAxisLabels(QStringLiteral("Batch"), QStringLiteral("k-effective"));
    entropyPlot_ = new PlotWidget;
    entropyPlot_->setTitle(QStringLiteral("Fission source entropy"));
    entropyPlot_->setAxisLabels(QStringLiteral("Batch"), QStringLiteral("Shannon entropy (bits)"));
    timePlot_ = new PlotWidget;
    timePlot_->setTitle(QStringLiteral("Mesh total per time step"));
    kTimePlot_ = new KTimePlot;
    plots->addWidget(kTimePlot_, 2);
    plots->addWidget(kPlot_, 1);
    plots->addWidget(entropyPlot_, 1);
    plots->addWidget(timePlot_, 1);
    ol->addLayout(plots);
    estimateTable_ = new QLabel;
    estimateTable_->setTextFormat(Qt::RichText);
    estimateTable_->setWordWrap(true);
    ol->addWidget(estimateTable_);
    timeLog_ = new QCheckBox(QStringLiteral("Logarithmic time-plot axis"));
    timeLog_->setVisible(false);
    ol->addWidget(timeLog_);
    views_->addWidget(overview);

    auto* maps = new QWidget;
    auto* ml = new QVBoxLayout(maps);
    ml->setContentsMargins(0, 0, 0, 0);
    ml->setSpacing(10);
    auto* controls = new QWidget;
    auto* grid = new FormGrid(controls);
    tally_ = new QComboBox;
    plane_ = new QComboBox;
    plane_->addItems({QStringLiteral("XY plane (slice along Z)"), QStringLiteral("XZ plane (slice along Y)"), QStringLiteral("YZ plane (slice along X)")});
    position_ = new QSlider(Qt::Horizontal);
    positionLabel_ = new QLabel;
    positionLabel_->setMinimumWidth(110);
    positionLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    grid->addRow(QStringLiteral("Result"), tally_);
    particleHost_[0] = new QWidget;
    particleLayout_[0] = new QHBoxLayout(particleHost_[0]);
    particleLayout_[0]->setContentsMargins(0, 0, 0, 0);
    particleLayout_[0]->setSpacing(14);
    grid->addRow(QStringLiteral("Particles"), particleHost_[0]);
    group_[0] = new QComboBox;
    grid->addRow(QStringLiteral("Energy"), group_[0]);
    grid->addRow(QStringLiteral("View"), plane_);
    auto* posRow = new QWidget;
    auto* pr = new QHBoxLayout(posRow);
    pr->setContentsMargins(0, 0, 0, 0);
    pr->addWidget(position_, 1);
    pr->addWidget(positionLabel_);
    grid->addRow(QStringLiteral("Slice position"), posRow);
    log_ = new QCheckBox(QStringLiteral("Logarithmic color scale"));
    error_ = new QCheckBox(QStringLiteral("Display relative statistical uncertainty"));
    scale_ = new QCheckBox(QStringLiteral("Scale by source intensity (per second)"));
    grid->addFull(log_);
    grid->addFull(error_);
    grid->addFull(scale_);
    outlineBox_ = new QCheckBox(QStringLiteral("Show model outlines"));
    grid->addFull(outlineBox_);
    units_ = mutedLabel({});
    grid->addFull(units_);
    sliceReadout_ = mutedLabel(QStringLiteral("Select a cell to display its value."));
    sliceReadout_->setObjectName(QStringLiteral("sliceReadout"));
    grid->addFull(sliceReadout_);
    ml->addWidget(controls);
    slice_ = new SliceView;
    slice_->setMinimumHeight(380);
    ml->addWidget(slice_, 1);
    views_->addWidget(maps);

    auto* cut = new QWidget;
    auto* cl = new QHBoxLayout(cut);
    cl->setContentsMargins(0, 0, 0, 0);
    cl->setSpacing(14);
    auto* cutControls = new QWidget;
    cutControls->setFixedWidth(300);
    auto* cv = new QVBoxLayout(cutControls);
    cv->setContentsMargins(0, 0, 0, 0);
    cv->setSpacing(6);
    cutTally_ = new QComboBox;
    cutAxis_ = new QComboBox;
    cutAxis_->addItems({QStringLiteral("No cut"), QStringLiteral("Across X (face in the YZ plane)"), QStringLiteral("Across Y (face in the XZ plane)"),
                        QStringLiteral("Across Z (face in the XY plane)")});
    cutOffset_ = new QSlider(Qt::Horizontal);
    cutOffset_->setRange(0, 1000);
    cutOffset_->setValue(500);
    cutOffsetLabel_ = new QLabel;
    cutOffsetLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    cutOffsetLabel_->setMinimumWidth(96);
    cutView_ = new QComboBox;
    cutView_->addItems({QStringLiteral("Isometric"), QStringLiteral("Top (looking down Z)"), QStringLiteral("Front (looking along Y)"), QStringLiteral("Right (looking along X)")});
    cutAlign_ = new QPushButton(QStringLiteral("Align View to Cut"));
    cutFlip_ = new QCheckBox(QStringLiteral("Retain opposite side of the cut"));
    cutLog_ = new QCheckBox(QStringLiteral("Logarithmic color scale"));
    cutError_ = new QCheckBox(QStringLiteral("Display relative statistical uncertainty"));
    cutScale_ = new QCheckBox(QStringLiteral("Scale by source intensity"));
    cutUnits_ = mutedLabel({});
    cutUnits_->setWordWrap(true);
    auto addLabelled = [&](const QString& label, QWidget* w) {
        cv->addWidget(mutedLabel(label));
        cv->addWidget(w);
    };
    addLabelled(QStringLiteral("Result"), cutTally_);
    particleHost_[1] = new QWidget;
    particleLayout_[1] = new QHBoxLayout(particleHost_[1]);
    particleLayout_[1]->setContentsMargins(0, 0, 0, 0);
    particleLayout_[1]->setSpacing(14);
    cv->addWidget(mutedLabel(QStringLiteral("Particles")));
    cv->addWidget(particleHost_[1]);
    group_[1] = new QComboBox;
    addLabelled(QStringLiteral("Energy"), group_[1]);
    addLabelled(QStringLiteral("Cut"), cutAxis_);
    cv->addWidget(mutedLabel(QStringLiteral("Cut position")));
    auto* offRow = new QWidget;
    auto* orow = new QHBoxLayout(offRow);
    orow->setContentsMargins(0, 0, 0, 0);
    orow->addWidget(cutOffset_, 1);
    orow->addWidget(cutOffsetLabel_);
    cv->addWidget(offRow);
    cv->addWidget(cutFlip_);
    addLabelled(QStringLiteral("View"), cutView_);
    cv->addWidget(cutAlign_);
    cv->addSpacing(6);
    cv->addWidget(cutLog_);
    cv->addWidget(cutError_);
    cv->addWidget(cutScale_);
    cutOutlineBox_ = new QCheckBox(QStringLiteral("Show model outlines"));
    cv->addWidget(cutOutlineBox_);
    cv->addSpacing(6);
    cv->addWidget(cutUnits_);
    cutReadout_ = mutedLabel(QStringLiteral("Select a voxel to display its value."));
    cutReadout_->setObjectName(QStringLiteral("cutReadout"));
    cv->addWidget(cutReadout_);
    auto* cutHint = mutedLabel(QStringLiteral("Left-drag: rotate. Right-drag: pan. Wheel: zoom. Double-click: reset view. Voxels without a score are not displayed."));
    cutHint->setWordWrap(true);
    cv->addWidget(cutHint);
    cv->addStretch(1);
    cl->addWidget(cutControls, 0);
    cutaway_ = new CutawayView;
    cutaway_->setMinimumHeight(460);
    cl->addWidget(cutaway_, 1);
    views_->addWidget(cut);
    col->addWidget(views_);
    relaxMinimumSizes(page);

    connect(open, &QPushButton::clicked, this, &ResultsPage::openRequested);
    connect(openAnother, &QPushButton::clicked, this, &ResultsPage::openRequested);
    connect(save, &QPushButton::clicked, this, &ResultsPage::saveRequested);
    connect(overviewButton_, &QPushButton::clicked, this, [this] { views_->setCurrentIndex(0); updateTimeBar(); });
    connect(mapsButton_, &QPushButton::clicked, this, [this] { views_->setCurrentIndex(1); updateSlice(); updateTimeBar(); });
    connect(cutButton_, &QPushButton::clicked, this, [this] { views_->setCurrentIndex(2); updateCutaway(); updateTimeBar(); });
    connect(timeSlider_, &QSlider::valueChanged, this, [this](int i) { showTime(i); });
    connect(playButton_, &QPushButton::clicked, this, [this] {
        if (playTimer_->isActive()) {
            playTimer_->stop();
            playButton_->setText(QStringLiteral("Play"));
        } else {
            playTimer_->start();
            playButton_->setText(QStringLiteral("Pause"));
        }
    });
    connect(playTimer_, &QTimer::timeout, this, [this] { timeSlider_->setValue((timeIndex_ + 1) % std::max(1, timeCount_)); });
    connect(cutTally_, &QComboBox::currentTextChanged, this, [this](const QString& name) { if (!updating_) syncResultName(name, 1); });
    connect(group_[0], &QComboBox::currentIndexChanged, this, [this](int i) { groupChanged(0, i); });
    connect(group_[1], &QComboBox::currentIndexChanged, this, [this](int i) { groupChanged(1, i); });
    connect(cutAxis_, &QComboBox::currentIndexChanged, this, [this](int) {
        if (!updating_) updateCutaway();
    });
    connect(cutOffset_, &QSlider::valueChanged, this, [this](int) { if (!updating_) updateCutaway(); });
    connect(cutFlip_, &QCheckBox::toggled, this, [this](bool) { updateCutaway(); });
    connect(cutLog_, &QCheckBox::toggled, this, [this](bool) { updateCutaway(); });
    connect(cutError_, &QCheckBox::toggled, this, [this](bool) { updateCutaway(); });
    connect(cutScale_, &QCheckBox::toggled, this, [this](bool) { updateCutaway(); });
    connect(cutView_, &QComboBox::currentIndexChanged, this, [this](int i) {
        static const char* names[] = {"Isometric", "Top", "Front", "Right"};
        cutaway_->setStandardView(QString::fromLatin1(names[std::clamp(i, 0, 3)]));
    });
    connect(cutAlign_, &QPushButton::clicked, this, [this] { cutaway_->alignToCut(); });
    connect(tally_, &QComboBox::currentTextChanged, this, [this](const QString& name) { if (!updating_) syncResultName(name, 0); });
    connect(plane_, &QComboBox::currentIndexChanged, this, [this](int) {
        if (updating_) return;
        centerSlice_ = true;
        updateSlice();
    });
    connect(position_, &QSlider::valueChanged, this, [this](int) { if (!updating_) updateSlice(); });
    connect(log_, &QCheckBox::toggled, this, [this](bool) { updateSlice(); });
    connect(error_, &QCheckBox::toggled, this, [this](bool) { updateSlice(); });
    connect(scale_, &QCheckBox::toggled, this, [this](bool) { updateSlice(); });
    connect(doc_, &Document::resultsChanged, this, &ResultsPage::refresh);
    connect(timeLog_, &QCheckBox::toggled, this, [this](bool on) { timePlot_->setLogY(on); });
    connect(outlineBox_, &QCheckBox::toggled, this, [this](bool on) {
        cutOutlineBox_->setChecked(on);
        updateOutlines();
    });
    connect(cutOutlineBox_, &QCheckBox::toggled, this, [this](bool on) {
        outlineBox_->setChecked(on);
        updateOutlines();
    });
    connect(doc_, &Document::projectChanged, this, [this] {
        edgesDirty_ = true;
        const bool have = !doc_->project().bodies.empty();
        outlineBox_->setEnabled(have);
        cutOutlineBox_->setEnabled(have);
        const QString reason = have ? QStringLiteral("Overlay the body outlines of the current model. The outlines correspond to the results only if the model was not modified after the run.")
                                    : QStringLiteral("The project contains no bodies.");
        outlineBox_->setToolTip(reason);
        cutOutlineBox_->setToolTip(reason);
        updateOutlines();
    });
    connect(slice_, &SliceView::cellPicked, this, [this](int column, int row) {
        pinnedColumn_ = column;
        pinnedRow_ = row;
        refreshSliceReadout();
    });
    connect(cutaway_, &CutawayView::voxelPicked, this, [this](int ix, int iy, int iz) {
        cutPick_ = {true, ix, iy, iz};
        refreshCutReadout();
    });
    connect(cutaway_, &CutawayView::pickCleared, this, [this] {
        cutPick_ = {};
        refreshCutReadout();
    });
    outlineBox_->setEnabled(!doc_->project().bodies.empty());
    cutOutlineBox_->setEnabled(!doc_->project().bodies.empty());
    outlineBox_->setToolTip(QStringLiteral("Overlay the body outlines of the current model. The outlines correspond to the results only if the model was not modified after the run."));
    cutOutlineBox_->setToolTip(outlineBox_->toolTip());
    refresh();
}

void ResultsPage::refresh() {
    const auto r = doc_->results();
    if (!r) {
        stack_->setCurrentIndex(0);
        return;
    }
    stack_->setCurrentIndex(1);
    timeCount_ = 1;
    timeLo_ = timeHi_ = 0.0;
    for (const transport::TallyResult& t : r->tallies)
        if (t.nt > timeCount_) {
            timeCount_ = t.nt;
            timeLo_ = t.timeLo;
            timeHi_ = t.timeHi;
        }
    playTimer_->stop();
    playButton_->setText(QStringLiteral("Play"));
    timeIndex_ = 0;
    timeSlider_->blockSignals(true);
    timeSlider_->setRange(0, std::max(0, timeCount_ - 1));
    timeSlider_->setValue(0);
    timeSlider_->blockSignals(false);
    fillOverview(*r);
    updating_ = true;
    tally_->clear();
    cutTally_->clear();
    for (const QString& name : transport::tallyNames(*r)) {
        tally_->addItem(name);
        cutTally_->addItem(name);
    }
    selectedParticles_.clear();
    updating_ = false;
    rebuildSelectors();
    centerSlice_ = true;
    mapsButton_->setEnabled(!r->tallies.empty());
    cutButton_->setEnabled(!r->tallies.empty());
    const QString noTally = QStringLiteral("This run produced no mesh results. Define a result in Setup and run again.");
    mapsButton_->setToolTip(r->tallies.empty() ? noTally : QString());
    cutButton_->setToolTip(r->tallies.empty() ? noTally : QString());
    cutScale_->setVisible((r->mode == SimMode::SteadyState || r->mode == SimMode::Transient) && r->sourceIntensity > 0.0);
    scale_->setVisible((r->mode == SimMode::SteadyState || r->mode == SimMode::Transient) && r->sourceIntensity > 0.0);
    if (r->tallies.empty()) views_->setCurrentIndex(0);
    else if (r->mode == SimMode::SteadyState || r->mode == SimMode::Transient) {
        mapsButton_->setChecked(true);
        views_->setCurrentIndex(1);
    }
    updateSlice();
    updateCutaway();
    updateTimeBar();
}

namespace {
QString formatTime(double seconds);
}

void ResultsPage::fillOverview(const transport::SimulationResults& r) {
    while (QLayoutItem* item = summaryLayout_->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    const auto& pal = theme::palette();
    if (!r.kSteps.empty()) {
        double lo = r.kSteps.front().kCombined.mean, hi = lo;
        std::size_t iLo = 0, iHi = 0;
        for (std::size_t i = 0; i < r.kSteps.size(); ++i) {
            const double v = r.kSteps[i].kCombined.mean;
            if (v < lo) { lo = v; iLo = i; }
            if (v > hi) { hi = v; iHi = i; }
        }
        summaryLayout_->addWidget(summaryCard(QStringLiteral("k-effective range"), QStringLiteral("%1 to %2").arg(lo, 0, 'f', 4).arg(hi, 0, 'f', 4),
                                              QStringLiteral("minimum in step %1, maximum in step %2").arg(iLo + 1).arg(iHi + 1), pal.accent));
        summaryLayout_->addWidget(summaryCard(QStringLiteral("Reactivity range"), QStringLiteral("%1 pcm").arg((hi - lo) / (hi * lo) * 1e5, 0, 'f', 0),
                                              QStringLiteral("between extreme steps"), pal.text));
    }
    if (r.mode == SimMode::Eigenvalue && r.kSteps.empty()) {
        const double k = r.kCombined.mean;
        const bool critical = std::abs(k - 1.0) <= 2.0 * r.kCombined.stdev;
        const QColor c = critical ? pal.success : (k > 1.0 ? pal.warning : pal.accent);
        const QString verdict = critical ? QStringLiteral("Critical within uncertainty") : (k > 1.0 ? QStringLiteral("Supercritical") : QStringLiteral("Subcritical"));
        summaryLayout_->addWidget(summaryCard(QStringLiteral("k-effective"), QStringLiteral("%1 ± %2").arg(k, 0, 'f', 5).arg(r.kCombined.stdev, 0, 'f', 5), verdict, c));
        summaryLayout_->addWidget(summaryCard(QStringLiteral("Reactivity"), QStringLiteral("%1 pcm").arg((k - 1.0) / k * 1e5, 0, 'f', 0),
                                              QStringLiteral("(k − 1) / k"), pal.text));
    }
    summaryLayout_->addWidget(summaryCard(QStringLiteral("Particle histories"), count(r.totalHistories),
                                          QStringLiteral("%1 per batch × %2 batches").arg(QLocale().toString(qlonglong(r.particlesPerBatch))).arg(r.batches), pal.text));
    summaryLayout_->addWidget(summaryCard(QStringLiteral("Run time"), QStringLiteral("%1 s").arg(r.seconds, 0, 'f', 1),
                                          QStringLiteral("%1 thread(s) · %2 histories/s").arg(r.threads).arg(count(static_cast<long long>(r.totalHistories / std::max(r.seconds, 1e-9)))), pal.text));
    summaryLayout_->addWidget(summaryCard(QStringLiteral("Leakage"), QStringLiteral("%1 %").arg(100.0 * r.leakage.mean, 0, 'f', 2),
                                          QStringLiteral("fraction escaping the model"), pal.text));

    QStringList w;
    for (const QString& s : r.warnings) w << QStringLiteral("<span style='color:%1'>● %2</span>").arg(pal.warning.name(), s.toHtmlEscaped());
    if (r.lostParticles > 0) w << QStringLiteral("<span style='color:%1'>● %2 particle(s) were lost in the geometry. Check the model for gaps or overlaps.</span>").arg(pal.danger.name()).arg(r.lostParticles);
    warnings_->setText(w.join(QStringLiteral("<br>")));
    warnings_->setVisible(!w.isEmpty());

    const bool eigen = r.mode == SimMode::Eigenvalue;
    const bool quasiStatic = kTimePlot_->setSteps(r.kSteps);
    kTimePlot_->setVisible(quasiStatic);
    kPlot_->setVisible(eigen);
    entropyPlot_->setVisible(eigen);
    estimateTable_->setVisible(eigen);
    const bool resolved = timeCount_ > 1;
    timePlot_->setVisible(resolved);
    timeLog_->setVisible(resolved);
    if (resolved) {
        const double span = timeHi_ - timeLo_;
        const double unit = span < 1e-6 ? 1e9 : span < 1e-3 ? 1e6 : span < 1.0 ? 1e3 : 1.0;
        const QString unitName = span < 1e-6 ? QStringLiteral("ns") : span < 1e-3 ? QStringLiteral("µs") : span < 1.0 ? QStringLiteral("ms") : QStringLiteral("s");
        timePlot_->setAxisLabels(QStringLiteral("Time (%1)").arg(unitName), QStringLiteral("Integral over the mesh"));
        QVector<PlotSeries> all;
        const QColor palette[4] = {pal.accent, QColor(0x5b, 0xb9, 0x74), QColor(0xff, 0xb7, 0x1b), QColor(0xe5, 0x53, 0x4b)};
        int colorIndex = 0;
        for (const transport::TallyResult& t : r.tallies) {
            if (t.nt <= 1) continue;
            PlotSeries s;
            const int sameName = static_cast<int>(transport::tallyParticles(r, t.def.name).size());
            s.name = sameName > 1 ? QStringLiteral("%1 (%2)").arg(t.def.name, t.particle.toLower()) : t.def.name;
            s.color = palette[colorIndex++ % 4];
            const std::size_t voxels = static_cast<std::size_t>(t.nx) * static_cast<std::size_t>(t.ny) * static_cast<std::size_t>(t.nz);
            const std::size_t layer = voxels * static_cast<std::size_t>(t.slotCount());
            const std::size_t slot = static_cast<std::size_t>(t.ne > 1 ? t.ne : 0) * voxels;
            const double voxel = (t.hi.x - t.lo.x) / t.nx * (t.hi.y - t.lo.y) / t.ny * (t.hi.z - t.lo.z) / t.nz;
            const double step = (t.timeHi - t.timeLo) / t.nt;
            for (int k = 0; k < t.nt; ++k) {
                double sum = 0.0;
                for (std::size_t i = 0; i < voxels; ++i) sum += t.mean[static_cast<std::size_t>(k) * layer + slot + i] * voxel;
                s.points.append(QPointF((t.timeLo + (k + 0.5) * step) * unit, sum));
            }
            all.append(s);
        }
        timePlot_->setSeries(all);
        summaryLayout_->addWidget(summaryCard(QStringLiteral("Time range"), QStringLiteral("%1 to %2").arg(formatTime(timeLo_), formatTime(timeHi_)),
                                              QStringLiteral("%1 time steps of %2").arg(timeCount_).arg(formatTime(span / timeCount_).replace(QLatin1Char(' '), QChar(0x00A0))), pal.text));
    }
    if (!r.kSteps.empty()) {
        kPlot_->setVisible(false);
        entropyPlot_->setVisible(false);
        QString rows;
        for (std::size_t i = 0; i < r.kSteps.size(); ++i) {
            const transport::StepEstimate& e = r.kSteps[i];
            rows += QStringLiteral("<tr><td>%1</td><td>%2</td><td align='right'>%3</td><td align='right'>± %4</td><td align='right'>%5 pcm</td></tr>")
                        .arg(i + 1).arg(formatTime(e.time)).arg(e.kCombined.mean, 0, 'f', 5).arg(e.kCombined.stdev, 0, 'f', 5)
                        .arg((e.kCombined.mean - 1.0) / e.kCombined.mean * 1e5, 0, 'f', 0);
        }
        estimateTable_->setVisible(true);
        estimateTable_->setText(QStringLiteral("<table cellspacing='8'><tr><td><b>Step</b></td><td><b>Time (midpoint)</b></td><td align='right'><b>k-effective</b></td><td align='right'><b>Uncertainty</b></td><td align='right'><b>Reactivity</b></td></tr>%1</table>"
                                               "<span style='color:#a3a3a3'>Each step is an independent eigenvalue calculation on the geometry at the step midpoint, with identical random seeds and the full set of batches. The uncertainty is the combined estimate of that step.</span>").arg(rows));
        return;
    }
    if (!eigen) return;
    PlotSeries each, running;
    each.name = QStringLiteral("each batch");
    each.color = QColor(0xa3, 0xa3, 0xa3);
    each.dashed = true;
    running.name = QStringLiteral("running average");
    running.color = pal.accent;
    PlotSeries entropy;
    entropy.name = QStringLiteral("entropy");
    entropy.color = QColor(0x5b, 0xb9, 0x74);
    for (std::size_t i = 0; i < r.history.size(); ++i) {
        const transport::BatchRecord& b = r.history[i];
        each.points.append(QPointF(double(i + 1), b.kCollision));
        entropy.points.append(QPointF(double(i + 1), b.entropy));
        if (b.active) {
            running.points.append(QPointF(double(i + 1), b.kRunning));
            running.sigma.append(b.kRunningStdev);
        }
    }
    kPlot_->setSeries({each, running});
    kPlot_->setReferenceLine(1.0, QStringLiteral("critical"));
    kPlot_->setShadedUntil(r.inactive);
    entropyPlot_->setSeries({entropy});
    entropyPlot_->setShadedUntil(r.inactive);
    estimateTable_->setText(QStringLiteral(
        "<table cellspacing='8'><tr><td><b>Estimator</b></td><td align='right'><b>k-effective</b></td><td align='right'><b>Uncertainty</b></td></tr>"
        "<tr><td>Collision</td><td align='right'>%1</td><td align='right'>± %2</td></tr>"
        "<tr><td>Absorption</td><td align='right'>%3</td><td align='right'>± %4</td></tr>"
        "<tr><td>Track length</td><td align='right'>%5</td><td align='right'>± %6</td></tr>"
        "<tr><td><b>Combined</b></td><td align='right'><b>%7</b></td><td align='right'><b>± %8</b></td></tr></table>"
        "<span style='color:#a3a3a3'>Shaded batches are inactive: they converge the fission source and are excluded from the estimates. "
        "The combined value is a covariance-weighted combination of the three estimators.</span>")
                                .arg(r.kCollision.mean, 0, 'f', 5).arg(r.kCollision.stdev, 0, 'f', 5)
                                .arg(r.kAbsorption.mean, 0, 'f', 5).arg(r.kAbsorption.stdev, 0, 'f', 5)
                                .arg(r.kTracklength.mean, 0, 'f', 5).arg(r.kTracklength.stdev, 0, 'f', 5)
                                .arg(r.kCombined.mean, 0, 'f', 5).arg(r.kCombined.stdev, 0, 'f', 5));
}

namespace {

QString formatTime(double seconds) {
    const double a = std::abs(seconds);
    if (a == 0.0) return QStringLiteral("0 s");
    if (a < 1e-6) return QStringLiteral("%1 ns").arg(seconds * 1e9, 0, 'g', 4);
    if (a < 1e-3) return QStringLiteral("%1 µs").arg(seconds * 1e6, 0, 'g', 4);
    if (a < 1.0) return QStringLiteral("%1 ms").arg(seconds * 1e3, 0, 'g', 4);
    return QStringLiteral("%1 s").arg(seconds, 0, 'g', 4);
}

}

void ResultsPage::showTime(int index) {
    timeIndex_ = std::clamp(index, 0, std::max(0, timeCount_ - 1));
    updateTimeBar();
    updateSlice();
    updateCutaway();
}

void ResultsPage::updateTimeBar() {
    const bool resolved = timeCount_ > 1;
    const bool onMapView = views_->currentIndex() != 0;
    timeBar_->setVisible(resolved && onMapView);
    if (!resolved) return;
    const double step = (timeHi_ - timeLo_) / timeCount_;
    const double a = timeLo_ + timeIndex_ * step;
    timeLabel_->setText(QStringLiteral("%1 to %2 · step %3 of %4").arg(formatTime(a), formatTime(a + step)).arg(timeIndex_ + 1).arg(timeCount_));
    if (timeSlider_->value() != timeIndex_) {
        timeSlider_->blockSignals(true);
        timeSlider_->setValue(timeIndex_);
        timeSlider_->blockSignals(false);
    }
}

void ResultsPage::syncResultName(const QString& name, int source) {
    updating_ = true;
    QComboBox* other = source == 0 ? cutTally_ : tally_;
    const int index = other->findText(name);
    if (index >= 0) other->setCurrentIndex(index);
    updating_ = false;
    selectedParticles_.clear();
    rebuildSelectors();
    centerSlice_ = true;
    updateSlice();
    updateCutaway();
}

void ResultsPage::rebuildSelectors() {
    const auto r = doc_->results();
    updating_ = true;
    for (int view = 0; view < 2; ++view) {
        for (QCheckBox* box : particleBoxes_[view]) delete box;
        particleBoxes_[view].clear();
        while (QLayoutItem* item = particleLayout_[view]->takeAt(0)) delete item;
        group_[view]->clear();
    }
    if (!r || tally_->currentText().isEmpty()) {
        updating_ = false;
        return;
    }
    const QString name = tally_->currentText();
    const QStringList available = transport::tallyParticles(*r, name);
    if (selectedParticles_.isEmpty()) selectedParticles_ = available;
    const std::vector<double> edges = transport::tallyEnergyEdges(*r, name);
    for (int view = 0; view < 2; ++view) {
        for (const QString& particle : available) {
            auto* box = new QCheckBox(particle);
            box->setChecked(selectedParticles_.contains(particle));
            if (available.size() == 1) {
                box->setEnabled(false);
                box->setToolTip(QStringLiteral("Only %1 results were recorded for this quantity. Select additional particle types in Setup to sum several.").arg(particle.toLower()));
            } else {
                box->setToolTip(QStringLiteral("The map displays the sum over all selected particle types."));
            }
            particleLayout_[view]->addWidget(box);
            particleBoxes_[view].append(box);
            connect(box, &QCheckBox::toggled, this, [this, view](bool) { particleToggled(view); });
        }
        particleLayout_[view]->addStretch(1);
        group_[view]->addItem(QStringLiteral("All energies"), -1);
        for (std::size_t g = 0; g + 1 < edges.size(); ++g)
            group_[view]->addItem(QStringLiteral("%1 to %2 eV").arg(edges[g], 0, 'g', 3).arg(edges[g + 1], 0, 'g', 3), static_cast<int>(g));
        const bool resolved = !edges.empty();
        group_[view]->setEnabled(resolved);
        group_[view]->setToolTip(resolved ? QStringLiteral("Select one energy group, or the sum over the entire range.")
                                          : QStringLiteral("This result was recorded as a single energy group. Increase the number of energy groups in Setup to resolve it."));
    }
    updating_ = false;
}

void ResultsPage::particleToggled(int view) {
    if (updating_) return;
    QStringList list;
    for (QCheckBox* box : particleBoxes_[view])
        if (box->isChecked()) list << box->text();
    if (list.isEmpty()) {
        updating_ = true;
        for (QCheckBox* box : particleBoxes_[view])
            if (box->text() == selectedParticles_.value(0)) box->setChecked(true);
        updating_ = false;
        return;
    }
    selectedParticles_ = list;
    updating_ = true;
    for (QCheckBox* box : particleBoxes_[1 - view]) box->setChecked(list.contains(box->text()));
    updating_ = false;
    updateSlice();
    updateCutaway();
}

void ResultsPage::groupChanged(int view, int index) {
    if (updating_) return;
    updating_ = true;
    group_[1 - view]->setCurrentIndex(index);
    updating_ = false;
    updateSlice();
    updateCutaway();
}

transport::FieldRequest ResultsPage::currentRequest() const {
    transport::FieldRequest request;
    request.name = tally_->currentText();
    request.particles = selectedParticles_;
    request.group = group_[0]->currentData().isValid() ? group_[0]->currentData().toInt() : -1;
    request.timeIndex = timeIndex_;
    return request;
}

void ResultsPage::updateSlice() {
    const auto r = doc_->results();
    if (!r || r->tallies.empty() || tally_->currentIndex() < 0) return;
    const transport::Field t = transport::extractField(*r, currentRequest());
    if (!t.ok) return;
    const int axis = 2 - plane_->currentIndex();
    const int n[3] = {t.nx, t.ny, t.nz};
    const int depth = n[axis];
    updating_ = true;
    position_->setRange(0, depth - 1);
    if (centerSlice_ || position_->value() >= depth) position_->setValue(depth / 2);
    centerSlice_ = false;
    updating_ = false;
    const int index = std::clamp(position_->value(), 0, depth - 1);
    const double lo[3] = {t.lo.x, t.lo.y, t.lo.z};
    const double hi[3] = {t.hi.x, t.hi.y, t.hi.z};
    const double centre = lo[axis] + (index + 0.5) * (hi[axis] - lo[axis]) / depth;
    positionLabel_->setText(QStringLiteral("%1 = %2 %3").arg(QChar('X' + axis)).arg(LengthUnits::instance().show(centre), 0, 'f', 2).arg(LengthUnits::instance().symbol()));
    const int a = axis == 0 ? 1 : 0;
    const int b = axis == 2 ? 1 : 2;
    const int columns = n[a], rows = n[b];
    double factor = scale_->isVisible() && scale_->isChecked() ? r->sourceIntensity : 1.0;
    if (factor != 1.0 && t.nt > 1) factor /= (t.timeHi - t.timeLo) / t.nt;
    QVector<double> values(columns * rows), sigma(columns * rows);
    for (int row = 0; row < rows; ++row)
        for (int c = 0; c < columns; ++c) {
            int idx[3];
            idx[axis] = index;
            idx[a] = c;
            idx[b] = row;
            const std::size_t bin = (static_cast<std::size_t>(idx[0]) * static_cast<std::size_t>(t.ny) + static_cast<std::size_t>(idx[1])) * static_cast<std::size_t>(t.nz) +
                                    static_cast<std::size_t>(idx[2]);
            values[c + row * columns] = t.mean[bin] * factor;
            sigma[c + row * columns] = t.stdev[bin] * factor;
        }
    const char names[3] = {'X', 'Y', 'Z'};
    slice_->setData(values, sigma, columns, rows, lo[a], hi[a], lo[b], hi[b], QString(QChar(names[a])), QString(QChar(names[b])), log_->isChecked(), error_->isChecked());
    QString units = t.units;
    if (factor != 1.0) units.replace(QStringLiteral("source particle"), QStringLiteral("second"));
    units_->setText(error_->isChecked() ? QStringLiteral("Relative statistical uncertainty (1σ)") : units);
    sliceField_ = t;
    sliceFactor_ = factor;
    sliceAxis_ = axis;
    sliceIndex_ = index;
    updateOutlines();
    refreshSliceReadout();
}


void ResultsPage::updateCutaway() {
    const auto r = doc_->results();
    const bool haveData = r && !r->tallies.empty() && cutTally_->currentIndex() >= 0;
    const int axis = cutAxis_->currentIndex() - 1;
    cutOffset_->setEnabled(axis >= 0);
    cutFlip_->setEnabled(axis >= 0);
    cutAlign_->setEnabled(axis >= 0);
    const QString needCut = QStringLiteral("Select a cut direction first. Without a cut, the entire volume is displayed from the outside.");
    cutOffset_->setToolTip(axis >= 0 ? QString() : needCut);
    cutFlip_->setToolTip(axis >= 0 ? QString() : needCut);
    cutAlign_->setToolTip(axis >= 0 ? QStringLiteral("Orient the camera normal to the cut face.") : needCut);
    if (!haveData) {
        cutaway_->clearVolume();
        return;
    }
    const transport::Field t = transport::extractField(*r, currentRequest());
    if (!t.ok) {
        cutaway_->clearVolume();
        return;
    }
    double factor = cutScale_->isVisible() && cutScale_->isChecked() ? r->sourceIntensity : 1.0;
    if (factor != 1.0 && t.nt > 1) factor /= (t.timeHi - t.timeLo) / t.nt;
    const bool logScale = cutLog_->isChecked() && !cutError_->isChecked();
    QVector<float> volume(t.nx * t.ny * t.nz, 0.0f);
    double lo = 1e300, hi = -1e300;
    for (int ix = 0; ix < t.nx; ++ix)
        for (int iy = 0; iy < t.ny; ++iy)
            for (int iz = 0; iz < t.nz; ++iz) {
                const std::size_t bin = (static_cast<std::size_t>(ix) * static_cast<std::size_t>(t.ny) + static_cast<std::size_t>(iy)) * static_cast<std::size_t>(t.nz) + static_cast<std::size_t>(iz);
                const double mean = t.mean[bin] * factor;
                double v = cutError_->isChecked() ? (t.mean[bin] > 0.0 ? t.stdev[bin] / t.mean[bin] : 0.0) : mean;
                if (!(v > 0.0)) v = 0.0;
                volume[(iz * t.ny + iy) * t.nx + ix] = static_cast<float>(v);
                if (v > 0.0) {
                    lo = std::min(lo, v);
                    hi = std::max(hi, v);
                }
            }
    if (lo > hi) {
        lo = 0.0;
        hi = 1.0;
    }
    if (!logScale && !cutError_->isChecked()) lo = 0.0;
    if (hi - lo < 1e-300) hi = lo + 1.0;
    if (logScale && lo <= 0.0) lo = hi * 1e-6;
    cutaway_->setVolume(volume, t.nx, t.ny, t.nz, t.lo, t.hi, lo, hi, logScale, t.units);
    QString units = t.units;
    if (factor != 1.0) units.replace(QStringLiteral("source particle"), QStringLiteral("second"));
    cutUnits_->setText(cutError_->isChecked() ? QStringLiteral("Relative statistical uncertainty (1σ)") : units);
    if (axis >= 0) {
        const double a[3] = {t.lo.x, t.lo.y, t.lo.z};
        const double b[3] = {t.hi.x, t.hi.y, t.hi.z};
        const double position = a[axis] + (b[axis] - a[axis]) * cutOffset_->value() / 1000.0;
        cutOffsetLabel_->setText(QStringLiteral("%1 = %2 %3").arg(QChar('X' + axis)).arg(LengthUnits::instance().show(position), 0, 'f', 2).arg(LengthUnits::instance().symbol()));
        cutaway_->setCut(axis, position, (axis == 1) != cutFlip_->isChecked());
    } else {
        cutOffsetLabel_->setText(QString());
        cutaway_->setCut(-1, 0.0, false);
    }
    cutField_ = t;
    cutFactor_ = factor;
    updateOutlines();
    refreshCutReadout();
}

double ResultsPage::timeOfIndex(const transport::Field& field) const {
    if (field.nt <= 1) return 0.0;
    return field.timeLo + (timeIndex_ + 0.5) * (field.timeHi - field.timeLo) / field.nt;
}

void ResultsPage::updateOutlines() {
    const Project& project = doc_->project();
    const bool on = outlineBox_->isChecked() && outlineBox_->isEnabled();
    slice_->setOutlineVisible(on);
    cutaway_->setOutlinesVisible(on);
    if (!on) return;
    if (sliceField_.ok) {
        const double lo[3] = {sliceField_.lo.x, sliceField_.lo.y, sliceField_.lo.z};
        const double hi[3] = {sliceField_.hi.x, sliceField_.hi.y, sliceField_.hi.z};
        const int n[3] = {sliceField_.nx, sliceField_.ny, sliceField_.nz};
        const int axis = sliceAxis_;
        const double centre = lo[axis] + (sliceIndex_ + 0.5) * (hi[axis] - lo[axis]) / n[axis];
        const int a = axis == 0 ? 1 : 0;
        const int b = axis == 2 ? 1 : 2;
        QVector<QLineF> lines;
        for (const outline::Segment& s : outline::planeSection(project, timeOfIndex(sliceField_), axis, centre))
            lines.append(QLineF(s.a[a], s.a[b], s.b[a], s.b[b]));
        slice_->setOutline(lines);
    }
    if (cutField_.ok) {
        const double time = timeOfIndex(cutField_);
        if (edgesDirty_ || time != cutEdgesTime_) {
            cutEdges_ = outline::featureEdges(project, time);
            cutEdgesTime_ = time;
            edgesDirty_ = false;
        }
        std::vector<outline::Segment> section;
        const int axis = cutAxis_->currentIndex() - 1;
        if (axis >= 0) {
            const double lo[3] = {cutField_.lo.x, cutField_.lo.y, cutField_.lo.z};
            const double hi[3] = {cutField_.hi.x, cutField_.hi.y, cutField_.hi.z};
            section = outline::planeSection(project, time, axis, lo[axis] + (hi[axis] - lo[axis]) * cutOffset_->value() / 1000.0);
        }
        cutaway_->setOutlines(cutEdges_, section);
    }
}

QString ResultsPage::readoutText(const transport::Field& field, int ix, int iy, int iz, double factor) const {
    const std::size_t bin = (static_cast<std::size_t>(ix) * static_cast<std::size_t>(field.ny) + static_cast<std::size_t>(iy)) * static_cast<std::size_t>(field.nz) + static_cast<std::size_t>(iz);
    const double mean = field.mean[bin] * factor;
    const double sigma = field.stdev[bin] * factor;
    const double relative = field.mean[bin] > 0.0 ? 100.0 * field.stdev[bin] / field.mean[bin] : 0.0;
    const double x = field.lo.x + (ix + 0.5) * (field.hi.x - field.lo.x) / field.nx;
    const double y = field.lo.y + (iy + 0.5) * (field.hi.y - field.lo.y) / field.ny;
    const double z = field.lo.z + (iz + 0.5) * (field.hi.z - field.lo.z) / field.nz;
    const LengthUnits& u = LengthUnits::instance();
    QString text = QStringLiteral("Voxel (%1, %2, %3) at x = %4, y = %5, z = %6 %7\n").arg(ix).arg(iy).arg(iz).arg(u.show(x), 0, 'g', 5).arg(u.show(y), 0, 'g', 5).arg(u.show(z), 0, 'g', 5).arg(u.symbol());
    text += QStringLiteral("%1 · %2\n").arg(selectedParticles_.join(QStringLiteral(" + ")), group_[0]->currentText());
    if (field.nt > 1) text += QStringLiteral("Time step %1 of %2\n").arg(timeIndex_ + 1).arg(field.nt);
    text += QStringLiteral("Mean %1 · σ %2 · relative error %3 %").arg(mean, 0, 'g', 5).arg(sigma, 0, 'g', 3).arg(relative, 0, 'f', 2);
    return text;
}

void ResultsPage::refreshSliceReadout() {
    const transport::Field& t = sliceField_;
    if (!t.ok || pinnedColumn_ < 0) return;
    const int axis = sliceAxis_;
    const int a = axis == 0 ? 1 : 0;
    const int b = axis == 2 ? 1 : 2;
    const int n[3] = {t.nx, t.ny, t.nz};
    if (pinnedColumn_ >= n[a] || pinnedRow_ >= n[b]) return;
    int idx[3];
    idx[axis] = sliceIndex_;
    idx[a] = pinnedColumn_;
    idx[b] = pinnedRow_;
    sliceReadout_->setText(readoutText(t, idx[0], idx[1], idx[2], sliceFactor_));
    slice_->setPinned(pinnedColumn_, pinnedRow_);
}

void ResultsPage::refreshCutReadout() {
    const transport::Field& t = cutField_;
    if (!cutPick_.valid || !t.ok || cutPick_.ix >= t.nx || cutPick_.iy >= t.ny || cutPick_.iz >= t.nz) {
        cutReadout_->setText(QStringLiteral("Select a voxel to display its value."));
        cutaway_->setPickedVoxel({});
        return;
    }
    cutReadout_->setText(readoutText(t, cutPick_.ix, cutPick_.iy, cutPick_.iz, cutFactor_));
    cutaway_->setPickedVoxel(cutPick_);
}

}
