#pragma once

#include <QTreeWidget>

#include "app/Document.h"

namespace keff {

class BodyTreePanel : public QTreeWidget {
    Q_OBJECT
public:
    explicit BodyTreePanel(Document* doc, QWidget* parent = nullptr);

signals:
    void contextMenuRequested(const QPoint& globalPos);
    void countChanged(int count);

protected:
    void paintEvent(QPaintEvent* e) override;

private:
    void rebuild();
    void syncSelection();

    Document* doc_;
    bool updating_ = false;
    size_t signature_ = 0;
    bool built_ = false;
};

}
