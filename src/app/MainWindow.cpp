#include "app/MainWindow.h"
#include "app/ImportDialog.h"

#include "app/CrashHandler.h"
#include "app/HelpDialog.h"
#include "app/TutorialChooser.h"

#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QUrl>
#include <QCloseEvent>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QOpenGLWidget>
#include <QPushButton>
#include <QRegularExpression>
#include <QTimer>
#include <QSettings>
#include <QScreen>
#include <QStatusBar>
#include <QTabBar>
#include <QTabWidget>
#include <QTextBrowser>
#include <QToolBar>
#include <QToolButton>

#include "app/ComputeInfo.h"
#include "app/Examples.h"
#include "app/Icons.h"
#include "app/NewProjectDialog.h"
#include "app/SettingsDialog.h"
#include "app/Theme.h"
#include "data/NuclearLibrary.h"
#include "transport/ResultsIO.h"
#include "model/Capabilities.h"

namespace keff {

namespace {

const QString kSimFilter = QStringLiteral("KEFF Simulation (*.kfs)");
const QString kPartFilter = QStringLiteral("KEFF Part (*.kfp)");
const QString kAsmFilter = QStringLiteral("KEFF Assembly (*.kfa)");

Project defaultProject(SimMode mode, const QString& title) {
    Project p;
    p.title = title;
    p.mode = mode;
    p.background = Material::air();
    TallyDef flux;
    p.tallies.append(flux);
    if (mode == SimMode::SteadyState) {
        p.settings.particlesPerBatch = 100000;
        p.settings.batches = 10;
        p.settings.inactiveBatches = 0;
    } else if (mode == SimMode::Eigenvalue) {
        TallyDef fission;
        fission.name = QStringLiteral("Fission rate");
        fission.score = QStringLiteral("fission");
        p.tallies.append(fission);
        p.settings.particlesPerBatch = 10000;
        p.settings.batches = 100;
        p.settings.inactiveBatches = 20;
    } else {
        p.settings.particlesPerBatch = 20000;
        p.settings.batches = 10;
        p.settings.inactiveBatches = 0;
        p.settings.endTime = 10.0;
        p.settings.timeSteps = 20;
    }
    return p;
}

}

void MainWindow::setStatus(const QString& text, int timeoutMs) {
    messageLabel_->setText(text);
    if (timeoutMs > 0) QTimer::singleShot(timeoutMs, this, [this] { updateSummary(); });
}

void MainWindow::updateSummary() {
    Document* d = currentDoc();
    if (!d) {
        messageLabel_->clear();
        return;
    }
    const std::size_t n = d->selection().size();
    messageLabel_->setText(QStringLiteral("%1  ·  %2 bod%3  ·  %4 selected")
                               .arg(modeName(d->project().mode))
                               .arg(d->project().bodies.size())
                               .arg(d->project().bodies.size() == 1 ? "y" : "ies")
                               .arg(n));
}

QAction* MainWindow::makeAction(const QString& text, const QKeySequence& shortcut, const QIcon& icon, const QString& tip) {
    auto* a = new QAction(icon, text, this);
    if (!shortcut.isEmpty()) a->setShortcut(shortcut);
    a->setToolTip(shortcut.isEmpty() ? tip : QStringLiteral("%1 (%2)").arg(tip, shortcut.toString(QKeySequence::NativeText)));
    a->setStatusTip(tip);
    a->setShortcutContext(Qt::WindowShortcut);
    addAction(a);
    return a;
}

MainWindow::MainWindow() {
    setWindowTitle(QStringLiteral("KEFF"));
    setWindowIcon(icons::appIcon());
    setAcceptDrops(true);
    resize(1440, 860);
    setMinimumSize(1000, 560);
    maximizeTimer_ = new QTimer(this);
    maximizeTimer_->setSingleShot(true);
    maximizeTimer_->setInterval(120);
    connect(maximizeTimer_, &QTimer::timeout, this, &MainWindow::fitMaximized);

    stack_ = new QStackedWidget;
    welcome_ = buildWelcome();
    auto* surfaceAnchor = new QOpenGLWidget(welcome_);
    surfaceAnchor->setFixedSize(1, 1);
    surfaceAnchor->move(0, 0);
    tabs_ = new QTabWidget;
    tabs_->setDocumentMode(true);
    tabs_->setTabsClosable(false);
    tabs_->setMovable(true);
    tabs_->tabBar()->setElideMode(Qt::ElideRight);
    auto* plus = new QToolButton;
    plus->setIcon(icons::icon(icons::Id::Add));
    plus->setToolTip(QStringLiteral("New project (Ctrl+N)"));
    plus->setFixedSize(30, 30);
    tabs_->setCornerWidget(plus, Qt::TopRightCorner);
    stack_->addWidget(welcome_);
    stack_->addWidget(tabs_);
    reactorPage_ = new ReactorPage;
    stack_->addWidget(reactorPage_);
    connect(reactorPage_, &ReactorPage::backRequested, this, [this] {
        reactorPage_->endTour();
        stack_->setCurrentWidget(tabs_->count() > 0 && returnWidget_ == tabs_ ? static_cast<QWidget*>(tabs_) : welcome_);
    });
    setCentralWidget(stack_);

    buildActions();
    buildMenus();
    buildToolbar();

    tutorialPanel_ = new TutorialPanel;
    tutorialDock_ = new QDockWidget(QStringLiteral("Tutorial"), this);
    tutorialDock_->setObjectName(QStringLiteral("tutorialDock"));
    tutorialDock_->setWidget(tutorialPanel_);
    tutorialDock_->setTitleBarWidget(new QWidget);
    tutorialDock_->setFeatures(QDockWidget::NoDockWidgetFeatures);
    tutorialDock_->setMinimumWidth(300);
    tutorialDock_->setMaximumWidth(360);
    addDockWidget(Qt::RightDockWidgetArea, tutorialDock_);
    tutorialDock_->hide();
    connect(tutorialPanel_, &TutorialPanel::closeRequested, tutorialDock_, &QDockWidget::hide);
    connect(tutorialPanel_, &TutorialPanel::showPageRequested, this, [this](const QString& page) {
        auto* tab = currentTab();
        if (!tab) return;
        const QStringList pages = {QStringLiteral("Build"), QStringLiteral("Setup"), QStringLiteral("Run"), QStringLiteral("Results")};
        const int i = pages.indexOf(page);
        if (i >= 0) tab->showPage(static_cast<Page>(i));
    });
    connect(tutorialPanel_, &TutorialPanel::openSolutionRequested, this, [this](const QString& path) {
        openTutorialProject(path, tutorialPanel_->tutorial().title + QStringLiteral(" (finished model)"));
    });

    messageLabel_ = new QLabel;
    libraryLabel_ = new QLabel;
    deviceLabel_ = new QLabel;
    progress_ = new QProgressBar;
    progress_->setMaximumWidth(200);
    progress_->setTextVisible(false);
    progress_->hide();
    statusBar()->addWidget(messageLabel_, 1);
    statusBar()->addPermanentWidget(progress_);
    statusBar()->addPermanentWidget(libraryLabel_);
    statusBar()->addPermanentWidget(deviceLabel_);
    const ComputeInfo info = ComputeInfo::detect();
    deviceLabel_->setText(QStringLiteral("  Compute: %1 · %2 threads  ").arg(info.deviceName).arg(info.threads));
    connect(&NuclearLibrary::instance(), &NuclearLibrary::changed, this, [this] { updateLibraryLabel(); updateActions(); });
    updateLibraryLabel();

    connect(plus, &QToolButton::clicked, this, &MainWindow::newProject);
    connect(tabs_, &QTabWidget::tabCloseRequested, this, &MainWindow::closeTab);
    connect(tabs_, &QTabWidget::currentChanged, this, [this](int) {
        for (QMetaObject::Connection& c : undoConn_) disconnect(c);
        if (Document* d = currentDoc()) {
            auto refresh = [this] { updateActions(); };
            undoConn_[0] = connect(d, &Document::selectionChanged, this, refresh);
            undoConn_[1] = connect(d, &Document::projectChanged, this, refresh);
            undoConn_[2] = connect(d->undoStack(), &QUndoStack::indexChanged, this, refresh);
        }
        updateActions();
        updateTitles();
        tutorialPanel_->setDocument(currentDoc());
    });
    refreshRecent();
    updateActions();
}

void MainWindow::buildActions() {
    using I = icons::Id;
    newAct_ = makeAction(QStringLiteral("&New Project…"), QKeySequence::New, icons::icon(I::New), QStringLiteral("Create a new project"));
    openAct_ = makeAction(QStringLiteral("&Open…"), QKeySequence::Open, icons::icon(I::Open), QStringLiteral("Open a project (.kfs)"));
    saveAct_ = makeAction(QStringLiteral("&Save"), QKeySequence::Save, icons::icon(I::Save), QStringLiteral("Save the project"));
    saveAsAct_ = makeAction(QStringLiteral("Save &As…"), QKeySequence(QStringLiteral("Ctrl+Shift+S")), QIcon(), QStringLiteral("Save the project under a new name"));
    importAct_ = makeAction(QStringLiteral("&Import Geometry, Part or Assembly…"), QKeySequence(QStringLiteral("Ctrl+I")), icons::icon(I::Import), QStringLiteral("Add STEP, IGES, BREP, STL, 3MF, OBJ or glTF/GLB geometry, or a saved part or assembly, to this project"));
    exportPartAct_ = makeAction(QStringLiteral("Save Selection as &Part (.kfp)…"), QKeySequence(), icons::icon(I::Export), QStringLiteral("Save the selected shape as a reusable part"));
    exportAsmAct_ = makeAction(QStringLiteral("Save Selection as &Assembly (.kfa)…"), QKeySequence(), icons::icon(I::Export), QStringLiteral("Save the selected shapes as a reusable assembly"));
    closeTabAct_ = makeAction(QStringLiteral("&Close Tab"), QKeySequence(QStringLiteral("Ctrl+W")), QIcon(), QStringLiteral("Close this project"));
    quitAct_ = makeAction(QStringLiteral("&Quit"), QKeySequence(QStringLiteral("Ctrl+Q")), QIcon(), QStringLiteral("Quit KEFF"));
    undoAct_ = makeAction(QStringLiteral("&Undo"), QKeySequence::Undo, icons::icon(I::Undo), QStringLiteral("Undo the last change"));
    redoAct_ = makeAction(QStringLiteral("&Redo"), QKeySequence(QStringLiteral("Ctrl+Y")), icons::icon(I::Redo), QStringLiteral("Redo the last undone change"));
    cutAct_ = makeAction(QStringLiteral("Cu&t"), QKeySequence::Cut, icons::icon(I::Cut), QStringLiteral("Cut the selection"));
    copyAct_ = makeAction(QStringLiteral("&Copy"), QKeySequence::Copy, icons::icon(I::Copy), QStringLiteral("Copy the selection"));
    pasteAct_ = makeAction(QStringLiteral("&Paste"), QKeySequence::Paste, icons::icon(I::Paste), QStringLiteral("Paste copied shapes"));
    duplicateAct_ = makeAction(QStringLiteral("&Duplicate"), QKeySequence(QStringLiteral("Ctrl+D")), icons::icon(I::Duplicate), QStringLiteral("Duplicate the selection"));
    deleteAct_ = makeAction(QStringLiteral("De&lete"), QKeySequence::Delete, icons::icon(I::Delete), QStringLiteral("Delete the selection"));
    selectAllAct_ = makeAction(QStringLiteral("Select &All"), QKeySequence::SelectAll, QIcon(), QStringLiteral("Select every body"));
    groupAct_ = makeAction(QStringLiteral("&Group"), QKeySequence(QStringLiteral("Ctrl+G")), icons::icon(I::Group), QStringLiteral("Merge the selected shapes into one body (holes cut the solids)"));
    ungroupAct_ = makeAction(QStringLiteral("&Ungroup"), QKeySequence(QStringLiteral("Ctrl+Shift+G")), icons::icon(I::Ungroup), QStringLiteral("Split a group back into its shapes"));
    alignAct_ = makeAction(QStringLiteral("&Align"), QKeySequence(QStringLiteral("Ctrl+L")), icons::icon(I::Align), QStringLiteral("Display alignment markers; select a marker to align the selected shapes"));
    alignAct_->setCheckable(true);
    mirrorAct_ = makeAction(QStringLiteral("&Mirror"), QKeySequence(), icons::icon(I::Mirror), QStringLiteral("Flip the selection along an axis"));
    mirrorX_ = makeAction(QStringLiteral("Flip along X"), QKeySequence(QStringLiteral("Ctrl+Alt+X")), QIcon(), QStringLiteral("Mirror across the YZ plane"));
    mirrorY_ = makeAction(QStringLiteral("Flip along Y"), QKeySequence(QStringLiteral("Ctrl+Alt+Y")), QIcon(), QStringLiteral("Mirror across the XZ plane"));
    mirrorZ_ = makeAction(QStringLiteral("Flip along Z"), QKeySequence(QStringLiteral("Ctrl+Alt+Z")), QIcon(), QStringLiteral("Mirror across the XY plane"));
    motionAct_ = makeAction(QStringLiteral("Add &Motion…"), QKeySequence(QStringLiteral("Ctrl+M")), icons::icon(I::Motion), QStringLiteral("Make the selected body move during the simulation"));
    checkAct_ = makeAction(QStringLiteral("Run &Check"), QKeySequence(QStringLiteral("F5")), icons::icon(I::Check), QStringLiteral("Check for overlaps, missing materials and other problems"));
    runAct_ = makeAction(QStringLiteral("&Run Simulation"), QKeySequence(QStringLiteral("F6")), icons::icon(I::Run), QStringLiteral("Verify the model, then run the simulation"));
    stopAct_ = makeAction(QStringLiteral("S&top Simulation"), QKeySequence(QStringLiteral("Shift+F6")), icons::icon(I::Stop), QStringLiteral("Stop the running simulation"));
    openResultsAct_ = makeAction(QStringLiteral("Open &Results…"), QKeySequence(), icons::icon(I::Results), QStringLiteral("Open a saved results file (.kfr)"));
    saveResultsAct_ = makeAction(QStringLiteral("Save Re&sults…"), QKeySequence(), icons::icon(I::Results), QStringLiteral("Save the results of the last run (.kfr)"));
    typeAct_ = makeAction(QStringLiteral("Change Simulation &Type…"), QKeySequence(), QIcon(), QStringLiteral("Change between Steady State, Eigenvalue and Transient"));
    settingsAct_ = makeAction(QStringLiteral("&Settings…"), QKeySequence(QStringLiteral("Ctrl+,")), icons::icon(I::Settings), QStringLiteral("Nuclear data library and compute device"));
    fitAct_ = makeAction(QStringLiteral("&Fit to View"), QKeySequence(QStringLiteral("Home")), icons::icon(I::FitView), QStringLiteral("Show everything"));
    isoAct_ = makeAction(QStringLiteral("&Isometric"), QKeySequence(QStringLiteral("0")), icons::icon(I::Isometric), QStringLiteral("Isometric view"));
    frontAct_ = makeAction(QStringLiteral("F&ront"), QKeySequence(QStringLiteral("1")), icons::icon(I::Front), QStringLiteral("Front view"));
    topAct_ = makeAction(QStringLiteral("&Top"), QKeySequence(QStringLiteral("7")), icons::icon(I::Top), QStringLiteral("Top view"));
    rightAct_ = makeAction(QStringLiteral("&Right"), QKeySequence(QStringLiteral("3")), icons::icon(I::Right), QStringLiteral("Right view"));
    for (QAction* a : {fitAct_, isoAct_, frontAct_, topAct_, rightAct_}) a->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    const QString pageNames[4] = {QStringLiteral("1  Build"), QStringLiteral("2  Setup"), QStringLiteral("3  Check and Run"), QStringLiteral("4  Results")};
    for (int i = 0; i < 4; ++i) {
        pageActs_[i] = makeAction(pageNames[i], QKeySequence(QStringLiteral("Ctrl+%1").arg(i + 1)), QIcon(), QStringLiteral("Go to this step"));
        connect(pageActs_[i], &QAction::triggered, this, [this, i] { if (auto* t = currentTab()) t->showPage(static_cast<Page>(i)); });
    }
    startedAct_ = makeAction(QStringLiteral("&Getting Started"), QKeySequence(QStringLiteral("F1")), QIcon(), QStringLiteral("Overview of the workflow"));
    shortcutsAct_ = makeAction(QStringLiteral("&Keyboard Shortcuts"), QKeySequence(QStringLiteral("Ctrl+/")), QIcon(), QStringLiteral("List of shortcuts"));
    aboutAct_ = makeAction(QStringLiteral("&About KEFF"), QKeySequence(), QIcon(), QStringLiteral("About this program"));

    connect(newAct_, &QAction::triggered, this, &MainWindow::newProject);
    connect(openAct_, &QAction::triggered, this, &MainWindow::openProject);
    connect(saveAct_, &QAction::triggered, this, [this] { if (auto* d = currentDoc()) saveDocument(d); });
    connect(saveAsAct_, &QAction::triggered, this, [this] { if (auto* d = currentDoc()) saveDocumentAs(d); });
    connect(importAct_, &QAction::triggered, this, &MainWindow::importParts);
    connect(exportPartAct_, &QAction::triggered, this, [this] { exportSelection(false); });
    connect(exportAsmAct_, &QAction::triggered, this, [this] { exportSelection(true); });
    connect(closeTabAct_, &QAction::triggered, this, [this] { if (tabs_->count()) closeTab(tabs_->currentIndex()); });
    connect(quitAct_, &QAction::triggered, this, &QWidget::close);
    connect(undoAct_, &QAction::triggered, this, [this] { if (auto* d = currentDoc()) d->undoStack()->undo(); });
    connect(redoAct_, &QAction::triggered, this, [this] { if (auto* d = currentDoc()) d->undoStack()->redo(); });
    connect(cutAct_, &QAction::triggered, this, [this] { if (auto* d = currentDoc()) d->cutSelection(); });
    connect(copyAct_, &QAction::triggered, this, [this] { if (auto* d = currentDoc()) d->copySelection(); });
    connect(pasteAct_, &QAction::triggered, this, [this] { if (auto* d = currentDoc()) d->paste(); });
    connect(duplicateAct_, &QAction::triggered, this, [this] { if (auto* d = currentDoc()) d->duplicateSelection(); });
    connect(deleteAct_, &QAction::triggered, this, [this] { if (auto* d = currentDoc()) d->deleteSelection(); });
    connect(selectAllAct_, &QAction::triggered, this, [this] { if (auto* d = currentDoc()) d->selectAll(); });
    connect(groupAct_, &QAction::triggered, this, [this] { if (auto* d = currentDoc()) d->groupSelection(); });
    connect(ungroupAct_, &QAction::triggered, this, [this] { if (auto* d = currentDoc()) d->ungroupSelection(); });
    connect(alignAct_, &QAction::toggled, this, [this](bool on) { if (auto* t = currentTab()) t->viewport()->setAlignMode(on); });
    connect(mirrorX_, &QAction::triggered, this, [this] { if (auto* d = currentDoc()) d->mirror(0); });
    connect(mirrorY_, &QAction::triggered, this, [this] { if (auto* d = currentDoc()) d->mirror(1); });
    connect(mirrorZ_, &QAction::triggered, this, [this] { if (auto* d = currentDoc()) d->mirror(2); });
    connect(motionAct_, &QAction::triggered, this, [this] { if (auto* t = currentTab()) t->addMotionToSelection(); });
    connect(checkAct_, &QAction::triggered, this, [this] {
        if (auto* t = currentTab()) {
            t->showPage(Page::Run);
            t->runPage()->runCheck();
        }
    });
    connect(runAct_, &QAction::triggered, this, [this] {
        if (auto* t = currentTab()) {
            t->showPage(Page::Run);
            t->runPage()->startRun();
        }
    });
    connect(stopAct_, &QAction::triggered, this, [this] { if (auto* t = currentTab()) t->runPage()->stopRun(); });
    connect(openResultsAct_, &QAction::triggered, this, &MainWindow::openResults);
    connect(saveResultsAct_, &QAction::triggered, this, &MainWindow::saveResults);
    connect(typeAct_, &QAction::triggered, this, &MainWindow::changeType);
    connect(settingsAct_, &QAction::triggered, this, &MainWindow::openSettings);
    openResultsAct_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+O")));
    saveResultsAct_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+R")));
    typeAct_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+T")));
    exportPartAct_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+P")));
    exportAsmAct_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+A")));
    connect(fitAct_, &QAction::triggered, this, [this] { if (auto* t = currentTab()) t->viewport()->fitAll(); });
    connect(isoAct_, &QAction::triggered, this, [this] { if (auto* t = currentTab()) t->viewport()->setStandardView(QStringLiteral("iso")); });
    connect(frontAct_, &QAction::triggered, this, [this] { if (auto* t = currentTab()) t->viewport()->setStandardView(QStringLiteral("front")); });
    connect(topAct_, &QAction::triggered, this, [this] { if (auto* t = currentTab()) t->viewport()->setStandardView(QStringLiteral("top")); });
    connect(rightAct_, &QAction::triggered, this, [this] { if (auto* t = currentTab()) t->viewport()->setStandardView(QStringLiteral("right")); });
    connect(startedAct_, &QAction::triggered, this, &MainWindow::showGettingStarted);
    connect(shortcutsAct_, &QAction::triggered, this, &MainWindow::showShortcuts);
    connect(aboutAct_, &QAction::triggered, this, &MainWindow::showAbout);
}

void MainWindow::buildMenus() {
    QMenu* file = menuBar()->addMenu(QStringLiteral("&File"));
    file->addAction(newAct_);
    file->addAction(openAct_);
    recentMenu_ = file->addMenu(QStringLiteral("Open &Recent"));
    QMenu* exampleMenu = file->addMenu(QStringLiteral("Open &Example"));
    for (const QString& name : examples::names())
        exampleMenu->addAction(name, this, [this, name] {
            auto* doc = new Document(examples::build(name));
            addDocument(doc);
        });
    file->addSeparator();
    file->addAction(saveAct_);
    file->addAction(saveAsAct_);
    file->addSeparator();
    file->addAction(importAct_);
    file->addAction(exportPartAct_);
    file->addAction(exportAsmAct_);
    file->addSeparator();
    file->addAction(closeTabAct_);
    file->addAction(quitAct_);

    QMenu* edit = menuBar()->addMenu(QStringLiteral("&Edit"));
    edit->addAction(undoAct_);
    edit->addAction(redoAct_);
    edit->addSeparator();
    edit->addAction(cutAct_);
    edit->addAction(copyAct_);
    edit->addAction(pasteAct_);
    edit->addAction(duplicateAct_);
    edit->addAction(deleteAct_);
    edit->addSeparator();
    edit->addAction(selectAllAct_);

    QMenu* model = menuBar()->addMenu(QStringLiteral("&Model"));
    model->addAction(groupAct_);
    model->addAction(ungroupAct_);
    model->addAction(alignAct_);
    auto* mirrorMenu = new QMenu(QStringLiteral("Mirror"), this);
    mirrorMenu->addAction(mirrorX_);
    mirrorMenu->addAction(mirrorY_);
    mirrorMenu->addAction(mirrorZ_);
    mirrorAct_->setMenu(mirrorMenu);
    model->addAction(mirrorAct_);
    model->addSeparator();
    model->addAction(motionAct_);

    QMenu* sim = menuBar()->addMenu(QStringLiteral("&Simulation"));
    sim->addAction(typeAct_);
    sim->addSeparator();
    sim->addAction(checkAct_);
    sim->addAction(runAct_);
    sim->addAction(stopAct_);
    sim->addSeparator();
    sim->addAction(openResultsAct_);
    sim->addAction(saveResultsAct_);

    QMenu* view = menuBar()->addMenu(QStringLiteral("&View"));
    for (QAction* a : {fitAct_, isoAct_, frontAct_, topAct_, rightAct_}) view->addAction(a);
    view->addSeparator();
    for (QAction* a : pageActs_) view->addAction(a);

    QMenu* tools = menuBar()->addMenu(QStringLiteral("&Tools"));
    tools->addAction(settingsAct_);

    QMenu* help = menuBar()->addMenu(QStringLiteral("&Help"));
    help->addAction(startedAct_);
    tutorialsAct_ = makeAction(QStringLiteral("&Tutorials…"), QKeySequence(), QIcon(), QStringLiteral("Guided tutorials for students, general audiences and researchers"));
    connect(tutorialsAct_, &QAction::triggered, this, &MainWindow::showTutorials);
    help->addAction(tutorialsAct_);
    auto* reactorAct = makeAction(QStringLiteral("&Interactive Reactor Model"), QKeySequence(), icons::icon(icons::Id::Atom), QStringLiteral("Cutaway reactor model with component information and control rod operation"));
    connect(reactorAct, &QAction::triggered, this, &MainWindow::showReactorModel);
    help->addAction(reactorAct);
    QAction* topicsAct = makeAction(QStringLiteral("In-App &Help…"), QKeySequence(QStringLiteral("F1")), QIcon(), QStringLiteral("Help for each simulation type, Setup section and the results viewer"));
    connect(topicsAct, &QAction::triggered, this, [this] {
        QString topic;
        if (auto* d = currentDoc()) topic = modeName(d->project().mode) + QStringLiteral(" mode");
        HelpDialog dialog(this, topic);
        dialog.exec();
    });
    help->addAction(topicsAct);
    help->addAction(shortcutsAct_);
    QAction* logsAct = makeAction(QStringLiteral("Open &Log Folder"), QKeySequence(), QIcon(), QStringLiteral("Open the folder with run logs and crash reports"));
    connect(logsAct, &QAction::triggered, this, [] {
        QDir().mkpath(crash::logDirectory());
        QDesktopServices::openUrl(QUrl::fromLocalFile(crash::logDirectory()));
    });
    help->addAction(logsAct);
    help->addSeparator();
    help->addAction(aboutAct_);
}

void MainWindow::buildToolbar() {
    auto* tb = addToolBar(QStringLiteral("Main"));
    tb->setMovable(false);
    tb->setIconSize(QSize(22, 22));
    tb->setToolButtonStyle(Qt::ToolButtonIconOnly);
    for (QAction* a : {newAct_, openAct_, saveAct_}) tb->addAction(a);
    tb->addSeparator();
    for (QAction* a : {undoAct_, redoAct_}) tb->addAction(a);
    tb->addSeparator();
    for (QAction* a : {cutAct_, copyAct_, pasteAct_, duplicateAct_, deleteAct_}) tb->addAction(a);
    tb->addSeparator();
    for (QAction* a : {groupAct_, ungroupAct_, alignAct_, mirrorAct_, motionAct_}) tb->addAction(a);
    if (auto* b = qobject_cast<QToolButton*>(tb->widgetForAction(mirrorAct_))) b->setPopupMode(QToolButton::InstantPopup);
    tb->addSeparator();
    tb->addAction(checkAct_);
    tb->addAction(runAct_);
    tb->addAction(stopAct_);
    for (QAction* a : {checkAct_, runAct_})
        if (auto* b = qobject_cast<QToolButton*>(tb->widgetForAction(a))) b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    auto* spacer = new QWidget;
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    tb->addWidget(spacer);
    tb->addAction(settingsAct_);
}

QWidget* MainWindow::buildWelcome() {
    auto* w = new QWidget;
    auto* outer = new QHBoxLayout(w);
    auto* col = new QVBoxLayout;
    col->setAlignment(Qt::AlignCenter);
    col->setSpacing(14);
    auto* logo = new QLabel;
    logo->setPixmap(icons::appIcon().pixmap(88, 88));
    logo->setAlignment(Qt::AlignCenter);
    auto* title = new QLabel(QStringLiteral("KEFF"));
    title->setStyleSheet(QStringLiteral("font-size: 26pt; font-weight: 600;"));
    title->setAlignment(Qt::AlignCenter);
    auto* sub = mutedLabel(QStringLiteral("Nuclear Monte Carlo transport simulation with a graphical model interface."));
    auto* credit = mutedLabel(QStringLiteral("Created by Solomon Lim"));
    credit->setAlignment(Qt::AlignHCenter);
    sub->setAlignment(Qt::AlignCenter);
    auto* buttons = new QHBoxLayout;
    buttons->setAlignment(Qt::AlignCenter);
    auto* nb = new QPushButton(QStringLiteral("New Project"));
    nb->setProperty("primary", true);
    nb->setIcon(icons::icon(icons::Id::New));
    nb->setMinimumSize(170, 40);
    auto* ob = new QPushButton(QStringLiteral("Open Project"));
    ob->setIcon(icons::icon(icons::Id::Open));
    ob->setMinimumSize(170, 40);
    auto* tb = new QPushButton(QStringLiteral("Tutorials"));
    tb->setIcon(icons::icon(icons::Id::Info));
    tb->setMinimumSize(170, 40);
    tb->setObjectName(QStringLiteral("welcomeTutorials"));
    tb->setToolTip(QStringLiteral("Step-by-step tutorials for building and running models"));
    auto* rb = new QPushButton(QStringLiteral("Interactive Model"));
    rb->setIcon(icons::icon(icons::Id::Atom));
    rb->setMinimumSize(170, 40);
    rb->setObjectName(QStringLiteral("welcomeReactor"));
    rb->setToolTip(QStringLiteral("Cutaway reactor model with component information and control rod operation"));
    buttons->addWidget(nb);
    buttons->addWidget(ob);
    buttons->addWidget(tb);
    buttons->addWidget(rb);
    recentHost_ = new QWidget;
    recentHost_->setMinimumWidth(420);
    new QVBoxLayout(recentHost_);
    col->addWidget(logo);
    col->addWidget(title);
    col->addWidget(sub);
    col->addWidget(credit);
    col->addSpacing(12);
    col->addLayout(buttons);
    col->addSpacing(10);
    col->addWidget(recentHost_, 0, Qt::AlignHCenter);
    outer->addLayout(col);
    connect(nb, &QPushButton::clicked, this, &MainWindow::newProject);
    connect(ob, &QPushButton::clicked, this, &MainWindow::openProject);
    connect(tb, &QPushButton::clicked, this, &MainWindow::showTutorials);
    connect(rb, &QPushButton::clicked, this, &MainWindow::showReactorModel);
    return w;
}

DocumentTab* MainWindow::currentTab() const { return qobject_cast<DocumentTab*>(tabs_->currentWidget()); }

Document* MainWindow::currentDoc() const {
    auto* t = currentTab();
    return t ? t->document() : nullptr;
}

void MainWindow::changeEvent(QEvent* e) {
    QMainWindow::changeEvent(e);
    if (e->type() != QEvent::WindowStateChange) return;
    if (!isMaximized()) {
        maximizeRetried_ = false;
        return;
    }
    if (maximizeTimer_) maximizeTimer_->start();
}

void MainWindow::resizeEvent(QResizeEvent* e) {
    QMainWindow::resizeEvent(e);
    if (isMaximized() && maximizeTimer_) maximizeTimer_->start();
}

void MainWindow::fitMaximized() {
    if (!isMaximized() || maximizeRetried_ || !screen()) return;
    const QRect available = screen()->availableGeometry();
    if (qAbs(width() - available.width()) <= 4) return;
    maximizeRetried_ = true;
    setWindowState(windowState() & ~Qt::WindowMaximized);
    QTimer::singleShot(0, this, [this] { setWindowState(windowState() | Qt::WindowMaximized); });
}

void MainWindow::showReactorModel() {
    returnWidget_ = stack_->currentWidget();
    stack_->setCurrentWidget(reactorPage_);
    reactorPage_->startTour();
}

void MainWindow::newProject() {
    NewProjectDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted) return;
    createProject(dialog.mode(), dialog.title());
}

