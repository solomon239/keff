#include <cstdio>
#include <string>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "model/Tutorial.h"

using namespace keff;

namespace {

int failures = 0;

void check(bool ok, const std::string& what) {
    std::printf("%-100s %s\n", what.c_str(), ok ? "OK" : "FAIL");
    if (!ok) ++failures;
}

QJsonObject parse(const char* text) { return QJsonDocument::fromJson(QByteArray(text)).object(); }

QJsonObject project() {
    return parse(R"({
        "mode": "eigenvalue",
        "settings": {"particles": 5000, "batches": 40, "inactive": 15, "advanced": {"variance": {"ww": false}}},
        "background": {"density": 0.998},
        "bodies": [
            {"name": "Pin", "kind": 0, "primitive": "sphere", "params": [8.74, 0, 0, 0], "material": {"components": [{"species": "U235", "percent": 93.7}], "density": 18.74}, "children": []},
            {"name": "Bank", "kind": 1, "primitive": "cuboid", "children": [
                {"name": "Rod", "kind": 0, "primitive": "cylinder", "params": [0.4, 150, 0, 0], "material": {"components": [{"species": "B10", "percent": 15.9}], "density": 2.52}, "children": []}
            ], "motions": [{"delta": [0, 0, 150]}]}
        ],
        "tallies": [{"name": "Fission rate", "score": "fission", "particles": ["Neutron"], "resolution": 30}]
    })");
}

bool ev(const char* check, const TutorialContext& c) { return evaluateCheck(parse(check), c); }

}

