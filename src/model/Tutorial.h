#pragma once

#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QString>
#include <QStringList>

namespace keff {

struct TutorialStep {
    QString id;
    QString title;
    QString instruction;
    QString why;
    QString hint;
    QString predict;
    QString target;
    QString page;
    QJsonObject check;
};

struct TutorialQuestion {
    QString question;
    QString answer;
};

struct TutorialTerm {
    QString term;
    QString text;
};

struct Tutorial {
    QString id;
    QString title;
    QString audience;
    QString summary;
    QString data;
    QString background;
    QString caveats;
    QString solution;
    QString startProject;
    int minutes = 0;
    QStringList goals;
    QList<TutorialTerm> glossary;
    QList<TutorialQuestion> questions;
    QList<TutorialStep> steps;
};

struct TutorialContext {
    QJsonObject project;
    bool hasResults = false;
    bool resultsCurrent = false;
};

QStringList validateTutorialJson(const QJsonObject& root);
bool parseTutorial(const QByteArray& json, Tutorial* out, QString* error);
QList<Tutorial> bundledTutorials(QStringList* problems = nullptr);
QString tutorialAudienceTitle(const QString& audience);
QStringList tutorialAudiences();

QJsonValue resolveJsonPath(const QJsonValue& root, const QString& path);
bool evaluateCheck(const QJsonObject& check, const TutorialContext& context);
QStringList validateCheck(const QJsonObject& check, const QString& where);
QString renderTutorialMarkdown(const Tutorial& tutorial);

}