void MainWindow::createProject(SimMode mode, const QString& title) {
    ++untitledCounter_;
    QString name = title;
    if (name == QLatin1String("Untitled") && untitledCounter_ > 1) name = QStringLiteral("Untitled %1").arg(untitledCounter_);
    addDocument(new Document(defaultProject(mode, name)));
}

void MainWindow::addDocument(Document* doc) {
    auto* tab = new DocumentTab(doc);
    doc->setParent(tab);
    connect(tab, &DocumentTab::contextMenuRequested, this, &MainWindow::showContextMenu);
    connect(tab, &DocumentTab::changeTypeRequested, this, &MainWindow::changeType);
    connect(tab, &DocumentTab::settingsRequested, this, &MainWindow::openSettings);
    connect(tab, &DocumentTab::pageChanged, this, [this](Page) { updateActions(); });
    connect(doc, &Document::modifiedChanged, this, &MainWindow::updateTitles);
    connect(doc, &Document::modeChanged, this, &MainWindow::updateActions);
    connect(tab->runPage(), &RunPage::progressChanged, this, [this](int p, const QString& s) {
        progress_->setVisible(p > 0 && p < 100);
        progress_->setValue(p);
        if (!s.isEmpty()) setStatus(s);
    });
    connect(tab->runPage(), &RunPage::checkFinished, this, [this](bool passed, int errors, int warnings) {
        progress_->hide();
        setStatus(passed ? QStringLiteral("Check finished: no errors, %1 warning(s).").arg(warnings)
                                        : QStringLiteral("Check finished: %1 error(s), %2 warning(s).").arg(errors).arg(warnings));
    });
    connect(tab->runPage(), &RunPage::checkingChanged, this, [this](bool) { updateActions(); });
    connect(tab->runPage(), &RunPage::runningChanged, this, [this](bool) { updateActions(); });
    connect(doc, &Document::resultsChanged, this, &MainWindow::updateActions);
    connect(tab, &DocumentTab::openResultsRequested, this, &MainWindow::openResults);
    connect(tab, &DocumentTab::saveResultsRequested, this, &MainWindow::saveResults);
    stack_->setCurrentWidget(tabs_);
    const int index = tabs_->addTab(tab, doc->displayName());
    auto* closeButton = new QToolButton;
    closeButton->setIcon(icons::icon(icons::Id::Close));
    closeButton->setIconSize(QSize(14, 14));
    closeButton->setAutoRaise(true);
    closeButton->setFixedSize(22, 22);
    closeButton->setToolTip(QStringLiteral("Close project (Ctrl+W)"));
    tabs_->tabBar()->setTabButton(index, QTabBar::RightSide, closeButton);
    connect(closeButton, &QToolButton::clicked, this, [this, tab] { closeTab(tabs_->indexOf(tab)); });
    tabs_->setCurrentIndex(index);
    updateTitles();
    updateActions();
    QTimer::singleShot(0, tab->viewport(), [tab] { tab->viewport()->fitAll(); });
}

