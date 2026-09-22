#include "app/DocumentTab.h"

#include "app/LengthUnits.h"

#include <QHBoxLayout>
#include <QScrollArea>
#include <QSplitter>
#include <QTimer>
#include <QToolButton>

#include "app/Icons.h"
#include "model/Capabilities.h"

namespace keff {

DocumentTab::DocumentTab(Document* doc, QWidget* parent) : QWidget(parent), doc_(doc) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* stepBar = new QFrame;
    stepBar->setObjectName(QStringLiteral("stepBar"));
    stepBar->setFixedHeight(44);
    auto* sl = new QHBoxLayout(stepBar);
    sl->setContentsMargins(12, 0, 16, 0);
    sl->setSpacing(0);
    const QString names[4] = {QStringLiteral("1   Build"), QStringLiteral("2   Setup"), QStringLiteral("3   Check and Run"), QStringLiteral("4   Results")};
    const QString tips[4] = {QStringLiteral("Create the geometry and assign materials"), QStringLiteral("Define run settings and results to record"),
                             QStringLiteral("Verify the model, then run the simulation"), QStringLiteral("Inspect results")};
    for (int i = 0; i < 4; ++i) {
        stepButtons_[i] = new QPushButton(names[i]);
        stepButtons_[i]->setProperty("stepButton", true);
        stepButtons_[i]->setCheckable(true);
        stepButtons_[i]->setToolTip(tips[i]);
        stepButtons_[i]->setCursor(Qt::PointingHandCursor);
        stepButtons_[i]->setObjectName(QStringLiteral("step_") + QString::number(i));
        sl->addWidget(stepButtons_[i]);
        connect(stepButtons_[i], &QPushButton::clicked, this, [this, i] { showPage(static_cast<Page>(i)); });
    }
    sl->addStretch(1);
    modeBadge_ = new QLabel;
    modeBadge_->setObjectName(QStringLiteral("modePill"));
    sl->addWidget(modeBadge_);
    root->addWidget(stepBar);

    workspace_ = new QMainWindow;
    workspace_->setWindowFlags(Qt::Widget);
    workspace_->setDockOptions(QMainWindow::AnimatedDocks);
    root->addWidget(workspace_, 1);

    pages_ = new QStackedWidget;
    pages_->setObjectName(QStringLiteral("panel_center"));
    pages_->setMinimumWidth(420);
    workspace_->setCentralWidget(pages_);

