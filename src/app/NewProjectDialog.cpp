#include "app/NewProjectDialog.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QStyle>
#include <QPushButton>

#include "app/Widgets.h"

namespace keff {

ModeCard::ModeCard(SimMode mode, const QString& title, const QString& summary, const QString& useFor, const QString& examples, QWidget* parent)
    : QFrame(parent), mode_(mode) {
    setProperty("card", true);
    setCursor(Qt::PointingHandCursor);
    setMinimumWidth(250);
    auto* l = new QVBoxLayout(this);
    l->setContentsMargins(16, 16, 16, 16);
    l->setSpacing(8);
    auto* t = new QLabel(title);
    t->setProperty("heading", true);
    l->addWidget(t);
    auto* s = new QLabel(summary);
    s->setWordWrap(true);
    s->setProperty("subheading", true);
    l->addWidget(s);
    auto* u = new QLabel(QStringLiteral("<b>Application</b><br>") + useFor);
    u->setWordWrap(true);
    u->setTextFormat(Qt::RichText);
    l->addWidget(u);
    auto* e = new QLabel(QStringLiteral("<b>Examples</b><br>") + examples);
    e->setWordWrap(true);
    e->setTextFormat(Qt::RichText);
    e->setProperty("muted", true);
    l->addWidget(e);
    l->addStretch(1);
    for (QLabel* label : {t, s, u, e}) label->setAttribute(Qt::WA_TransparentForMouseEvents);
}

void ModeCard::setSelected(bool selected) {
    setProperty("selected", selected);
    style()->unpolish(this);
    style()->polish(this);
}

void ModeCard::mousePressEvent(QMouseEvent*) { emit clicked(mode_); }
void ModeCard::mouseDoubleClickEvent(QMouseEvent*) { emit activated(mode_); }

NewProjectDialog::NewProjectDialog(QWidget* parent, SimMode initial, bool changingType) : QDialog(parent), mode_(initial) {
    setWindowTitle(changingType ? QStringLiteral("Change Simulation Type") : QStringLiteral("New Project"));
    setMinimumWidth(900);
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(22, 20, 22, 18);
    root->setSpacing(14);
    root->addWidget(headingLabel(changingType ? QStringLiteral("Change simulation type") : QStringLiteral("Select Simulation Type")));
    root->addWidget(mutedLabel(QStringLiteral("The simulation type determines which settings are available. It can be changed later from the Simulation menu.")));

    auto* row = new QHBoxLayout;
    row->setSpacing(14);
    auto* steady = new ModeCard(SimMode::SteadyState, QStringLiteral("Steady State"),
                                QStringLiteral("Calculate the equilibrium radiation field."),
                                QStringLiteral("the equilibrium radiation field is required, for example flux or dose at different locations."),
                                QStringLiteral("Shielding attenuation<br>Dose around a source<br>Detector response"));
    auto* eigen = new ModeCard(SimMode::Eigenvalue, QStringLiteral("Eigenvalue"),
                               QStringLiteral("Determine whether a fissile system sustains a chain reaction."),
                               QStringLiteral("criticality is analyzed: k-effective of a core, an assembly or a storage arrangement. Bodies may move; the run then proceeds in time steps."),
                               QStringLiteral("Critical mass experiments<br>Reactor core designs<br>Reflector moved onto a fissile mass"));
    auto* transient = new ModeCard(SimMode::Transient, QStringLiteral("Transient"),
                                   QStringLiteral("Calculate a time-dependent response."),
                                   QStringLiteral("the model varies with time: moving bodies, timed sources and radioactive decay."),
                                   QStringLiteral("Control rod withdrawal<br>Pulsed neutron source<br>Decay of a radioactive sample"));
    cards_ = {steady, eigen, transient};
    for (ModeCard* c : cards_) {
        row->addWidget(c, 1);
        connect(c, &ModeCard::clicked, this, &NewProjectDialog::select);
        connect(c, &ModeCard::activated, this, [this](SimMode m) {
            select(m);
            accept();
        });
    }
    root->addLayout(row);

    auto* nameRow = new QHBoxLayout;
    title_ = new QLineEdit;
    title_->setPlaceholderText(QStringLiteral("Untitled"));
    if (!changingType) {
        nameRow->addWidget(new QLabel(QStringLiteral("Project name")));
        nameRow->addWidget(title_, 1);
        root->addLayout(nameRow);
    }
    if (changingType)
        root->addWidget(mutedLabel(QStringLiteral("Changing to Steady State removes moving parts and time windows from the project.")));

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto* ok = buttons->addButton(changingType ? QStringLiteral("Apply") : QStringLiteral("Create Project"), QDialogButtonBox::AcceptRole);
    ok->setProperty("primary", true);
    ok->setDefault(true);
    root->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    select(initial);
}

void NewProjectDialog::select(SimMode mode) {
    mode_ = mode;
    for (ModeCard* c : cards_) c->setSelected(c->mode() == mode);
}

}