void MainWindow::openProject() {
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Open"), QSettings().value(QStringLiteral("paths/last")).toString(),
                                                      QStringLiteral("KEFF files and 3D geometry (*.kfs *.kfp *.kfa *.kfr *.step *.stp *.iges *.igs *.brep *.brp *.stl *.3mf *.obj *.gltf *.glb);;KEFF Simulation (*.kfs);;KEFF Part (*.kfp);;KEFF Assembly (*.kfa);;KEFF Results (*.kfr);;") + geometry_import::fileFilter());
    if (!path.isEmpty()) openPath(path);
}

void MainWindow::openPath(const QString& path) {
    QSettings().setValue(QStringLiteral("paths/last"), QFileInfo(path).absolutePath());
    const QString suffix = QFileInfo(path).suffix().toLower();
    QString error;
    if (suffix == QLatin1String("kfs")) {
        for (int i = 0; i < tabs_->count(); ++i) {
            auto* t = qobject_cast<DocumentTab*>(tabs_->widget(i));
            if (t && QFileInfo(t->document()->filePath()) == QFileInfo(path)) {
                tabs_->setCurrentIndex(i);
                return;
            }
        }
        Document* doc = nullptr;
        if (!Document::load(path, &doc, &error)) {
            QMessageBox::warning(this, QStringLiteral("Open"), error);
            return;
        }
        addDocument(doc);
        addRecent(path);
    } else if (suffix == QLatin1String("kfp") || suffix == QLatin1String("kfa")) {
        if (!currentDoc()) {
            NewProjectDialog dialog(this);
            if (dialog.exec() != QDialog::Accepted) return;
            addDocument(new Document(defaultProject(dialog.mode(), dialog.title())));
        }
        if (!currentDoc()->importParts(path, &error)) QMessageBox::warning(this, QStringLiteral("Import"), error);
    } else if (geometry_import::isSupported(path)) {
        importGeometryFile(path);
    } else if (suffix == QLatin1String("kfr")) {
        loadResultsFile(path);
    } else {
        QMessageBox::information(this, QStringLiteral("Open"), QStringLiteral("The selected file type cannot be opened."));
    }
}