int main() {
    TutorialContext c;
    c.project = project();

    check(resolveJsonPath(c.project, "settings.particles").toInt() == 5000, "path: nested object value");
    check(resolveJsonPath(c.project, "bodies.0.name").toString() == QLatin1String("Pin"), "path: array index");
    check(resolveJsonPath(c.project, "bodies.9.name").isUndefined(), "path: index out of range is undefined");
    check(resolveJsonPath(c.project, "settings.nothing.deeper").isUndefined(), "path: missing key is undefined");

    check(ev(R"({"type":"project","path":"mode","op":"eq","value":"eigenvalue"})", c), "project eq string");
    check(ev(R"({"type":"project","path":"mode","op":"eq","value":"EIGENVALUE"})", c), "project eq string ignores case");
    check(!ev(R"({"type":"project","path":"mode","op":"eq","value":"transient"})", c), "project eq string, different");
    check(ev(R"({"type":"project","path":"mode","op":"ne","value":"transient"})", c), "project ne");
    check(ev(R"({"type":"project","path":"settings.particles","op":"ge","value":5000})", c), "project ge at the boundary");
    check(!ev(R"({"type":"project","path":"settings.particles","op":"gt","value":5000})", c), "project gt at the boundary fails");
    check(ev(R"({"type":"project","path":"settings.batches","op":"le","value":40})", c), "project le at the boundary");
    check(ev(R"({"type":"project","path":"settings.batches","op":"lt","value":41})", c), "project lt");
    check(ev(R"({"type":"project","path":"background.density","op":"approx","value":1.0,"tol":0.01})", c), "approx inside tolerance");
    check(!ev(R"({"type":"project","path":"background.density","op":"approx","value":1.1,"tol":0.01})", c), "approx outside tolerance");
    check(ev(R"({"type":"project","path":"settings.advanced.variance.ww","op":"eq","value":false})", c), "bool eq false");
    check(!ev(R"({"type":"project","path":"settings.advanced.variance.ww","op":"eq","value":true})", c), "bool eq true fails");
    check(ev(R"({"type":"project","path":"mode","op":"in","value":["steady","eigenvalue"]})", c), "in list");
    check(!ev(R"({"type":"project","path":"mode","op":"in","value":["steady","transient"]})", c), "not in list");
    check(ev(R"({"type":"project","path":"settings.particles","op":"exists"})", c), "exists");
    check(!ev(R"({"type":"project","path":"settings.missing","op":"exists"})", c), "missing does not exist");
    check(!ev(R"({"type":"project","path":"settings.missing","op":"ge","value":0})", c), "missing value never satisfies ge");
    check(!ev(R"({"type":"project","path":"settings.missing","op":"ne","value":1})", c), "missing value never satisfies ne");

    check(ev(R"({"type":"body","where":[{"path":"name","op":"eq","value":"Pin"}]})", c), "body found at top level");
    check(ev(R"({"type":"body","where":[{"path":"name","op":"eq","value":"Rod"}]})", c), "body found inside a group");
    check(!ev(R"({"type":"body","where":[{"path":"name","op":"eq","value":"Rod"},{"path":"params.0","op":"ge","value":1}]})", c), "all conditions must hold on the same body");
    check(ev(R"({"type":"body","where":[{"path":"primitive","op":"eq","value":"cylinder"},{"path":"params.1","op":"ge","value":100}]})", c), "two conditions on one body");
    check(ev(R"({"type":"body","where":[{"path":"material.components","op":"contains","value":"B10"}]})", c), "contains finds a species inside the component list");
    check(!ev(R"({"type":"body","where":[{"path":"material.components","op":"contains","value":"Pu239"}]})", c), "contains does not find a species that is not there");
    check(ev(R"({"type":"body","where":[{"path":"kind","op":"eq","value":1}],"count_ge":1})", c), "group body found by kind");
    check(!ev(R"({"type":"body","where":[{"path":"kind","op":"eq","value":0}],"count_ge":3})", c), "count_ge counts bodies, two are not three");
    check(ev(R"({"type":"body","where":[{"path":"kind","op":"eq","value":0}],"count_ge":2})", c), "count_ge counts nested bodies");
    check(ev(R"({"type":"body","where":[{"path":"motions.0.delta.2","op":"ge","value":150}]})", c), "motion distance found");

    check(ev(R"({"type":"tally","where":[{"path":"score","op":"eq","value":"fission"}]})", c), "tally by score");
    check(!ev(R"({"type":"tally","where":[{"path":"score","op":"eq","value":"dose"}]})", c), "tally of a different score");
    check(ev(R"({"type":"tally","where":[{"path":"particles","op":"contains","value":"Neutron"}]})", c), "tally contains particle");
    check(ev(R"({"type":"tally","where":[{"path":"resolution","op":"ge","value":30}]})", c), "tally resolution");

    check(!ev(R"({"type":"results"})", c), "results absent");
    c.hasResults = true;
    check(ev(R"({"type":"results"})", c), "results present");
    check(!ev(R"({"type":"results","current":true})", c), "stale results do not count when current is required");
    c.resultsCurrent = true;
    check(ev(R"({"type":"results","current":true})", c), "current results count");

    check(ev(R"({"type":"all","of":[{"type":"always"},{"type":"results"}]})", c), "all true");
    check(!ev(R"({"type":"all","of":[{"type":"always"},{"type":"not","of":{"type":"results"}}]})", c), "all with one false");
    check(ev(R"({"type":"any","of":[{"type":"not","of":{"type":"always"}},{"type":"results"}]})", c), "any with one true");
    check(!ev(R"({"type":"any","of":[]})", c), "empty any is false");
    check(!ev(R"({"type":"all","of":[]})", c), "empty all is false");
    check(!ev("{}", c), "empty check is never satisfied");
    check(!evaluateCheck(QJsonObject{{"type", "bogus"}}, c), "unknown type is never satisfied");

    TutorialContext empty;
    check(!ev(R"({"type":"project","path":"settings.particles","op":"ge","value":5000})", empty), "empty project does not satisfy a settings check");
    check(!ev(R"({"type":"body","where":[{"path":"name","op":"eq","value":"Pin"}]})", empty), "empty project has no bodies");

    check(validateCheck(parse(R"({"type":"project","path":"mode","op":"eq","value":"steady"})"), "t").isEmpty(), "validator accepts a good project check");
    check(!validateCheck(parse(R"({"type":"project","op":"eq","value":"steady"})"), "t").isEmpty(), "validator rejects a project check with no path");
    check(!validateCheck(parse(R"({"type":"project","path":"mode","op":"near","value":1})"), "t").isEmpty(), "validator rejects an unknown operator");
    check(!validateCheck(parse(R"({"type":"project","path":"mode"})"), "t").isEmpty(), "validator rejects a missing value");
    check(!validateCheck(parse(R"({"type":"body","where":[{"path":"a","op":"in","value":3}]})"), "t").isEmpty(), "validator rejects 'in' with a scalar");
    check(!validateCheck(parse(R"({"type":"all","of":[]})"), "t").isEmpty(), "validator rejects an empty all");
    check(!validateCheck(parse(R"({"type":"wat"})"), "t").isEmpty(), "validator rejects an unknown check type");
    check(!validateCheck(parse(R"({"type":"all","of":[{"type":"project","path":"a","op":"zz","value":1}]})"), "t").isEmpty(), "validator descends into nested checks");

    std::printf("TUTORIAL TUTORIAL STEPS %s (%d failures)\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
