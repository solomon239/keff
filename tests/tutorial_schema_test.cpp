#include <cstdio>
#include <string>

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include "model/Project.h"
#include "model/Tutorial.h"

using namespace keff;

namespace {

int failures = 0;

void check(bool ok, const std::string& what) {
    std::printf("%-110s %s\n", what.c_str(), ok ? "OK" : "FAIL");
    if (!ok) ++failures;
}

QJsonObject readObject(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

QJsonObject goodStudent() {
    QJsonObject step{{"id", "a"}, {"title", "t"}, {"instruction", "i"}, {"why", "w"}, {"page", "Setup"}, {"check", QJsonObject{{"type", "always"}}}};
    QJsonArray qs;
    for (int i = 0; i < 3; ++i) qs.append(QJsonObject{{"question", "q"}, {"answer", "a"}});
    return QJsonObject{{"id", "x"}, {"title", "T"}, {"audience", "students"}, {"summary", "s"}, {"minutes", 10}, {"data", "d"}, {"goals", QJsonArray{"g"}},
                       {"background", "b"}, {"solution", ":/s.kfs"}, {"questions", qs}, {"steps", QJsonArray{step}}};
}

bool bad(const QJsonObject& o) { return !validateTutorialJson(o).isEmpty(); }

}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    Q_INIT_RESOURCE(tutorials);

    check(validateTutorialJson(goodStudent()).isEmpty(), "validator accepts a minimal valid student tutorial");
    {
        QJsonObject o = goodStudent();
        o.remove("summary");
        check(bad(o), "validator rejects a missing summary");
    }
    {
        QJsonObject o = goodStudent();
        o["audience"] = "wizards";
        check(bad(o), "validator rejects an unknown audience");
    }
    {
        QJsonObject o = goodStudent();
        o["questions"] = QJsonArray{QJsonObject{{"question", "q"}, {"answer", "a"}}};
        check(bad(o), "validator rejects a student tutorial with fewer than 3 questions");
    }
    {
        QJsonObject o = goodStudent();
        QJsonArray qs;
        for (int i = 0; i < 6; ++i) qs.append(QJsonObject{{"question", "q"}, {"answer", "a"}});
        o["questions"] = qs;
        check(bad(o), "validator rejects a student tutorial with more than 5 questions");
    }
    {
        QJsonObject o = goodStudent();
        QJsonObject step = o["steps"].toArray().at(0).toObject();
        step["page"] = "Run";
        o["steps"] = QJsonArray{step};
        check(bad(o), "validator rejects a student run step without a prediction question");
        step["predict"] = "What will happen?";
        o["steps"] = QJsonArray{step};
        check(!bad(o), "validator accepts the same run step once it has a prediction");
    }
    {
        QJsonObject o = goodStudent();
        QJsonObject step = o["steps"].toArray().at(0).toObject();
        step.remove("why");
        o["steps"] = QJsonArray{step};
        check(bad(o), "validator rejects a step without a why");
    }
    {
        QJsonObject o = goodStudent();
        QJsonObject step = o["steps"].toArray().at(0).toObject();
        step["page"] = "Elsewhere";
        o["steps"] = QJsonArray{step};
        check(bad(o), "validator rejects an unknown page");
    }
    {
        QJsonObject o = goodStudent();
        QJsonObject step = o["steps"].toArray().at(0).toObject();
        o["steps"] = QJsonArray{step, step};
        check(bad(o), "validator rejects duplicate step ids");
    }
    {
        QJsonObject o = goodStudent();
        o.remove("solution");
        check(bad(o), "validator requires a finished model or a provided project");
    }
    {
        QJsonObject o = goodStudent();
        o["audience"] = "public";
        o.remove("questions");
        check(bad(o), "validator requires a glossary for the public tutorial");
        o["glossary"] = QJsonArray{QJsonObject{{"term", "k"}, {"text", "x"}}};
        check(!bad(o), "validator accepts a public tutorial with a glossary");
        QJsonObject step = o["steps"].toArray().at(0).toObject();
        QJsonArray many;
        for (int i = 0; i < 13; ++i) {
            step["id"] = QStringLiteral("s%1").arg(i);
            many.append(step);
        }
        o["steps"] = many;
        check(bad(o), "validator rejects a public tutorial with more than 12 steps");
    }
    {
        QJsonObject o = goodStudent();
        o["audience"] = "researchers";
        check(!bad(o), "validator accepts researcher tutorials without a caveats box");
        o["caveats"] = "limits";
        check(!bad(o), "validator accepts researchers with a caveats box");
    }