bool MainWindow::saveDocument(Document* doc) {
    if (doc->filePath().isEmpty()) return saveDocumentAs(doc);
    QString error;
    if (!doc->save(doc->filePath(), &error)) {
        QMessageBox::warning(this, QStringLiteral("Save"), error);
        return false;
    }
    setStatus(QStringLiteral("Saved %1").arg(doc->filePath()), 4000);
    return true;
}

bool MainWindow::saveDocumentAs(Document* doc) {
    const QString start = (doc->filePath().isEmpty() ? QSettings().value(QStringLiteral("paths/last")).toString() + QLatin1Char('/') + doc->project().title : doc->filePath());
    QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Save Project"), start, kSimFilter);
    if (path.isEmpty()) return false;
    if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".kfs");
    QString error;
    if (!doc->save(path, &error)) {
        QMessageBox::warning(this, QStringLiteral("Save"), error);
        return false;
    }
    doc->project().title = QFileInfo(path).completeBaseName();
    QSettings().setValue(QStringLiteral("paths/last"), QFileInfo(path).absolutePath());
    addRecent(path);
    updateTitles();
    setStatus(QStringLiteral("Saved %1").arg(path), 4000);
    return true;
}

bool MainWindow::maybeSave(Document* doc) {
    if (!doc->isModified()) return true;
    QMessageBox box(this);
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle(QStringLiteral("Unsaved changes"));
    box.setText(QStringLiteral("Save changes to “%1”?").arg(doc->displayName()));
    box.setInformativeText(QStringLiteral("Unsaved changes will be lost."));
    auto* save = box.addButton(QStringLiteral("Save"), QMessageBox::AcceptRole);
    auto* discard = box.addButton(QStringLiteral("Don't Save"), QMessageBox::DestructiveRole);
    box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(save);
    box.exec();
    if (box.clickedButton() == save) return saveDocument(doc);
    return box.clickedButton() == discard;
}

