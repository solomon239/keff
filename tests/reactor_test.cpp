#include <QApplication>
#include <QDir>
#include <cstdio>
#include <cmath>

#include "app/ReactorPage.h"
#include "app/Theme.h"
#include "model/ReactorKinetics.h"

using namespace keff;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); ++failures; } } while (0)

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    theme::apply(app);
    {
        ReactorKinetics k;
        const double p0 = k.state().power;
        for (int i = 0; i < 400; ++i) k.step(0.05);
        CHECK(std::fabs(k.state().power - p0) < 0.01);
        k.setRodTarget(0.15);
        for (int i = 0; i < 1200; ++i) k.step(0.05);
        CHECK(k.state().power > 0.85);
        CHECK(!k.state().tripped);
        k.setRodTarget(0.5);
        for (int i = 0; i < 1200; ++i) k.step(0.05);
        CHECK(k.state().power < 0.15);
        k.scram();
        for (int i = 0; i < 200; ++i) k.step(0.05);
        CHECK(k.state().rodInsertion > 0.999);
    }
    ReactorPage page;
    page.resize(1440, 820);
    page.show();
    page.startTour();
    CHECK(page.tourActive());
    const int steps = reactorTour().size();
    QString out = qEnvironmentVariable("REACTOR_SHOTS", QStringLiteral("/tmp/reactor_shots"));
    QDir().mkpath(out);
    for (int i = 0; i < steps; ++i) {
        page.goToStep(i);
        const auto& st = reactorTour()[i];
        if (st.kind == TourKind::WithdrawRods) page.kinetics().setRodTarget(0.12);
        if (st.kind == TourKind::InsertRods) page.kinetics().setRodTarget(0.6);
        for (int f = 0; f < 90; ++f) {
            page.advance(0.1);
            QCoreApplication::processEvents();
        }
        page.view()->renderNow();
        QCoreApplication::processEvents();
        if (i == 0 || i == 1 || i == 5 || i == 8 || i == 13 || i == 14 || i == 15 || i == steps - 1) page.grab().save(QStringLiteral("%1/step_%2.png").arg(out).arg(i, 2, 10, QLatin1Char('0')));
    }
    page.endTour();
    CHECK(!page.tourActive());
    page.selectPart(ReactorPart::SteamGenerator);
    for (int f = 0; f < 40; ++f) QCoreApplication::processEvents();
    page.view()->renderNow();
    page.grab().save(out + QStringLiteral("/free.png"));
    const float yaws[3] = {0.9f, 1.7f, 2.3f};
    const ReactorPart parts[3] = {ReactorPart::ContainmentVessel, ReactorPart::ReactorPool, ReactorPart::PressureVessel};
    for (int k = 0; k < 3; ++k) {
        page.view()->camera().yaw = yaws[k];
        page.view()->camera().pitch = 0.25f;
        page.view()->camera().distance = 60.0f;
        page.view()->camera().target.setZ(12.8f);
        page.selectPart(parts[k]);
        for (int f = 0; f < 120; ++f) QCoreApplication::processEvents();
        page.view()->camera().yaw = yaws[k] + 0.01f;
        page.view()->camera().distance = 60.0f;
        page.view()->camera().target.setZ(12.8f);
        page.view()->renderNow();
        for (int f = 0; f < 10; ++f) QCoreApplication::processEvents();
        page.grab().save(out + QStringLiteral("/rot_%1.png").arg(k));
    }
    std::printf(failures ? "reactor_test FAILED\n" : "reactor_test passed\n");
    return failures ? 1 : 0;
}
