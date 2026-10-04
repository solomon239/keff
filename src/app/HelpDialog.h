#pragma once

#include <QDialog>
#include <QListWidget>
#include <QPair>
#include <QTextBrowser>
#include <QVector>

namespace keff {

struct HelpTopic {
    QString title;
    QString html;
};

class HelpDialog : public QDialog {
    Q_OBJECT
public:
    explicit HelpDialog(QWidget* parent = nullptr, const QString& initialTopic = {});
    static QVector<HelpTopic> topics();
    QListWidget* list() const { return list_; }
    QTextBrowser* browser() const { return browser_; }

private:
    QListWidget* list_;
    QTextBrowser* browser_;
};

}