    buildPage_ = new QWidget;
    auto* bl = new QVBoxLayout(buildPage_);
    bl->setContentsMargins(0, 0, 0, 0);
    bl->setSpacing(0);
    auto* viewBar = new QFrame;
    viewBar->setObjectName(QStringLiteral("viewBar"));
    viewBar->setFixedHeight(40);
    auto* vl = new QHBoxLayout(viewBar);
    vl->setContentsMargins(6, 0, 6, 0);
    vl->setSpacing(2);
    viewport_ = new Viewport3D(doc_);
    auto viewButton = [&](icons::Id id, const QString& tip, const std::function<void()>& fn) {
        auto* b = new QToolButton;
        b->setIcon(icons::icon(id));
        b->setIconSize(QSize(18, 18));
        b->setToolTip(tip);
        b->setFixedWidth(28);
        connect(b, &QToolButton::clicked, this, [fn] { fn(); });
        vl->addWidget(b);
    };
    viewButton(icons::Id::FitView, QStringLiteral("Fit everything in view (Home)"), [this] { viewport_->fitAll(); });
    viewButton(icons::Id::Isometric, QStringLiteral("Isometric view (0)"), [this] { viewport_->setStandardView(QStringLiteral("iso")); });
    viewButton(icons::Id::Front, QStringLiteral("Front view (1)"), [this] { viewport_->setStandardView(QStringLiteral("front")); });
    viewButton(icons::Id::Top, QStringLiteral("Top view (7)"), [this] { viewport_->setStandardView(QStringLiteral("top")); });
    viewButton(icons::Id::Right, QStringLiteral("Right view (3)"), [this] { viewport_->setStandardView(QStringLiteral("right")); });
    vl->addSpacing(8);
    auto* snapLabel = new QLabel(QStringLiteral("Snap"));
    snapLabel->setProperty("muted", true);
    vl->addWidget(snapLabel);
    auto* snap = new QComboBox;
    const double snaps[] = {0.1, 0.5, 1.0, 2.0, 5.0, 10.0};
    for (double s : snaps) snap->addItem(QStringLiteral("%1 cm").arg(s), s);
    snap->setCurrentIndex(2);
    snap->setMinimumWidth(78);
    snap->setMaximumWidth(92);
    snap->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    snap->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    snap->setMinimumContentsLength(3);
    snap->setToolTip(QStringLiteral("Grid spacing used when moving shapes. Hold Alt while dragging to move freely."));
    vl->addWidget(snap);
    installUnitControls(doc_, vl, snap);
    vl->addSpacing(12);
    hint_ = new QLabel;
    hint_->setProperty("muted", true);
    hint_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    hint_->setMinimumWidth(0);
    vl->addWidget(hint_, 1);
    auto* help = new QToolButton;
    help->setIcon(icons::icon(icons::Id::Help));
    help->setIconSize(QSize(18, 18));
    help->setToolTip(QStringLiteral("<b>3D view controls</b><br>Drag empty space: orbit<br>Drag a shape: move<br>Wheel or pinch: zoom<br>"
                                    "Shift + drag: pan (or middle mouse)<br>Ctrl + drag: box select<br>Shift/Ctrl + click: add to selection<br>"
                                    "Alt while moving: disable snapping<br>F: zoom to selection · Home: fit all"));
    vl->addWidget(help);
    bl->addWidget(viewBar);
    bl->addWidget(viewport_, 1);
    playback_ = new PlaybackBar(doc_);
    playback_->setObjectName(QStringLiteral("playBar"));
    playback_->setFixedHeight(48);
    bl->addWidget(playback_);
    pages_->addWidget(buildPage_);

    setup_ = new SetupPage(doc_);
    pages_->addWidget(setup_);
    runPage_ = new RunPage(doc_);
    pages_->addWidget(runPage_);
    results_ = new ResultsPage(doc_);
    pages_->addWidget(results_);

    library_ = new ShapeLibraryPanel;
    tree_ = new BodyTreePanel(doc_);
    properties_ = new PropertiesPanel(doc_);