void MainWindow::closeTab(int index) {
    auto* tab = qobject_cast<DocumentTab*>(tabs_->widget(index));
    if (!tab || !maybeSave(tab->document())) return;
    tabs_->removeTab(index);
    delete tab;
    if (tabs_->count() == 0) stack_->setCurrentWidget(welcome_);
    updateActions();
    updateTitles();
}

void MainWindow::closeEvent(QCloseEvent* e) {
    for (int i = 0; i < tabs_->count(); ++i) {
        auto* tab = qobject_cast<DocumentTab*>(tabs_->widget(i));
        tabs_->setCurrentIndex(i);
        if (tab && !maybeSave(tab->document())) {
            e->ignore();
            return;
        }
    }
    e->accept();
}

void MainWindow::dragEnterEvent(QDragEnterEvent* e) {
    if (e->mimeData()->hasUrls()) e->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent* e) {
    for (const QUrl& url : e->mimeData()->urls())
        if (url.isLocalFile()) openPath(url.toLocalFile());
}

void MainWindow::updateTitles() {
    for (int i = 0; i < tabs_->count(); ++i) {
        auto* tab = qobject_cast<DocumentTab*>(tabs_->widget(i));
        if (!tab) continue;
        Document* d = tab->document();
        tabs_->setTabText(i, d->displayName() + (d->isModified() ? QStringLiteral(" *") : QString()));
        tabs_->setTabToolTip(i, d->filePath().isEmpty() ? QStringLiteral("Not saved yet") : d->filePath());
    }
    if (Document* d = currentDoc()) setWindowTitle(QStringLiteral("%1%2 — KEFF").arg(d->displayName(), d->isModified() ? QStringLiteral(" *") : QString()));
    else setWindowTitle(QStringLiteral("KEFF"));
}