    QStringList problems;
    const QList<Tutorial> all = bundledTutorials(&problems);
    for (const QString& p : problems) std::printf("problem: %s\n", qPrintable(p));
    check(problems.isEmpty(), "every bundled tutorial file parses and validates");
    const QStringList wanted = {"smr", "critical", "shield", "decay", "rutherford"};
    check(all.size() == wanted.size(), "five tutorials are bundled");
    QStringList ids;
    for (const Tutorial& t : all) ids << t.id;
    for (const QString& w : wanted) check(ids.contains(w), "tutorial present: " + w.toStdString());

    int students = 0, pub = 0, researchers = 0;
    for (const Tutorial& t : all) {
        const std::string name = t.id.toStdString();
        if (t.audience == QLatin1String("students")) ++students;
        if (t.audience == QLatin1String("public")) ++pub;
        if (t.audience == QLatin1String("researchers")) ++researchers;

        QString all_text = t.title + t.summary + t.data + t.background + t.caveats;
        for (const TutorialStep& s : t.steps) all_text += s.title + s.instruction + s.why + s.hint + s.predict;
        for (const TutorialTerm& g : t.glossary) all_text += g.text;
        for (const TutorialQuestion& q : t.questions) all_text += q.question + q.answer;
        check(!all_text.contains(QLatin1String("{{")) && !all_text.contains(QLatin1String("}}")), name + ": no unfilled placeholder in any text");
        check(!all_text.contains(QStringLiteral("  ")) && !all_text.contains(QRegularExpression(QStringLiteral("\\b(nan|inf)\\b"))), name + ": no double spaces and no NaN in any text");

        const QString path = t.startProject.isEmpty() ? t.solution : t.startProject;
        const QJsonObject proj = readObject(path);
        check(proj.value("format").toString() == QLatin1String("KEFF Simulation"), name + ": solution file is a KEFF simulation");
        const Project p = Project::fromJson(proj);
        check(!p.bodies.empty(), name + ": solution project has bodies");

        TutorialContext ctx;
        ctx.project = p.toJson();
        int checked = 0, held = 0;
        QStringList failedSteps;
        for (const TutorialStep& s : t.steps) {
            if (s.check.isEmpty() || s.check.value("type").toString() == QLatin1String("results")) continue;
            ++checked;
            if (evaluateCheck(s.check, ctx)) ++held;
            else failedSteps << s.id;
        }
        check(checked > 0, name + ": has automatic checks");
        if (t.startProject.isEmpty()) {
            check(held == checked, name + ": the finished model satisfies every build check (failed: " + failedSteps.join(",").toStdString() + ")");
        } else {
            QStringList unexpected;
            for (const QString& f : failedSteps)
                if (f != QLatin1String("particles") && f != QLatin1String("batches")) unexpected << f;
            check(unexpected.isEmpty() && !failedSteps.isEmpty(), name + ": the provided project satisfies every build check except the run settings the user must choose (failed: " + failedSteps.join(",").toStdString() + ")");
        }
        bool hasResultsStep = false;
        for (const TutorialStep& s : t.steps) hasResultsStep = hasResultsStep || s.check.value("type").toString() == QLatin1String("results");
        check(hasResultsStep, name + ": has a step that waits for results");

        TutorialContext blank;
        blank.project = Project().toJson();
        int heldBlank = 0;
        for (const TutorialStep& s : t.steps) {
            if (s.check.isEmpty() || s.check.value("type").toString() == QLatin1String("results")) continue;
            if (evaluateCheck(s.check, blank)) ++heldBlank;
        }
        if (t.startProject.isEmpty()) check(heldBlank < checked, name + ": the checks are not vacuous: a blank project does not satisfy all of them");

        check(t.minutes > 0 && t.minutes <= 90, name + ": time estimate is sensible");
        if (t.audience == QLatin1String("public")) check(t.steps.size() <= 12, name + ": at most about a dozen steps");
        if (t.audience == QLatin1String("students")) check(t.questions.size() >= 3 && t.questions.size() <= 5, name + ": 3 to 5 check questions");
    }
    check(students == 2 && pub == 1 && researchers == 2, "two student, one public and two researcher tutorials");

    std::printf("TUTORIAL TUTORIAL SCHEMA %s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