    auto* left = new QFrame;
    left->setObjectName(QStringLiteral("panel_left"));
    auto* ll = new QVBoxLayout(left);
    ll->setContentsMargins(0, 0, 0, 0);
    ll->setSpacing(0);
    auto* splitter = new QSplitter(Qt::Vertical);
    splitter->setChildrenCollapsible(false);
    splitter->setHandleWidth(5);
    auto* top = new QFrame;
    top->setObjectName(QStringLiteral("panelBody"));
    auto* tl = new QVBoxLayout(top);
    tl->setContentsMargins(0, 0, 0, 0);
    tl->setSpacing(0);
    tl->addWidget(new PanelHeader(QStringLiteral("Shapes")));
    auto* libraryScroll = new QScrollArea;
    libraryScroll->setWidgetResizable(true);
    libraryScroll->setFrameShape(QFrame::NoFrame);
    libraryScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    libraryScroll->setWidget(library_);
    tl->addWidget(libraryScroll, 1);
    top->setMinimumHeight(190);
    auto* bottom = new QFrame;
    bottom->setObjectName(QStringLiteral("panelBody"));
    auto* bll = new QVBoxLayout(bottom);
    bll->setContentsMargins(0, 0, 0, 0);
    bll->setSpacing(0);
    bodiesHeader_ = new PanelHeader(QStringLiteral("Bodies"));
    bll->addWidget(bodiesHeader_);
    bll->addWidget(tree_, 1);
    bottom->setMinimumHeight(140);
    splitter->addWidget(top);
    splitter->addWidget(bottom);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);
    splitter->setSizes({430, 300});
    ll->addWidget(splitter);

    auto* right = new QFrame;
    right->setObjectName(QStringLiteral("panel_props"));
    auto* rl = new QVBoxLayout(right);
    rl->setContentsMargins(0, 0, 0, 0);
    rl->setSpacing(0);
    rl->addWidget(new PanelHeader(QStringLiteral("Properties")));
    rl->addWidget(properties_, 1);

    auto makeDock = [this](QWidget* w, Qt::DockWidgetArea area) {
        auto* dock = new QDockWidget(workspace_);
        dock->setWidget(w);
        dock->setFeatures(QDockWidget::NoDockWidgetFeatures);
        auto* empty = new QWidget;
        empty->setFixedHeight(0);
        dock->setTitleBarWidget(empty);
        workspace_->addDockWidget(area, dock);
        return dock;
    };
    leftDock_ = makeDock(left, Qt::LeftDockWidgetArea);
    propsDock_ = makeDock(right, Qt::RightDockWidgetArea);
    left->setMinimumWidth(280);
    right->setMinimumWidth(330);

    connect(library_, &ShapeLibraryPanel::addRequested, this, &DocumentTab::addFromPayload);
    connect(viewport_, &Viewport3D::contextMenuRequested, this, &DocumentTab::contextMenuRequested);
    connect(tree_, &BodyTreePanel::contextMenuRequested, this, &DocumentTab::contextMenuRequested);
    connect(tree_, &BodyTreePanel::countChanged, this, [this](int n) { bodiesHeader_->setBadge(n ? QString::number(n) : QString()); });
    connect(viewport_, &Viewport3D::hintChanged, hint_, &QLabel::setText);
    connect(snap, &QComboBox::currentIndexChanged, this, [this, snap](int) { viewport_->setSnapSize(snap->currentData().toDouble()); });
    connect(setup_, &SetupPage::changeTypeRequested, this, &DocumentTab::changeTypeRequested);
    connect(runPage_, &RunPage::resultsReady, this, [this] { showPage(Page::Results); });
    connect(results_, &ResultsPage::openRequested, this, &DocumentTab::openResultsRequested);
    connect(results_, &ResultsPage::saveRequested, this, &DocumentTab::saveResultsRequested);
    connect(runPage_, &RunPage::settingsRequested, this, &DocumentTab::settingsRequested);
    connect(runPage_, &RunPage::bodyActivated, this, [this](int id) {
        showPage(Page::Build);
        doc_->selectOnly(id);
        viewport_->fitSelection();
    });
    connect(doc_, &Document::projectChanged, this, &DocumentTab::refreshChrome);
    connect(doc_, &Document::modeChanged, this, &DocumentTab::refreshChrome);
    showPage(Page::Build);
    refreshChrome();
    viewport_->setSnapSize(1.0);
    applyDockSizes();
}

void DocumentTab::applyDockSizes() { workspace_->resizeDocks({leftDock_, propsDock_}, {300, 360}, Qt::Horizontal); }

void DocumentTab::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    LengthUnits::instance().setUnit(doc_->project().lengthUnit);
    if (sized_) return;
    sized_ = true;
    QTimer::singleShot(0, this, [this] { applyDockSizes(); });
}

void DocumentTab::addFromPayload(const QString& payload) {
    const Vec3 at = viewport_->viewCenterOnGround();
    if (payload.startsWith(QStringLiteral("primitive:"))) {
        bool ok = false;
        const PrimitiveKind kind = primitives::kindFromKey(payload.mid(10), &ok);
        if (ok) doc_->addPrimitive(kind, at);
    } else if (payload == QLatin1String("source:point")) {
        doc_->addSource(BodyKind::PointSource, {at.x, at.y, 5.0});
    } else if (payload == QLatin1String("source:beam")) {
        doc_->addSource(BodyKind::BeamSource, {at.x, at.y, 5.0});
    }
    viewport_->setFocus();
}

void DocumentTab::showPage(Page page) {
    page_ = page;
    pages_->setCurrentIndex(static_cast<int>(page));
    const bool build = page == Page::Build;
    leftDock_->setVisible(build);
    propsDock_->setVisible(build);
    for (int i = 0; i < 4; ++i) stepButtons_[i]->setChecked(i == static_cast<int>(page));
    emit pageChanged(page);
}

void DocumentTab::refreshChrome() {
    modeBadge_->setText(modeName(doc_->project().mode));
    playback_->setVisible(Capabilities::of(doc_->project()).playback);
}

}
