#pragma once

#include <QComboBox>
#include <QDockWidget>
#include <QMainWindow>
#include <QShowEvent>
#include <QPushButton>
#include <QStackedWidget>

#include "app/BodyTreePanel.h"
#include "app/Document.h"
#include "app/PlaybackBar.h"
#include "app/PropertiesPanel.h"
#include "app/ResultsPage.h"
#include "app/RunPage.h"
#include "app/SetupPage.h"
#include "app/Widgets.h"
#include "app/ShapeLibraryPanel.h"
#include "gl/Viewport3D.h"

namespace keff {

enum class Page { Build = 0, Setup = 1, Run = 2, Results = 3 };

class DocumentTab : public QWidget {
    Q_OBJECT
public:
    explicit DocumentTab(Document* doc, QWidget* parent = nullptr);

    Document* document() const { return doc_; }
    Viewport3D* viewport() const { return viewport_; }
    RunPage* runPage() const { return runPage_; }
    Page page() const { return page_; }
    void showPage(Page page);
    void addMotionToSelection() { properties_->addMotion(); }

signals:
    void contextMenuRequested(const QPoint& globalPos);
    void changeTypeRequested();
    void settingsRequested();
    void pageChanged(Page page);
    void openResultsRequested();
    void saveResultsRequested();

private:
    void addFromPayload(const QString& payload);
    void refreshChrome();
    void showEvent(QShowEvent* e) override;
    void applyDockSizes();

    Document* doc_;
    Page page_ = Page::Build;
    QPushButton* stepButtons_[4];
    QLabel* modeBadge_;
    QStackedWidget* pages_;
    QWidget* buildPage_;
    Viewport3D* viewport_;
    PlaybackBar* playback_;
    QLabel* hint_;
    ShapeLibraryPanel* library_;
    BodyTreePanel* tree_;
    PropertiesPanel* properties_;
    SetupPage* setup_;
    RunPage* runPage_;
    ResultsPage* results_;
    QMainWindow* workspace_;
    QDockWidget* leftDock_;
    QDockWidget* propsDock_;
    PanelHeader* bodiesHeader_;
    bool sized_ = false;
};

}
