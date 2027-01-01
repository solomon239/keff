#pragma once

#include <QAction>
#include <QLabel>
#include <QMainWindow>
#include <QTimer>
#include <QMenu>
#include <QProgressBar>
#include <QStackedWidget>
#include <QTabWidget>

#include <QDockWidget>

#include "app/DocumentTab.h"
#include "app/ReactorPage.h"
#include "app/TutorialPanel.h"

namespace keff {

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow();
    void startTutorial(const QString& id);
    TutorialPanel* tutorialPanel() const { return tutorialPanel_; }
    QDockWidget* tutorialDock() const { return tutorialDock_; }
    void openPath(const QString& path);
    void createProject(SimMode mode, const QString& title);

protected:
    void changeEvent(QEvent* e) override;
    void resizeEvent(QResizeEvent* e) override;
    void closeEvent(QCloseEvent* e) override;
    void dragEnterEvent(QDragEnterEvent* e) override;
    void dropEvent(QDropEvent* e) override;

private:
    void buildActions();
    void buildMenus();
    void buildToolbar();
    QWidget* buildWelcome();
    DocumentTab* currentTab() const;
    Document* currentDoc() const;
    void newProject();
    void openProject();
    void addDocument(Document* doc);
    bool saveDocument(Document* doc);
    bool saveDocumentAs(Document* doc);
    bool maybeSave(Document* doc);
    void closeTab(int index);
    void updateActions();
    void updateTitles();
    void refreshRecent();
    void addRecent(const QString& path);
    void exportSelection(bool assembly);
    void importParts();
    void importGeometryFile(const QString& path);
    void openResults();
    void saveResults();
    void loadResultsFile(const QString& path);
    void showContextMenu(const QPoint& pos);
    void showShortcuts();
    void showAbout();
    void showGettingStarted();
    void showTutorials();
    void showReactorModel();
    void fitMaximized();
    void openTutorialProject(const QString& resourcePath, const QString& title);
    void changeType();
    void openSettings();
    void updateLibraryLabel();
    void setStatus(const QString& text, int timeoutMs = 0);
    void updateSummary();
    QAction* makeAction(const QString& text, const QKeySequence& shortcut, const QIcon& icon, const QString& tip);

    QTabWidget* tabs_;
    QStackedWidget* stack_;
    QWidget* welcome_;
    ReactorPage* reactorPage_ = nullptr;
    QWidget* returnWidget_ = nullptr;
    bool maximizeRetried_ = false;
    QTimer* maximizeTimer_ = nullptr;
    QWidget* recentHost_;
    QLabel* libraryLabel_;
    QLabel* deviceLabel_;
    QLabel* messageLabel_;
    QProgressBar* progress_;
    int untitledCounter_ = 0;

    QAction *newAct_, *openAct_, *saveAct_, *saveAsAct_, *importAct_, *exportPartAct_, *exportAsmAct_, *closeTabAct_, *quitAct_;
    QAction *undoAct_, *redoAct_, *cutAct_, *copyAct_, *pasteAct_, *duplicateAct_, *deleteAct_, *selectAllAct_;
    QAction *groupAct_, *ungroupAct_, *alignAct_, *mirrorAct_, *mirrorX_, *mirrorY_, *mirrorZ_, *motionAct_;
    QAction *checkAct_, *runAct_, *stopAct_, *typeAct_, *settingsAct_, *openResultsAct_, *saveResultsAct_;
    QAction *fitAct_, *isoAct_, *frontAct_, *topAct_, *rightAct_;
    QAction *pageActs_[4];
    QAction *shortcutsAct_, *aboutAct_, *startedAct_;
    QMenu* recentMenu_;
    TutorialPanel* tutorialPanel_;
    QDockWidget* tutorialDock_;
    QAction* tutorialsAct_;
    QMetaObject::Connection undoConn_[3];
};

}