void MainWindow::updateActions() {
    Document* d = currentDoc();
    auto* tab = currentTab();
    const bool has = d != nullptr;
    const bool build = has && tab->page() == Page::Build;
    const std::size_t n = has ? d->selection().size() : 0;
    const Capabilities caps = has ? Capabilities::of(d->project()) : Capabilities{};
    saveAct_->setEnabled(has);
    saveAsAct_->setEnabled(has);
    importAct_->setEnabled(has);
    closeTabAct_->setEnabled(has);
    exportPartAct_->setEnabled(has && n == 1);
    exportAsmAct_->setEnabled(has && n >= 2);
    undoAct_->setEnabled(has && d->undoStack()->canUndo());
    redoAct_->setEnabled(has && d->undoStack()->canRedo());
    undoAct_->setText(has && d->undoStack()->canUndo() ? QStringLiteral("&Undo %1").arg(d->undoStack()->undoText()) : QStringLiteral("&Undo"));
    redoAct_->setText(has && d->undoStack()->canRedo() ? QStringLiteral("&Redo %1").arg(d->undoStack()->redoText()) : QStringLiteral("&Redo"));
    cutAct_->setEnabled(build && n > 0);
    copyAct_->setEnabled(build && n > 0);
    pasteAct_->setEnabled(build && d->canPaste());
    duplicateAct_->setEnabled(build && n > 0);
    deleteAct_->setEnabled(build && n > 0);
    selectAllAct_->setEnabled(build);
    groupAct_->setEnabled(build && d->canGroup());
    groupAct_->setToolTip(build && d->canGroup() ? groupAct_->statusTip() : QStringLiteral("Select two or more shapes to group them"));
    ungroupAct_->setEnabled(build && d->canUngroup());
    ungroupAct_->setToolTip(build && d->canUngroup() ? ungroupAct_->statusTip() : QStringLiteral("Select a group to split it"));
    alignAct_->setEnabled(build && n >= 2);
    alignAct_->setToolTip(build && n >= 2 ? alignAct_->statusTip() : QStringLiteral("Select two or more shapes to align"));
    if (!(build && n >= 2) && alignAct_->isChecked()) alignAct_->setChecked(false);
    mirrorAct_->setEnabled(build && n > 0);
    mirrorAct_->setToolTip(build && n > 0 ? mirrorAct_->statusTip() : QStringLiteral("Select a shape to flip it"));
    const bool motionOk = build && n == 1 && caps.motion;
    motionAct_->setEnabled(motionOk);
    motionAct_->setToolTip(!has ? motionAct_->statusTip() : (!caps.motion ? motionUnavailableReason() : (n != 1 ? QStringLiteral("Select one body to add motion to") : motionAct_->statusTip())));
    const bool checking = has && tab->runPage()->isChecking();
    const bool running = has && tab->runPage()->isRunning();
    const QString unsupported = has ? SimulationRunner::unsupportedReason(d->project()) : QString();
    checkAct_->setEnabled(has && !checking && !running);
    runAct_->setEnabled(has && !checking && !running && unsupported.isEmpty());
    runAct_->setToolTip(!has ? runAct_->statusTip() : (unsupported.isEmpty() ? QStringLiteral("Verify the model, then run the simulation (F6)") : unsupported));
    stopAct_->setEnabled(running);
    openResultsAct_->setEnabled(has);
    saveResultsAct_->setEnabled(has && d->results() != nullptr);
    typeAct_->setEnabled(has);
    for (QAction* a : {fitAct_, isoAct_, frontAct_, topAct_, rightAct_}) a->setEnabled(build);
    for (QAction* a : pageActs_) a->setEnabled(has);
    if (!progress_->isVisible()) updateSummary();
    updateTitles();
}

