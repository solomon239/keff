#include "app/ReactorContent.h"

namespace keff {

namespace {

QString s(const char* text) { return QString::fromUtf8(text); }

QList<ReactorPartInfo> buildInfo() {
    QList<ReactorPartInfo> list;
    list.append({ReactorPart::ReactorCore, s("Reactor core"),
        s("Region of the pressure vessel in which the fission chain reaction is sustained and heat is generated."),
        s("The core contains the fuel assemblies in a compact lattice and is the sole source of thermal power in the primary system. Fission of uranium-235 releases approximately 200 MeV per event, of which the greater part is deposited as heat in the fuel and is removed by the circulating primary coolant."),
        s("Light water serves simultaneously as coolant and as neutron moderator. Fast fission neutrons are slowed by elastic scattering on hydrogen nuclei to thermal energies, at which the fission cross section of uranium-235 is highest. The effective multiplication factor k-eff expresses the ratio of neutrons produced in one generation to those lost in the preceding one; steady operation corresponds to k-eff = 1."),
        {{s("Active height"), s("approximately 2 m (generic integral design)")}, {s("Coolant pressure"), s("approximately 12.7 MPa")}, {s("Moderator"), s("light water")}, {s("Assemblies shown"), s("21, in a stepped square array")}},
        3.4f, 15.0f});
    list.append({ReactorPart::FuelAssembly, s("Fuel assembly"),
        s("Square array of sealed fuel rods, held in position by spacer grids and end fittings."),
        s("The assembly positions the fuel rods at a fixed pitch, provides flow channels for the coolant and incorporates guide tubes that admit the control rods. Each rod consists of sintered uranium dioxide pellets enclosed in a zirconium-alloy cladding tube."),
        s("The ceramic pellets retain the majority of the fission products. The cladding forms the first of several barriers against their release and transfers heat to the coolant by forced and natural convection. Fuel enrichment is below 5 % uranium-235, and the fuel is replaced in batches at refuelling outages."),
        {{s("Fuel material"), s("UO2 pellets, less than 5 wt% U-235")}, {s("Cladding"), s("zirconium alloy")}, {s("Linear heat rate"), s("order of 10 to 20 kW/m")}},
        3.4f, 12.0f});
    list.append({ReactorPart::NeutronReflector, s("Neutron reflector"),
        s("Dense annular structure surrounding the core that returns escaping neutrons to the fuel."),
        s("Neutrons that leave the core are scattered back into it by the reflector material. This reduces neutron leakage, increases k-eff, flattens the radial power distribution and lowers the neutron fluence received by the pressure vessel wall."),
        s("The reflector is a steel baffle assembly cooled by the primary coolant. Reduced fluence at the vessel wall limits radiation embrittlement of the vessel steel and thereby extends the permissible service life of the vessel."),
        {{s("Material"), s("stainless steel with coolant passages")}, {s("Position"), s("annulus around the active core height")}},
        3.4f, 14.0f});
    list.append({ReactorPart::ControlRods, s("Control rods"),
        s("Neutron-absorbing rods whose axial position sets the reactivity, and hence the power, of the core."),
        s("Control rods contain a strong neutron absorber such as boron carbide or a silver-indium-cadmium alloy. Insertion into the guide tubes of the fuel assemblies removes neutrons from the chain reaction and reduces k-eff; withdrawal raises it. Rod position is the principal means of adjusting reactor power."),
        s("A control rod drive mechanism holds the rods above the core against gravity. On loss of electrical supply or on a trip signal the rods are released and fall into the core, which shuts down the chain reaction within seconds (reactor trip or SCRAM). In this model the rod position determines the reactivity according to an integral rod worth curve, and the resulting power follows from point-reactor kinetics with delayed neutrons and temperature feedback."),
        {{s("Absorber"), s("B4C or Ag-In-Cd")}, {s("Rods shown"), s("9, moved as one bank")}, {s("Overpower trip"), s("120 % of rated power")}},
        9.0f, 26.0f});
    list.append({ReactorPart::Riser, s("Riser"),
        s("Central cylindrical shroud through which heated coolant rises from the core to the upper plenum."),
        s("The riser channels the primary coolant leaving the core upward and separates the hot ascending flow from the cooler descending flow in the surrounding annulus. It also provides the guide structure for the control rod drive shafts."),
        s("Circulation is driven by buoyancy. Coolant heated in the core has a lower density than the coolant cooled in the steam generator, and the resulting hydrostatic pressure difference sustains a natural circulation loop without reactor coolant pumps. The height of the riser increases the driving head."),
        {{s("Driving force"), s("density difference between riser and downcomer")}, {s("Pumps"), s("none")}},
        10.0f, 26.0f});
    list.append({ReactorPart::SteamGenerator, s("Steam generator"),
        s("Heat-exchange assembly that transfers heat from the primary coolant to the secondary water and produces steam."),
        s("The steam generator consists of a feedwater plenum, a steam plenum and the tube bundle connecting them. Primary coolant flows over the outside of the tubes while secondary water flows inside them, so the two fluid circuits remain separate."),
        s("Feedwater enters the lower plenum, rises through the tubes in counter-current flow to the primary coolant, is heated to saturation, evaporated and superheated, and leaves through the upper plenum as dry steam. Because the unit is located inside the pressure vessel, no large external primary-system piping is required."),
        {{s("Configuration"), s("once-through, integral with vessel")}, {s("Secondary side"), s("inside tubes, upward flow")}, {s("Primary side"), s("outside tubes, downward flow")}},
        9.2f, 26.0f});
    list.append({ReactorPart::TubeBundle, s("Heat-exchange tube bundle"),
        s("Array of thin-walled tubes across which the primary coolant transfers its heat to the secondary water."),
        s("The tube wall is the heat-transfer surface and, at the same time, the boundary between the radioactive primary coolant and the non-radioactive secondary water. A large number of small-diameter tubes provides the required surface area within a limited volume."),
        s("Tubes are manufactured from a nickel-chromium-iron alloy with high resistance to stress corrosion cracking. Tube integrity is verified by periodic eddy-current inspection; a tube leak would permit primary coolant to enter the secondary circuit, which is monitored by radiation detectors in the steam and condenser systems."),
        {{s("Material"), s("nickel-chromium-iron alloy")}, {s("Tubes shown"), s("72")}, {s("Inspection"), s("eddy current testing")}},
        9.2f, 20.0f});
    list.append({ReactorPart::FeedwaterLine, s("Feedwater line"),
        s("Pipe delivering preheated water from the condensate and feedwater system to the steam generator."),
        s("The feedwater line supplies the secondary circuit with the water mass flow rate required to replace the steam removed. The flow is regulated by control valves according to the steam demand and the water level or outlet superheat of the steam generator."),
        s("Water is supplied at approximately 150 to 230 degrees Celsius, depending on the design, after passing through the condenser, condensate pumps and feedwater heaters. It enters the lower plenum of the steam generator, where it begins to absorb heat from the primary coolant."),
        {{s("Medium"), s("demineralised water")}, {s("Entry point"), s("lower steam generator plenum")}},
        22.0f, 40.0f});
    list.append({ReactorPart::SteamLine, s("Steam line"),
        s("Pipe conducting steam from the steam generator to the turbine-generator."),
        s("The steam line carries the superheated steam produced in the steam generator to the turbine, where its thermal energy is converted to mechanical work and then to electrical energy in the generator."),
        s("Steam pressure is typically between 3 and 7 MPa. Isolation valves in the line close automatically on a protection signal, which limits the loss of secondary inventory and the transfer of heat from the steam generator. After expansion in the turbine the steam is condensed and returned as feedwater."),
        {{s("Steam pressure"), s("approximately 3 to 7 MPa")}, {s("Destination"), s("high-pressure turbine")}},
        24.0f, 38.0f});
    list.append({ReactorPart::Pressurizer, s("Pressurizer"),
        s("Steam volume at the top of the pressure vessel that regulates the pressure of the primary system."),
        s("The primary coolant is held at a pressure above its saturation pressure at core outlet temperature, which suppresses bulk boiling in the core. The pressurizer maintains this pressure and absorbs volume changes of the coolant caused by temperature transients."),
        s("Electrical heaters generate additional steam to raise the pressure; spray of cooler water condenses steam to lower it. At the nominal pressure of approximately 12.7 MPa, the saturation temperature is approximately 328 degrees Celsius. In the integral design, the pressurizer is formed by the upper head of the reactor pressure vessel."),
        {{s("Pressure"), s("approximately 12.7 MPa")}, {s("Saturation temperature"), s("approximately 328 degrees Celsius")}, {s("Actuators"), s("heaters and spray")}},
        16.5f, 20.0f});
    list.append({ReactorPart::PressureVessel, s("Reactor pressure vessel"),
        s("Primary pressure boundary enclosing the core, riser, steam generator and pressurizer."),
        s("The pressure vessel retains the primary coolant at operating pressure and supports the internal structures. Combining the core, steam generator and pressurizer in a single vessel removes large external primary pipes, and with them the large-break loss-of-coolant accident."),
        s("The vessel is fabricated from low-alloy ferritic steel with a stainless steel cladding on all surfaces wetted by the coolant. Material surveillance specimens, positioned near the core, are withdrawn at intervals to verify that irradiation embrittlement remains within the design limits."),
        {{s("Material"), s("low-alloy steel, stainless steel cladding")}, {s("Operating pressure"), s("approximately 12.7 MPa")}, {s("Configuration"), s("integral")}},
        10.0f, 44.0f});
    list.append({ReactorPart::ContainmentVessel, s("Containment vessel"),
        s("Steel enclosure around the reactor pressure vessel forming the final barrier to the release of radioactive material."),
        s("The containment vessel confines any coolant or fission products released from the primary system and protects the pressure vessel against external events. It is the third barrier after the fuel cladding and the primary pressure boundary."),
        s("The space between the containment and the pressure vessel is evacuated during operation, which thermally insulates the primary system. After a loss of coolant, steam discharged from the reactor vessel condenses on the inner wall of the containment, which transfers decay heat to the surrounding water pool by conduction and natural convection. No pumps or external electrical supply are required."),
        {{s("Material"), s("steel")}, {s("Annulus"), s("evacuated during operation")}, {s("Decay heat removal"), s("passive, to water pool")}},
        11.0f, 46.0f});
    list.append({ReactorPart::ReactorPool, s("Reactor pool"),
        s("Large water-filled basin in which the containment vessel is fully submerged."),
        s("The pool is the ultimate heat sink of the plant. During normal operation it holds the reactor module at a stable temperature; after a shutdown or an accident it absorbs the decay heat that the containment vessel transfers through its wall. The water layer above the module also provides radiation shielding for personnel on the operating floor."),
        s("Decay heat is conducted through the steel wall of the containment vessel into the pool water, which heats up and, over a period of days, loses water by evaporation. No pumps, no electrical supply and no operator action are required for this function, and the water inventory is sufficient to cover the containment vessel throughout. The pool is lined with stainless steel to prevent leakage and to keep the water clean."),
        {{s("Water"), s("demineralised")}, {s("Heat removal"), s("passive, conduction and evaporation")}, {s("Lining"), s("stainless steel")}, {s("Additional function"), s("radiation shielding above the module")}},
        12.0f, 54.0f});
    list.append({ReactorPart::ReactorBuilding, s("Reactor building"),
        s("Reinforced-concrete structure that houses the reactor pool, the reactor module and the handling equipment."),
        s("The building forms the walls and floor of the pool, provides biological shielding, and protects the reactor module against external hazards such as earthquakes, severe weather and aircraft impact. It is the outermost physical protection of the nuclear island."),
        s("The thick reinforced-concrete walls and base slab are designed for seismic loads and for the hydrostatic load of the pool. The operating floor at the top carries the crane and the service platform used to lift the module, to handle fuel and to inspect the closure head. Large parts of the structure are normally located below ground level, which further increases the protection and the shielding."),
        {{s("Material"), s("reinforced concrete with steel lining")}, {s("Design loads"), s("seismic, hydrostatic and external impact")}, {s("Operating floor"), s("crane and service platform")}},
        12.0f, 58.0f});
    return list;
}

QList<ReactorTourStep> buildTour() {
    QList<ReactorTourStep> t;
    t.append({s("Integral pressurized water reactor"),
        s("This model shows an integral pressurized water reactor (iPWR) in cutaway section. In this configuration the reactor core, the steam generator and the pressurizer are located inside one reactor pressure vessel, which in turn is housed in a steel containment vessel.\n\nThe components are introduced in the order of the heat-transfer path, from the fuel to the turbine. Select Next to proceed. The model can be rotated by dragging and zoomed with the mouse wheel at any time, and the name of a component is shown when the pointer is placed over it."),
        ReactorPart::None, TourKind::Information, QString()});
    auto add = [&](ReactorPart p, const QString& title, const QString& body) {
        t.append({title, body, p, TourKind::Information, QString()});
    };
    add(ReactorPart::ReactorCore, s("1. Reactor core"),
        s("Heat is generated in the reactor core at the bottom of the pressure vessel. Fission of uranium-235 releases approximately 200 MeV per event, mostly as heat in the fuel. Light water cools the fuel and, at the same time, slows the neutrons to thermal energies, at which further fission is most probable."));
    add(ReactorPart::FuelAssembly, s("2. Fuel assembly"),
        s("Each fuel assembly is a square array of sealed rods containing uranium dioxide pellets with an enrichment below 5 % uranium-235, enclosed in zirconium-alloy cladding. The cladding is the first barrier against the release of fission products. Spacer grids hold the rods at a fixed pitch and guide tubes admit the control rods."));
    add(ReactorPart::NeutronReflector, s("3. Neutron reflector"),
        s("The reflector surrounds the active core and scatters escaping neutrons back into it. This reduces neutron leakage, flattens the radial power distribution and lowers the neutron fluence on the vessel wall, which extends the service life of the vessel."));
    add(ReactorPart::ControlRods, s("4. Control rods"),
        s("Control rods contain a strong neutron absorber. Inserting them into the core lowers the multiplication factor and reduces power; withdrawing them raises it. The rods are suspended from drive mechanisms and fall into the core by gravity on a trip signal. Their position is the control input for the exercise at the end of this guide."));
    add(ReactorPart::Riser, s("5. Riser and natural circulation"),
        s("Coolant heated in the core rises through the central riser, flows over its top edge and descends in the surrounding annulus, where it is cooled by the steam generator. The density difference between the two columns drives the flow. No reactor coolant pumps are required."));
    add(ReactorPart::SteamGenerator, s("6. Steam generator"),
        s("The steam generator transfers heat from the primary coolant to the secondary water. Feedwater enters the lower plenum, flows upward through the tubes while evaporating, and leaves through the upper plenum as superheated steam. Primary and secondary fluids never mix."));
    add(ReactorPart::TubeBundle, s("7. Heat-exchange tube bundle"),
        s("The tube bundle provides the heat-transfer surface. The tube wall separates the radioactive primary coolant, on the outside of the tubes, from the secondary water inside them. A large number of thin-walled tubes provides the required surface area within the limited volume of the vessel."));
    add(ReactorPart::FeedwaterLine, s("8. Feedwater line"),
        s("The feedwater line returns condensed and preheated water from the turbine plant to the lower plenum of the steam generator. The flow is regulated to match the steam demand."));
    add(ReactorPart::SteamLine, s("9. Steam line"),
        s("The steam line conducts superheated steam from the upper plenum to the turbine-generator, where its energy is converted to electricity. Isolation valves close the line automatically on a protection signal."));
    add(ReactorPart::Pressurizer, s("10. Pressurizer"),
        s("The steam volume at the top of the vessel keeps the primary system at approximately 12.7 MPa, which prevents bulk boiling in the core at a coolant temperature of about 300 degrees Celsius. Heaters raise the pressure and spray lowers it."));
    add(ReactorPart::PressureVessel, s("11. Reactor pressure vessel"),
        s("The pressure vessel forms the primary pressure boundary. Because the core, steam generator and pressurizer share one vessel, large external primary pipes are eliminated, and with them the large-break loss-of-coolant accident."));
    add(ReactorPart::ContainmentVessel, s("12. Containment vessel"),
        s("The containment vessel is the final barrier against the release of radioactive material. After a loss of coolant, steam condenses on its inner wall and decay heat is transferred to the surrounding water pool passively."));
    add(ReactorPart::ReactorPool, s("13. Reactor pool"),
        s("The entire containment vessel is submerged in a pool of water. The pool is the ultimate heat sink: heat from the vessel wall is conducted into the water without pumps or electrical supply, and the water above the module shields the operating floor."));
    add(ReactorPart::ReactorBuilding, s("14. Reactor building"),
        s("The reinforced-concrete reactor building forms the pool and protects the reactor module against external hazards. Its operating floor carries the crane and the service platform shown at the top of the model."));
    t.append({s("Power meter and reactivity"),
        s("The panel on the left indicates the reactor power as a percentage of rated thermal power. It is computed from the point-reactor kinetics equations with six delayed-neutron groups and a negative temperature coefficient. The reactivity rho, the multiplication factor k-eff and the reactor period are displayed beside the gauge.\n\nPower is stable when rho = 0. A positive reactivity raises power, a negative reactivity lowers it, and the rise in coolant temperature provides negative feedback that limits the final power."),
        ReactorPart::ControlRods, TourKind::Information, QString()});
    t.append({s("Exercise 1: withdraw the control rods"),
        s("The control rod controls are now enabled. Withdrawing the rods adds positive reactivity, k-eff rises above 1 and the power increases until temperature feedback restores rho to zero."),
        ReactorPart::ControlRods, TourKind::WithdrawRods,
        s("Move the control rod position slider, or drag the rods in the model, to raise the reactor power above 85 % of rated power.")});
    t.append({s("Exercise 2: insert the control rods"),
        s("Inserting the rods adds negative reactivity. Power does not fall to zero instantly, because the delayed neutrons and the decay of their precursors sustain a slowly decreasing fission rate."),
        ReactorPart::ControlRods, TourKind::InsertRods,
        s("Lower the control rods to reduce the reactor power below 25 % of rated power.")});
    t.append({s("Guided sequence complete"),
        s("All controls are now available. The control rods can be positioned with the slider, with the arrow keys or by dragging them in the model. The SCRAM button inserts all rods at the trip speed, and an overpower trip actuates at 120 % of rated power.\n\nHover over a component to display its name, and select it in the model or in the component list to display its function, operating principle and typical design data."),
        ReactorPart::None, TourKind::Complete, QString()});
    return t;
}

}

const QList<ReactorPartInfo>& reactorPartInfo() {
    static const QList<ReactorPartInfo> list = buildInfo();
    return list;
}

const ReactorPartInfo& reactorPartInfo(ReactorPart part) {
    const auto& list = reactorPartInfo();
    for (const auto& i : list)
        if (i.part == part) return i;
    return list.first();
}

const QList<ReactorTourStep>& reactorTour() {
    static const QList<ReactorTourStep> t = buildTour();
    return t;
}

QString reactorModelDescription() {
    return s("Integral pressurized water reactor, cutaway view");
}

}
