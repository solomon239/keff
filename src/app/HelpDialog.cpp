#include "app/HelpDialog.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QVBoxLayout>

namespace keff {

QVector<HelpTopic> HelpDialog::topics() {
    return {
        {QStringLiteral("Steady State mode"),
         QStringLiteral("<h3>Steady State (fixed source)</h3>"
                        "<p>Follows particles emitted by the defined sources from emission to absorption or escape. Nothing is time dependent and no fission chain is iterated; "
                        "fission in the model is treated as an ordinary neutron-multiplying reaction on each history. The result is a set of mesh results per source particle.</p>"
                        "<p>Typical applications are shielding, dose evaluation, activation-type flux maps and photon transport. Define at least one source and one result under <b>Setup</b>. "
                        "Result values are per source particle; tick <i>Multiply by the source intensity</i> in the results viewer to obtain per-second values when the source has an intensity.</p>"
                        "<p>The statistical error of each voxel is the standard deviation of the mean over batches. Voxels with a relative error above approximately 10 % are statistically unreliable.</p>")},
        {QStringLiteral("Moving parts in eigenvalue runs"),
         QStringLiteral("<h3>Eigenvalue with moving parts</h3><p>When a body or group has a motion, an Eigenvalue run is quasi-static: the geometry is frozen at the middle of each time step and a full k-effective calculation is made there. The result is one k-effective per time step, shown as k against time. Motions are supported on top-level bodies and groups.</p>")},
        {QStringLiteral("Ions and large-angle scattering"),
         QStringLiteral("<h3>Protons, alpha particles and heavy ions</h3><p>Select <b>Transport protons, alpha particles and heavy ions</b> to follow charged ions with stopping power, energy-loss straggling and multiple Coulomb scattering. <b>Large-angle Coulomb scattering of ions (Rutherford)</b> adds single scattering from nuclei: hard collisions are sampled one at a time from the screened Rutherford cross section with two-body kinematics and nuclear recoil, and the soft collisions below the cut stay in the multiple-scattering width. The model comprises electromagnetic scattering only and applies to Steady State and Transient runs.</p>")},
        {QStringLiteral("Variance reduction"),
         QStringLiteral("<h3>Variance reduction</h3><p><b>Source biasing</b> sends a chosen fraction of source particles into a cone and corrects their weights; it works for photons and neutrons. <b>Weight windows</b> split and roulette particles using bounds rebuilt during the run from the flux of neutrons or photons; they cost much more per history. <b>Survival biasing</b> acts on neutrons only. The efficiency of a method is evaluated by the figure of merit 1 / (R<sup>2</sup> T), where R is the relative error and T the run time; the mean value must remain unchanged.</p>")},
        {QStringLiteral("Tutorials"),
         QStringLiteral("<h3>Tutorials</h3><p><b>Help, Tutorials</b> opens a list grouped by audience. A tutorial is displayed in a panel beside the active project. Each step states the action, its rationale and a hint, and is marked as completed when the program detects the required change. <b>Show me where</b> highlights the relevant control, and <b>Open the finished model</b> opens a completed copy in a new tab. The project remains editable while a tutorial is open.</p>")},
        {QStringLiteral("Eigenvalue mode"),
         QStringLiteral("<h3>Eigenvalue (criticality)</h3>"
                        "<p>Runs a power iteration. Each batch starts from the fission sites banked in the previous batch; the first <i>inactive</i> batches converge the fission source "
                        "and are discarded from the estimates. k-effective is reported as the combined estimator of the collision, absorption and track-length estimates, with its standard deviation.</p>"
                        "<p>Check the Shannon entropy plot: it should be flat over the active batches. A drifting entropy means the source has not converged and more inactive batches are needed. "
                        "No external source is required.</p>")},
        {QStringLiteral("Transient mode"),
         QStringLiteral("<h3>Transient (time dependent)</h3>"
                        "<p>Follows particles in time between a start and an end time, with sources that switch on and off and bodies that move along the motions you define. "
                        "Results are binned in the number of time steps set in <b>Run settings</b>, and the playback bar in the Build view shows the geometry at any time.</p>"
                        "<p>Moving parts are available in this mode and, as a quasi-static sequence, in Eigenvalue mode. Select <b>Follow radioactive decay</b> in Setup to allow nuclide-emission sources decay and grow in daughters over time; only photons and neutrons from decay are transported, not alpha or beta particles. The time plot in the results overview integrates each tally over the mesh; "
                        "use the logarithmic axis when the signal falls by several orders of magnitude.</p>")},
        {QStringLiteral("Setup: Simulation type"),
         QStringLiteral("<h3>Simulation type</h3><p>Displays and changes the simulation mode. Geometry and materials are retained when the mode is changed; settings that do not apply to the new mode are hidden or disabled with an explanatory tooltip.</p>")},
        {QStringLiteral("Setup: Run settings"),
         QStringLiteral("<h3>Run settings</h3><p><b>Particles per batch</b> and <b>batches</b> set the statistics: the relative error falls as 1/sqrt(N) with the total number of histories. "
                        "<b>Inactive batches</b> (eigenvalue only) are discarded. <b>Seed</b> makes a run reproducible. Time start, end and steps apply to Transient runs. "
                        "Bremsstrahlung and nuclear-reaction options are enabled only when the model contains a source or reaction that needs them.</p>")},
        {QStringLiteral("Setup: Background material"),
         QStringLiteral("<h3>Background material</h3><p>The material that fills all space not occupied by a body. The default is air. A material of very low density approximates vacuum. "
                        "The background fills the whole world box, which is the model plus a margin of at least 50 cm (or a quarter of its size). Particles that leave the world box are counted as leakage.</p>")},
        {QStringLiteral("Setup: Results to collect"),
         QStringLiteral("<h3>Results to collect</h3><p>Each result is a Cartesian mesh over the bounding box of the model. Choose the quantity (flux, reaction rate, dose and so on), the particle types, "
                        "the mesh resolution and the number of energy groups with their lower and upper energy limits. Higher resolution gives smaller voxels and larger statistical errors for the same number of histories.</p>")},
        {QStringLiteral("Units"),
         QStringLiteral("<h3>Length units</h3><p>The <b>Units</b> list in the Build toolbar sets the unit of every length field, the grid, the selection size label and the results axes: micrometers, millimeters, centimeters, meters or inches. "
                        "The choice is saved in the project. Files always store lengths in centimeters, so changing the unit never changes the geometry, the engine input or existing files. "
                        "Changing the unit can be undone.</p>")},
        {QStringLiteral("Results viewer"),
         QStringLiteral("<h3>Reading results</h3><p>In <b>Maps</b>, click a cell to pin it and read the mean, the standard deviation, the relative error, the voxel position, the particle types and the energy group. "
                        "In <b>3D Cutaway</b>, click a voxel: the voxel under the cursor on the visible surface or the cut face is marked and its value is displayed. "
                        "<i>Show model outlines</i> draws the edges of the model bodies over the data; outlines come from the current model, so they match the results only if the model was not edited after the run.</p>")},
        {QStringLiteral("Interactive reactor model"),
         QStringLiteral("<h3>Interactive reactor model</h3><p>The <b>Interactive Model</b> button on the start page opens a coloured cutaway of an integral pressurized water reactor. A guided sequence introduces each component in the order of the heat-transfer path and concludes with two control rod exercises. <b>Skip tutorial</b> enables all controls immediately.</p><p>The name of a component is displayed when the pointer is placed over it. Components are selected by clicking them in the model or by opening their entries in the component list, which gives the function, operating principle and typical design data. The model is rotated by dragging, zoomed with the mouse wheel and panned with the right mouse button.</p><p>The control rod position is set with the slider, with the arrow keys while the slider is focused, or by dragging the rods in the model. Reactor power follows from point-reactor kinetics with six delayed-neutron groups and a negative temperature coefficient. <b>SCRAM</b> inserts all rods at trip speed; an overpower trip actuates at 120 % of rated power and is cleared with <b>Reset trip</b>.</p>")},
        {QStringLiteral("Nuclear data library"),
         QStringLiteral("<h3>Nuclear data library</h3><p>KEFF reads OpenMC-format HDF5 data selected through <code>cross_sections.xml</code>. <b>Tools, Settings, Inspect Library</b> lists every neutron nuclide with its temperatures, "
                        "every thermal scattering table and every photon element, and marks files that are missing, truncated, not HDF5, or Git LFS placeholders (a short text file standing in for the data).</p>")},
        {QStringLiteral("Logs and crash reports"),
         QStringLiteral("<h3>Logs</h3><p>Each run writes a short run log (settings, library, status, k-effective, warnings) and a crash writes a crash report with a stack trace where the platform provides one. "
                        "Files are stored in the <code>logs</code> subfolder of the application data folder. The path of the report is displayed at the next start after a crash.</p>")},
    };
}

HelpDialog::HelpDialog(QWidget* parent, const QString& initialTopic) : QDialog(parent) {
    setWindowTitle(QStringLiteral("KEFF Help"));
    resize(860, 560);
    auto* root = new QVBoxLayout(this);
    auto* row = new QHBoxLayout;
    list_ = new QListWidget;
    list_->setMaximumWidth(240);
    browser_ = new QTextBrowser;
    browser_->setOpenExternalLinks(true);
    row->addWidget(list_);
    row->addWidget(browser_, 1);
    root->addLayout(row, 1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
    root->addWidget(buttons);
    const QVector<HelpTopic> all = topics();
    for (const HelpTopic& t : all) list_->addItem(t.title);
    connect(list_, &QListWidget::currentRowChanged, this, [this, all](int row) {
        if (row >= 0 && row < all.size()) browser_->setHtml(all[row].html);
    });
    int start = 0;
    for (int i = 0; i < all.size(); ++i)
        if (all[i].title == initialTopic) start = i;
    list_->setCurrentRow(start);
}

}