void MainWindow::updateLibraryLabel() {
    const LibraryStatus& s = NuclearLibrary::instance().status();
    const auto& pal = theme::palette();
    if (s.loaded)
        libraryLabel_->setText(QStringLiteral("<span style='color:%1'>●</span> Nuclear data: %2 nuclides, %3 thermal tables  ").arg(pal.success.name()).arg(s.neutronNuclides).arg(s.thermalTables));
    else
        libraryLabel_->setText(QStringLiteral("<span style='color:%1'>●</span> No nuclear data library — open Settings  ").arg(pal.warning.name()));
    libraryLabel_->setTextFormat(Qt::RichText);
}

void MainWindow::refreshRecent() {
    recentMenu_->clear();
    const QStringList recent = QSettings().value(QStringLiteral("recent")).toStringList();
    QLayout* layout = recentHost_->layout();
    while (QLayoutItem* item = layout->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    if (!recent.isEmpty()) {
        auto* title = new QLabel(QStringLiteral("Recent Projects"));
        title->setProperty("subheading", true);
        layout->addWidget(title);
    }
    for (const QString& path : recent) {
        recentMenu_->addAction(QFileInfo(path).fileName(), this, [this, path] { openPath(path); });
        auto* b = new QPushButton(QStringLiteral("%1\n%2").arg(QFileInfo(path).completeBaseName(), QFileInfo(path).absolutePath()));
        b->setStyleSheet(QStringLiteral("text-align:left; padding:6px 10px;"));
        connect(b, &QPushButton::clicked, this, [this, path] { openPath(path); });
        layout->addWidget(b);
    }
    recentMenu_->setEnabled(!recent.isEmpty());
}

void MainWindow::addRecent(const QString& path) {
    QSettings s;
    QStringList recent = s.value(QStringLiteral("recent")).toStringList();
    recent.removeAll(path);
    recent.prepend(path);
    while (recent.size() > 6) recent.removeLast();
    s.setValue(QStringLiteral("recent"), recent);
    refreshRecent();
}

void MainWindow::exportSelection(bool assembly) {
    Document* d = currentDoc();
    if (!d || d->selection().empty()) return;
    const QString filter = assembly ? kAsmFilter : kPartFilter;
    QString name = d->project().find(*d->selection().begin()) ? d->project().find(*d->selection().begin())->name : QStringLiteral("part");
    name.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_\\-]+")), QStringLiteral("_"));
    QString path = QFileDialog::getSaveFileName(this, assembly ? QStringLiteral("Save Assembly") : QStringLiteral("Save Part"),
                                                QSettings().value(QStringLiteral("paths/last")).toString() + QLatin1Char('/') + name, filter);
    if (path.isEmpty()) return;
    const QString ext = assembly ? QStringLiteral(".kfa") : QStringLiteral(".kfp");
    if (QFileInfo(path).suffix().isEmpty()) path += ext;
    QString error;
    if (!d->saveParts(path, d->selection(), assembly, &error)) QMessageBox::warning(this, QStringLiteral("Save"), error);
    else setStatus(QStringLiteral("Saved %1").arg(path), 4000);
}

void MainWindow::loadResultsFile(const QString& path) {
    if (!currentDoc()) {
        QMessageBox::information(this, QStringLiteral("Open results"), QStringLiteral("Open or create a project first, then open the results file."));
        return;
    }
    auto results = std::make_shared<transport::SimulationResults>();
    QString error;
    if (!transport::loadResults(path, results.get(), &error)) {
        QMessageBox::warning(this, QStringLiteral("Open results"), error);
        return;
    }
    currentDoc()->setResults(results);
    currentTab()->showPage(Page::Results);
    setStatus(QStringLiteral("Opened %1").arg(path), 4000);
}

void MainWindow::openResults() {
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Open Results"), QSettings().value(QStringLiteral("paths/last")).toString(),
                                                      QStringLiteral("KEFF Results (*.kfr)"));
    if (!path.isEmpty()) loadResultsFile(path);
}

void MainWindow::saveResults() {
    Document* d = currentDoc();
    if (!d || !d->results()) return;
    const QString base = d->filePath().isEmpty() ? d->project().title : QFileInfo(d->filePath()).completeBaseName();
    QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Save Results"),
                                                QSettings().value(QStringLiteral("paths/last")).toString() + QLatin1Char('/') + base, QStringLiteral("KEFF Results (*.kfr)"));
    if (path.isEmpty()) return;
    if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".kfr");
    QString error;
    if (!transport::saveResults(path, *d->results(), &error)) QMessageBox::warning(this, QStringLiteral("Save"), error);
    else setStatus(QStringLiteral("Saved %1").arg(path), 4000);
}

void MainWindow::importParts() {
    if (!currentDoc()) return;
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Import Geometry, Part or Assembly"),
                                                      QSettings().value(QStringLiteral("paths/last")).toString(),
                                                      QStringLiteral("All importable files (*.step *.stp *.iges *.igs *.brep *.brp *.stl *.3mf *.obj *.gltf *.glb *.kfp *.kfa);;KEFF parts and assemblies (*.kfp *.kfa);;") + geometry_import::fileFilter());
    if (!path.isEmpty()) openPath(path);
}

void MainWindow::importGeometryFile(const QString& path) {
    geometry_import::Options options;
    if (!askImportOptions(this, path, &options)) return;
    if (!currentDoc()) {
        NewProjectDialog dialog(this);
        if (dialog.exec() != QDialog::Accepted) return;
        addDocument(new Document(defaultProject(dialog.mode(), dialog.title())));
    }
    Document* doc = currentDoc();
    QStringList warnings;
    QString error;
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    const bool ok = doc->importGeometry(path, options, &warnings, &error);
    QGuiApplication::restoreOverrideCursor();
    if (!ok) {
        QMessageBox::warning(this, QStringLiteral("Import"), error);
        return;
    }
    if (auto* tab = qobject_cast<DocumentTab*>(tabs_->currentWidget())) tab->viewport()->fitSelection();
    const int count = static_cast<int>(doc->selection().size());
    setStatus(QStringLiteral("Imported %1 bodies from %2. Assign a material to each.").arg(count).arg(QFileInfo(path).fileName()), 8000);
    if (!warnings.isEmpty()) QMessageBox::information(this, QStringLiteral("Import"), warnings.join(QStringLiteral("\n\n")));
}

void MainWindow::showContextMenu(const QPoint& pos) {
    Document* d = currentDoc();
    if (!d) return;
    QMenu menu(this);
    const std::size_t n = d->selection().size();
    menu.addAction(cutAct_);
    menu.addAction(copyAct_);
    menu.addAction(pasteAct_);
    menu.addAction(duplicateAct_);
    menu.addAction(deleteAct_);
    menu.addSeparator();
    menu.addAction(groupAct_);
    menu.addAction(ungroupAct_);
    menu.addAction(alignAct_);
    menu.addAction(mirrorAct_->menu()->menuAction());
    menu.addAction(motionAct_);
    menu.addSeparator();
    if (n == 1) menu.addAction(exportPartAct_);
    if (n >= 2) menu.addAction(exportAsmAct_);
    menu.exec(pos);
}

void MainWindow::changeType() {
    Document* d = currentDoc();
    if (!d) return;
    NewProjectDialog dialog(this, d->project().mode, true);
    if (dialog.exec() != QDialog::Accepted || dialog.mode() == d->project().mode) return;
    if (dialog.mode() == SimMode::SteadyState && (d->project().hasMotion() || d->project().hasTimedSource())) {
        if (QMessageBox::question(this, QStringLiteral("Change simulation type"),
                                  QStringLiteral("Steady State projects cannot contain moving parts or timed sources. These will be removed. Continue?")) != QMessageBox::Yes)
            return;
    }
    d->setMode(dialog.mode());
}

