#include "app/TutorialChooser.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

#include "app/Theme.h"
#include "app/Widgets.h"

namespace keff {

TutorialChooser::TutorialChooser(const QList<Tutorial>& tutorials, QWidget* parent) : QDialog(parent) {
    setWindowTitle(QStringLiteral("Tutorials"));
    setObjectName(QStringLiteral("tutorialChooser"));
    setMinimumSize(620, 460);
    resize(760, 620);
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(18, 16, 18, 14);
    outer->setSpacing(10);
    auto* head = new QLabel(QStringLiteral("Tutorials"));
    head->setProperty("heading", true);
    auto* sub = new QLabel(QStringLiteral("Each tutorial opens in a panel beside the active project. The project remains editable while a tutorial is open."));
    sub->setProperty("muted", true);
    sub->setWordWrap(true);
    outer->addWidget(head);
    outer->addWidget(sub);

    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* host = new QWidget;
    auto* col = new QVBoxLayout(host);
    col->setContentsMargins(0, 0, 6, 0);
    col->setSpacing(8);
    for (const QString& audience : tutorialAudiences()) {
        bool any = false;
        for (const Tutorial& t : tutorials) {
            if (t.audience != audience) continue;
            if (!any) {
                auto* h = new QLabel(tutorialAudienceTitle(audience));
                h->setProperty("muted", true);
                h->setProperty("subheading", true);
                h->setContentsMargins(0, 8, 0, 0);
                col->addWidget(h);
                any = true;
            }
            auto* card = new QFrame;
            card->setObjectName(QStringLiteral("tutorialCard_") + t.id);
            card->setProperty("card", true);
            auto* cl = new QHBoxLayout(card);
            cl->setContentsMargins(12, 10, 12, 10);
            cl->setSpacing(12);
            auto* text = new QVBoxLayout;
            text->setSpacing(4);
            auto* info = new AutoText;
            info->setHtml(QStringLiteral("<p style='margin:0 0 3px 0'><b>%1</b></p><p style='margin:0 0 3px 0'>%2</p><p style='margin:0; color:%3'>Duration: approx. %4 min<br>Requirements: %5</p>")
                              .arg(t.title.toHtmlEscaped(), t.summary.toHtmlEscaped(), theme::palette().textMuted.name()).arg(t.minutes).arg(t.data.toHtmlEscaped()));
            text->addWidget(info);
            auto* go = new QPushButton(QStringLiteral("Start"));
            go->setProperty("primary", true);
            go->setMinimumWidth(80);
            go->setObjectName(QStringLiteral("tutorialStart_") + t.id);
            cl->addLayout(text, 1);
            cl->addWidget(go, 0, Qt::AlignVCenter);
            col->addWidget(card);
            connect(go, &QPushButton::clicked, this, [this, id = t.id] {
                chosen_ = id;
                accept();
            });
        }
    }
    col->addStretch(1);
    scroll->setWidget(host);
    outer->addWidget(scroll, 1);
    auto* close = new QPushButton(QStringLiteral("Close"));
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    auto* row = new QHBoxLayout;
    row->addStretch(1);
    row->addWidget(close);
    outer->addLayout(row);
}

}
