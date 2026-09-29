#include "model/Tutorial.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <cmath>

static void initTutorialResources() { Q_INIT_RESOURCE(tutorials); }

namespace keff {

namespace {

const QStringList kAudiences = {QStringLiteral("students"), QStringLiteral("public"), QStringLiteral("researchers")};
const QStringList kPages = {QString(), QStringLiteral("Build"), QStringLiteral("Setup"), QStringLiteral("Run"), QStringLiteral("Results")};
const QStringList kOps = {QStringLiteral("eq"), QStringLiteral("ne"), QStringLiteral("ge"), QStringLiteral("le"), QStringLiteral("gt"), QStringLiteral("lt"),
                          QStringLiteral("approx"), QStringLiteral("contains"), QStringLiteral("in"), QStringLiteral("exists")};
const QStringList kCheckTypes = {QStringLiteral("project"), QStringLiteral("body"), QStringLiteral("tally"), QStringLiteral("results"), QStringLiteral("all"),
                                 QStringLiteral("any"), QStringLiteral("not"), QStringLiteral("always")};

bool isString(const QJsonValue& v) { return v.isString() && !v.toString().trimmed().isEmpty(); }

bool compare(const QJsonValue& actual, const QString& op, const QJsonValue& expected, double tol) {
    if (op == QLatin1String("exists")) return !actual.isUndefined() && !actual.isNull();
    if (actual.isUndefined()) return false;
    if (op == QLatin1String("contains")) {
        if (actual.isString()) return actual.toString().contains(expected.toString(), Qt::CaseInsensitive);
        if (actual.isArray()) {
            for (const QJsonValue& item : actual.toArray()) {
                if (item == expected) return true;
                if (item.isString() && expected.isString() && item.toString().compare(expected.toString(), Qt::CaseInsensitive) == 0) return true;
                if (item.isObject() && expected.isString()) {
                    const QJsonObject o = item.toObject();
                    for (auto it = o.begin(); it != o.end(); ++it) {
                        if (it.value().isString() && it.value().toString().compare(expected.toString(), Qt::CaseInsensitive) == 0) return true;
                    }
                }
            }
        }
        return false;
    }
    if (op == QLatin1String("in")) {
        for (const QJsonValue& item : expected.toArray()) {
            if (item.isString() && actual.isString() ? item.toString().compare(actual.toString(), Qt::CaseInsensitive) == 0 : item == actual) return true;
        }
        return false;
    }
    if (actual.isString() || expected.isString()) {
        const int c = actual.toString().compare(expected.toString(), Qt::CaseInsensitive);
        if (op == QLatin1String("eq")) return c == 0;
        if (op == QLatin1String("ne")) return c != 0;
        return false;
    }
    if (actual.isBool() || expected.isBool()) {
        if (op == QLatin1String("eq")) return actual.toBool() == expected.toBool();
        if (op == QLatin1String("ne")) return actual.toBool() != expected.toBool();
        return false;
    }
    const double a = actual.toDouble();
    const double e = expected.toDouble();
    if (op == QLatin1String("eq")) return a == e;
    if (op == QLatin1String("ne")) return a != e;
    if (op == QLatin1String("ge")) return a >= e;
    if (op == QLatin1String("le")) return a <= e;
    if (op == QLatin1String("gt")) return a > e;
    if (op == QLatin1String("lt")) return a < e;
    if (op == QLatin1String("approx")) return std::abs(a - e) <= tol * std::max(std::abs(e), 1e-300);
    return false;
}

bool matchConditions(const QJsonObject& node, const QJsonArray& where) {
    for (const QJsonValue& cv : where) {
        const QJsonObject c = cv.toObject();
        const QJsonValue actual = resolveJsonPath(node, c.value(QStringLiteral("path")).toString());
        if (!compare(actual, c.value(QStringLiteral("op")).toString(QStringLiteral("eq")), c.value(QStringLiteral("value")), c.value(QStringLiteral("tol")).toDouble(0.05))) return false;
    }
    return true;
}

int countBodies(const QJsonArray& bodies, const QJsonArray& where) {
    int n = 0;
    for (const QJsonValue& bv : bodies) {
        const QJsonObject b = bv.toObject();
        if (matchConditions(b, where)) ++n;
        n += countBodies(b.value(QStringLiteral("children")).toArray(), where);
    }
    return n;
}

QStringList validateConditions(const QJsonValue& v, const QString& where) {
    QStringList problems;
    if (!v.isArray()) return {where + QStringLiteral(": 'where' must be an array")};
    int i = 0;
    for (const QJsonValue& cv : v.toArray()) {
        const QString at = QStringLiteral("%1.where[%2]").arg(where).arg(i++);
        const QJsonObject c = cv.toObject();
        if (!isString(c.value(QStringLiteral("path")))) problems << at + QStringLiteral(": missing path");
        const QString op = c.value(QStringLiteral("op")).toString(QStringLiteral("eq"));
        if (!kOps.contains(op)) problems << at + QStringLiteral(": unknown op '%1'").arg(op);
        if (op != QLatin1String("exists") && !c.contains(QStringLiteral("value"))) problems << at + QStringLiteral(": missing value");
        if (op == QLatin1String("in") && !c.value(QStringLiteral("value")).isArray()) problems << at + QStringLiteral(": 'in' needs an array value");
    }
    return problems;
}

}

QString tutorialAudienceTitle(const QString& audience) {
    if (audience == QLatin1String("students")) return QStringLiteral("Students");
    if (audience == QLatin1String("public")) return QStringLiteral("General audience");
    if (audience == QLatin1String("researchers")) return QStringLiteral("Researchers");
    return audience;
}

QStringList tutorialAudiences() { return kAudiences; }

QJsonValue resolveJsonPath(const QJsonValue& root, const QString& path) {
    QJsonValue cur = root;
    if (path.isEmpty()) return cur;
    for (const QString& part : path.split(QLatin1Char('.'))) {
        if (cur.isObject()) {
            cur = cur.toObject().value(part);
        } else if (cur.isArray()) {
            bool ok = false;
            const int idx = part.toInt(&ok);
            const QJsonArray arr = cur.toArray();
            if (!ok || idx < 0 || idx >= arr.size()) return QJsonValue::Undefined;
            cur = arr.at(idx);
        } else {
            return QJsonValue::Undefined;
        }
    }
    return cur;
}

bool evaluateCheck(const QJsonObject& check, const TutorialContext& context) {
    if (check.isEmpty()) return false;
    const QString type = check.value(QStringLiteral("type")).toString();
    if (type == QLatin1String("always")) return true;
    if (type == QLatin1String("results")) {
        if (!context.hasResults) return false;
        return !check.value(QStringLiteral("current")).toBool(false) || context.resultsCurrent;
    }
    if (type == QLatin1String("not")) return !evaluateCheck(check.value(QStringLiteral("of")).toObject(), context);
    if (type == QLatin1String("all") || type == QLatin1String("any")) {
        const QJsonArray items = check.value(QStringLiteral("of")).toArray();
        if (items.isEmpty()) return false;
        for (const QJsonValue& v : items) {
            const bool r = evaluateCheck(v.toObject(), context);
            if (type == QLatin1String("all") && !r) return false;
            if (type == QLatin1String("any") && r) return true;
        }
        return type == QLatin1String("all");
    }
    if (type == QLatin1String("project")) {
        return compare(resolveJsonPath(context.project, check.value(QStringLiteral("path")).toString()), check.value(QStringLiteral("op")).toString(QStringLiteral("eq")),
                       check.value(QStringLiteral("value")), check.value(QStringLiteral("tol")).toDouble(0.05));
    }
    const int need = check.value(QStringLiteral("count_ge")).toInt(1);
    if (type == QLatin1String("body")) return countBodies(context.project.value(QStringLiteral("bodies")).toArray(), check.value(QStringLiteral("where")).toArray()) >= need;
    if (type == QLatin1String("tally")) {
        int n = 0;
        for (const QJsonValue& tv : context.project.value(QStringLiteral("tallies")).toArray()) {
            if (matchConditions(tv.toObject(), check.value(QStringLiteral("where")).toArray())) ++n;
        }
        return n >= need;
    }
    return false;
}

QStringList validateCheck(const QJsonObject& check, const QString& where) {
    QStringList problems;
    const QString type = check.value(QStringLiteral("type")).toString();
    if (!kCheckTypes.contains(type)) return {where + QStringLiteral(": unknown check type '%1'").arg(type)};
    if (type == QLatin1String("project")) {
        if (!isString(check.value(QStringLiteral("path")))) problems << where + QStringLiteral(": project check needs a path");
        const QString op = check.value(QStringLiteral("op")).toString(QStringLiteral("eq"));
        if (!kOps.contains(op)) problems << where + QStringLiteral(": unknown op '%1'").arg(op);
        if (op != QLatin1String("exists") && !check.contains(QStringLiteral("value"))) problems << where + QStringLiteral(": project check needs a value");
    } else if (type == QLatin1String("body") || type == QLatin1String("tally")) {
        problems << validateConditions(check.value(QStringLiteral("where")), where);
    } else if (type == QLatin1String("all") || type == QLatin1String("any")) {
        const QJsonArray items = check.value(QStringLiteral("of")).toArray();
        if (items.isEmpty()) problems << where + QStringLiteral(": '%1' needs a non-empty 'of' array").arg(type);
        int i = 0;
        for (const QJsonValue& v : items) problems << validateCheck(v.toObject(), QStringLiteral("%1.of[%2]").arg(where).arg(i++));
    } else if (type == QLatin1String("not")) {
        problems << validateCheck(check.value(QStringLiteral("of")).toObject(), where + QStringLiteral(".of"));
    }
    return problems;
}

QStringList validateTutorialJson(const QJsonObject& root) {
    QStringList problems;
    for (const char* key : {"id", "title", "audience", "summary"}) {
        if (!isString(root.value(QLatin1String(key)))) problems << QStringLiteral("missing or empty '%1'").arg(QLatin1String(key));
    }
    const QString audience = root.value(QStringLiteral("audience")).toString();
    if (!kAudiences.contains(audience)) problems << QStringLiteral("unknown audience '%1'").arg(audience);
    if (root.value(QStringLiteral("minutes")).toInt() <= 0) problems << QStringLiteral("minutes must be a positive integer");
    if (!isString(root.value(QStringLiteral("data")))) problems << QStringLiteral("missing 'data' (what the tutorial needs)");
    if (root.value(QStringLiteral("goals")).toArray().isEmpty()) problems << QStringLiteral("goals must not be empty");
    const QJsonArray steps = root.value(QStringLiteral("steps")).toArray();
    if (steps.isEmpty()) problems << QStringLiteral("steps must not be empty");
    const bool provided = !root.value(QStringLiteral("startProject")).toString().isEmpty();
    if (!provided && root.value(QStringLiteral("solution")).toString().isEmpty()) problems << QStringLiteral("needs 'solution' (finished model) or 'startProject'");
    if (audience == QLatin1String("public")) {
        if (steps.size() > 12) problems << QStringLiteral("public tutorial has %1 steps, at most 12 allowed").arg(steps.size());
        if (root.value(QStringLiteral("glossary")).toArray().isEmpty()) problems << QStringLiteral("public tutorial needs a glossary");
    }
    if (audience == QLatin1String("students")) {
        const int q = root.value(QStringLiteral("questions")).toArray().size();
        if (q < 3 || q > 5) problems << QStringLiteral("student tutorial needs 3 to 5 check questions, has %1").arg(q);
        if (!isString(root.value(QStringLiteral("background")))) problems << QStringLiteral("student tutorial needs a background");
    }
    for (const QJsonValue& q : root.value(QStringLiteral("questions")).toArray()) {
        const QJsonObject o = q.toObject();
        if (!isString(o.value(QStringLiteral("question"))) || !isString(o.value(QStringLiteral("answer")))) problems << QStringLiteral("question without text or answer");
    }
    for (const QJsonValue& g : root.value(QStringLiteral("glossary")).toArray()) {
        const QJsonObject o = g.toObject();
        if (!isString(o.value(QStringLiteral("term"))) || !isString(o.value(QStringLiteral("text")))) problems << QStringLiteral("glossary entry without term or text");
    }
    for (const QJsonValue& ev : root.value(QStringLiteral("expected")).toArray()) {
        const QJsonObject e = ev.toObject();
        if (!isString(e.value(QStringLiteral("metric")))) problems << QStringLiteral("expected value without a metric");
        if (!e.value(QStringLiteral("value")).isDouble() || !e.value(QStringLiteral("sigma")).isDouble() || e.value(QStringLiteral("sigma")).toDouble() < 0.0) problems << QStringLiteral("expected value needs a numeric value and a non-negative sigma");
    }
    QStringList ids;
    int i = 0;
    for (const QJsonValue& sv : steps) {
        const QJsonObject s = sv.toObject();
        const QString at = QStringLiteral("step[%1]").arg(i++);
        const QString id = s.value(QStringLiteral("id")).toString();
        if (id.isEmpty()) problems << at + QStringLiteral(": missing id");
        if (ids.contains(id)) problems << at + QStringLiteral(": duplicate id '%1'").arg(id);
        ids << id;
        for (const char* key : {"title", "instruction", "why"}) {
            if (!isString(s.value(QLatin1String(key)))) problems << at + QStringLiteral(": missing '%1'").arg(QLatin1String(key));
        }
        if (!kPages.contains(s.value(QStringLiteral("page")).toString())) problems << at + QStringLiteral(": unknown page '%1'").arg(s.value(QStringLiteral("page")).toString());
        if (s.contains(QStringLiteral("check"))) problems << validateCheck(s.value(QStringLiteral("check")).toObject(), at + QStringLiteral(".check"));
        if (audience == QLatin1String("students") && s.value(QStringLiteral("page")).toString() == QLatin1String("Run") && !isString(s.value(QStringLiteral("predict")))) {
            problems << at + QStringLiteral(": a student run step needs a 'predict' question");
        }
    }
    return problems;
}

bool parseTutorial(const QByteArray& json, Tutorial* out, QString* error) {
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if (doc.isNull() || !doc.isObject()) {
        if (error) *error = QStringLiteral("not valid JSON: %1").arg(pe.errorString());
        return false;
    }
    const QJsonObject root = doc.object();
    const QStringList problems = validateTutorialJson(root);
    if (!problems.isEmpty()) {
        if (error) *error = problems.join(QStringLiteral("; "));
        return false;
    }
    Tutorial t;
    t.id = root.value(QStringLiteral("id")).toString();
    t.title = root.value(QStringLiteral("title")).toString();
    t.audience = root.value(QStringLiteral("audience")).toString();
    t.summary = root.value(QStringLiteral("summary")).toString();
    t.data = root.value(QStringLiteral("data")).toString();
    t.background = root.value(QStringLiteral("background")).toString();
    t.caveats = root.value(QStringLiteral("caveats")).toString();
    t.solution = root.value(QStringLiteral("solution")).toString();
    t.startProject = root.value(QStringLiteral("startProject")).toString();
    t.minutes = root.value(QStringLiteral("minutes")).toInt();
    for (const QJsonValue& g : root.value(QStringLiteral("goals")).toArray()) t.goals << g.toString();
    for (const QJsonValue& g : root.value(QStringLiteral("glossary")).toArray()) t.glossary.push_back({g.toObject().value(QStringLiteral("term")).toString(), g.toObject().value(QStringLiteral("text")).toString()});
    for (const QJsonValue& q : root.value(QStringLiteral("questions")).toArray()) t.questions.push_back({q.toObject().value(QStringLiteral("question")).toString(), q.toObject().value(QStringLiteral("answer")).toString()});
    for (const QJsonValue& sv : root.value(QStringLiteral("steps")).toArray()) {
        const QJsonObject s = sv.toObject();
        TutorialStep st;
        st.id = s.value(QStringLiteral("id")).toString();
        st.title = s.value(QStringLiteral("title")).toString();
        st.instruction = s.value(QStringLiteral("instruction")).toString();
        st.why = s.value(QStringLiteral("why")).toString();
        st.hint = s.value(QStringLiteral("hint")).toString();
        st.predict = s.value(QStringLiteral("predict")).toString();
        st.target = s.value(QStringLiteral("target")).toString();
        st.page = s.value(QStringLiteral("page")).toString();
        st.check = s.value(QStringLiteral("check")).toObject();
        t.steps.push_back(st);
    }
    *out = t;
    return true;
}

QList<Tutorial> bundledTutorials(QStringList* problems) {
    initTutorialResources();
    QList<Tutorial> list;
    QFile index(QStringLiteral(":/tutorials/index.json"));
    if (!index.open(QIODevice::ReadOnly)) {
        if (problems) problems->push_back(QStringLiteral("tutorial index is missing"));
        return list;
    }
    for (const QJsonValue& v : QJsonDocument::fromJson(index.readAll()).array()) {
        const QString id = v.toString();
        QFile f(QStringLiteral(":/tutorials/%1.json").arg(id));
        Tutorial t;
        QString error;
        if (!f.open(QIODevice::ReadOnly)) {
            if (problems) problems->push_back(QStringLiteral("%1: file is missing").arg(id));
            continue;
        }
        if (!parseTutorial(f.readAll(), &t, &error)) {
            if (problems) problems->push_back(QStringLiteral("%1: %2").arg(id, error));
            continue;
        }
        list.push_back(t);
    }
    return list;
}

QString renderTutorialMarkdown(const Tutorial& t) {
    QString md;
    md += QStringLiteral("# %1\n\n").arg(t.title);
    md += QStringLiteral("*%1 · about %2 minutes · needs: %3*\n\n").arg(tutorialAudienceTitle(t.audience)).arg(t.minutes).arg(t.data);
    md += t.summary + QStringLiteral("\n\n## Objectives\n\n");
    for (const QString& g : t.goals) md += QStringLiteral("- %1\n").arg(g);
    if (!t.background.isEmpty()) md += QStringLiteral("\n## Background\n\n%1\n").arg(t.background);
    md += QStringLiteral("\n## Steps\n\n");
    int n = 0;
    for (const TutorialStep& s : t.steps) {
        md += QStringLiteral("### %1. %2\n\n").arg(++n).arg(s.title);
        if (!s.predict.isEmpty()) md += QStringLiteral("**Prediction:** %1\n\n").arg(s.predict);
        md += s.instruction + QStringLiteral("\n\n");
        md += QStringLiteral("*Why:* %1\n\n").arg(s.why);
        if (!s.hint.isEmpty()) md += QStringLiteral("*Hint:* %1\n\n").arg(s.hint);
    }
    if (!t.questions.isEmpty()) {
        md += QStringLiteral("## Review Questions\n\n");
        int q = 0;
        for (const TutorialQuestion& x : t.questions) md += QStringLiteral("%1. %2\n").arg(++q).arg(x.question);
        md += QStringLiteral("\n### Answers\n\n");
        q = 0;
        for (const TutorialQuestion& x : t.questions) md += QStringLiteral("%1. %2\n").arg(++q).arg(x.answer);
        md += QLatin1Char('\n');
    }
    if (!t.glossary.isEmpty()) {
        md += QStringLiteral("## Glossary\n\n");
        for (const TutorialTerm& g : t.glossary) md += QStringLiteral("- **%1**: %2\n").arg(g.term, g.text);
        md += QLatin1Char('\n');
    }
    if (!t.caveats.isEmpty()) md += QStringLiteral("## Caveats\n\n%1\n").arg(t.caveats);
    return md;
}

}