void MainWindow::openSettings() {
    SettingsDialog dialog(this);
    dialog.exec();
}

void MainWindow::showShortcuts() {
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Keyboard Shortcuts"));
    dialog.resize(520, 600);
    auto* l = new QVBoxLayout(&dialog);
    auto* view = new QTextBrowser;
    view->setHtml(QStringLiteral(
        "<style>td{padding:3px 14px 3px 0} h4{margin:12px 0 4px 0}</style>"
        "<h4>Project</h4><table>"
        "<tr><td><b>Ctrl+N</b></td><td>New project</td></tr><tr><td><b>Ctrl+O</b></td><td>Open</td></tr>"
        "<tr><td><b>Ctrl+S</b></td><td>Save</td></tr><tr><td><b>Ctrl+Shift+S</b></td><td>Save as</td></tr>"
        "<tr><td><b>Ctrl+I</b></td><td>Import part or assembly</td></tr><tr><td><b>Ctrl+W</b></td><td>Close tab</td></tr></table>"
        "<h4>Editing</h4><table>"
        "<tr><td><b>Ctrl+Z / Ctrl+Y</b></td><td>Undo / Redo</td></tr><tr><td><b>Ctrl+C / X / V</b></td><td>Copy / Cut / Paste</td></tr>"
        "<tr><td><b>Ctrl+D</b></td><td>Duplicate</td></tr><tr><td><b>Delete</b></td><td>Delete</td></tr>"
        "<tr><td><b>Ctrl+A</b></td><td>Select all</td></tr><tr><td><b>Ctrl+G</b></td><td>Group</td></tr>"
        "<tr><td><b>Ctrl+Shift+G</b></td><td>Ungroup</td></tr><tr><td><b>Ctrl+L</b></td><td>Align</td></tr>"
        "<tr><td><b>Ctrl+Alt+X / Y / Z</b></td><td>Mirror along an axis</td></tr><tr><td><b>Ctrl+M</b></td><td>Add motion</td></tr></table>"
        "<h4>3D view</h4><table>"
        "<tr><td><b>Left-drag</b></td><td>Select and move (hold Alt to move freely)</td></tr>"
        "<tr><td><b>Shift/Ctrl+click</b></td><td>Add to or remove from selection</td></tr>"
        "<tr><td><b>Right-drag</b></td><td>Orbit</td></tr><tr><td><b>Middle-drag</b></td><td>Pan</td></tr>"
        "<tr><td><b>Scroll</b></td><td>Zoom</td></tr><tr><td><b>Arrow keys, PgUp/PgDn</b></td><td>Nudge the selection (Shift = ×10)</td></tr>"
        "<tr><td><b>F</b></td><td>Zoom to the selection</td></tr><tr><td><b>Home</b></td><td>Fit everything</td></tr>"
        "<tr><td><b>0 / 1 / 3 / 7</b></td><td>Isometric / Front / Right / Top view</td></tr><tr><td><b>Esc</b></td><td>Clear selection or leave Align</td></tr></table>"
        "<h4>Simulation</h4><table>"
        "<tr><td><b>F5</b></td><td>Run check</td></tr><tr><td><b>F6</b></td><td>Run simulation</td></tr>"
        "<tr><td><b>Ctrl+1 … 4</b></td><td>Build, Setup, Check and Run, Results</td></tr><tr><td><b>Ctrl+,</b></td><td>Settings</td></tr>"
        "<tr><td><b>Shift+F6</b></td><td>Stop the simulation</td></tr><tr><td><b>Ctrl+Shift+T</b></td><td>Change simulation type</td></tr>"
        "<tr><td><b>Ctrl+Shift+O / Ctrl+Shift+R</b></td><td>Open / Save results</td></tr>"
        "<tr><td><b>Ctrl+Shift+P / Ctrl+Shift+A</b></td><td>Save selection as part / assembly</td></tr><tr><td><b>F1</b></td><td>In-app help</td></tr></table>"));
    l->addWidget(view);
    dialog.exec();
}

void MainWindow::showTutorials() {
    QStringList problems;
    const QList<Tutorial> list = bundledTutorials(&problems);
    if (!problems.isEmpty()) QMessageBox::warning(this, QStringLiteral("Tutorials"), problems.join(QLatin1Char('\n')));
    TutorialChooser chooser(list, this);
    if (chooser.exec() == QDialog::Accepted && !chooser.chosen().isEmpty()) startTutorial(chooser.chosen());
}

void MainWindow::startTutorial(const QString& id) {
    const QList<Tutorial> list = bundledTutorials();
    for (const Tutorial& t : list) {
        if (t.id != id) continue;
        tutorialPanel_->start(t);
        tutorialPanel_->setDocument(currentDoc());
        tutorialDock_->show();
        if (!t.startProject.isEmpty()) openTutorialProject(t.startProject, t.title);
        return;
    }
}

void MainWindow::openTutorialProject(const QString& resourcePath, const QString& title) {
    Document* doc = nullptr;
    QString error;
    if (!Document::load(resourcePath, &doc, &error)) {
        QMessageBox::warning(this, QStringLiteral("Tutorials"), error);
        return;
    }
    doc->project().title = title;
    doc->markSaved(QString());
    addDocument(doc);
    tutorialPanel_->setDocument(doc);
}

void MainWindow::showGettingStarted() {
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Getting Started"));
    dialog.resize(560, 520);
    auto* l = new QVBoxLayout(&dialog);
    auto* view = new QTextBrowser;
    view->setHtml(QStringLiteral(
        "<h3>Workflow</h3>"
        "<p><b>1 · Build.</b> Shapes are added from the Shapes panel by selection or by dragging them into the 3D view. The size, position, rotation and material of a selected shape are set in the properties panel. "
        "<b>Group</b> merges the selected shapes; a shape assigned the material <b>Hole</b> is subtracted from the shapes in its group.</p>"
        "<p><b>2 · Setup.</b> Define the number of particles, the results to record and the background material (air by default).</p>"
        "<p><b>3 · Check and Run.</b> Run Check detects overlapping bodies, bodies without a material and other modeling errors before execution.</p>"
        "<p><b>4 · Results.</b> Inspect the results as slice maps and a 3D cutaway.</p>"
        "<h3>Materials</h3>"
        "<p>Materials are selected from the library, defined by an isotope list (<i>U235 5, U238 95</i> as percentages) or specified by a formula such as <i>H2O</i> or <i>12C 1, 1H 2</i>. "
        "Elements without a mass number, like <i>O</i>, use the natural isotope mix. All nuclear data is read from the configured nuclear data library (Settings).</p>"
        "<h3>Editing</h3><p>All edits can be reverted with Ctrl+Z.</p>"));
    l->addWidget(view);
    dialog.exec();
}

void MainWindow::showAbout() {
    QMessageBox::about(this, QStringLiteral("About KEFF"),
                       QStringLiteral("<h3>KEFF %1</h3><p>Nuclear Monte Carlo transport code with a graphical model interface and an interactive reactor demonstration.</p>"
                                      "<p>Created by <b>Solomon Lim</b>.<br>Copyright &copy; Solomon Lim. All rights reserved.</p>"
                                      "<p>Reference data (natural abundances, atomic masses, PNNL material compositions) is derived from the OpenMC project (MIT license). "
                                      "Cross sections are read from the configured nuclear data library.</p>").arg(QApplication::applicationVersion()));
}

}
