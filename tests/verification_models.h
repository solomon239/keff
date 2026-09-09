#pragma once

#include "model/Project.h"

namespace verification {

inline keff::Material atoms(std::initializer_list<std::pair<const char*, double>> parts) {
    keff::Material m;
    m.percentMode = keff::PercentMode::Atom;
    m.densityUnit = keff::DensityUnit::AtomPerBarnCm;
    double total = 0.0;
    for (const auto& p : parts) {
        m.components.append({QString::fromLatin1(p.first), p.second});
        total += p.second;
    }
    m.density = total;
    return m;
}

inline keff::Body solid(keff::Project& p, keff::PrimitiveKind kind, const keff::ParamArray& params, const keff::Vec3& position,
                        const keff::Material& material) {
    keff::Body b;
    b.id = p.newId();
    b.kind = keff::BodyKind::Primitive;
    b.primitive = kind;
    b.params = params;
    b.transform.position = position;
    b.material = material;
    b.name = QStringLiteral("Body %1").arg(b.id);
    return b;
}

inline keff::Project lattice(int nx, int ny, int nz, long long particles, int batches, int inactive) {
    using namespace keff;
    Project p;
    p.title = "Lattice";
    p.mode = SimMode::Eigenvalue;
    p.background = atoms({{"H1", 0.0668}, {"O16", 0.0334}});
    p.settings.particlesPerBatch = particles;
    p.settings.batches = batches;
    p.settings.inactiveBatches = inactive;
    p.settings.seed = 7;
    const Material fuel = atoms({{"U235", 0.0019}, {"U238", 0.045}});
    const double pitch = 2.0, height = 3.0, step = 3.2;
    for (int i = 0; i < nx; ++i)
        for (int j = 0; j < ny; ++j)
            for (int k = 0; k < nz; ++k)
                p.bodies.push_back(solid(p, PrimitiveKind::Cylinder, {0.6, height, 0, 0},
                                         {(i - 0.5 * (nx - 1)) * pitch, (j - 0.5 * (ny - 1)) * pitch, k * step}, fuel));
    TallyDef t;
    t.name = "flux";
    t.score = "flux";
    t.particles = QStringList{QStringLiteral("Neutron")};
    t.resolution = 10;
    p.tallies.append(t);
    return p;
}

inline keff::Project godiva(long long particles, int batches, int inactive) {
    using namespace keff;
    Project p;
    p.title = "Godiva";
    p.mode = SimMode::Eigenvalue;
    p.background = atoms({{"H1", 1e-12}});
    p.settings.particlesPerBatch = particles;
    p.settings.batches = batches;
    p.settings.inactiveBatches = inactive;
    p.settings.seed = 7;
    p.bodies.push_back(solid(p, PrimitiveKind::Sphere, {8.7407, 0, 0, 0}, {0, 0, -8.7407},
                             atoms({{"U234", 0.000492}, {"U235", 0.045}, {"U238", 0.002498}})));
    return p;
}

}
