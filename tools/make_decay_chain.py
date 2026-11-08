import sys
import xml.etree.ElementTree as ET

PARENTS = """H3 C14 Na22 Na24 Al26 P32 Cl36 K40 Ar41 Sc46 Cr51 Mn54 Mn56 Fe55 Fe59 Co57 Co58 Co60 Ni63 Zn65 Ga67 Ga68 Ge68 Kr85 Sr89 Sr90 Y90 Zr95 Nb95 Mo99 Tc99m Ru106 Rh106 Ag110m Cd109 In111 In114m Sn113 Sb124 Sb125 Te132 I123 I125 I129 I131 I133 Xe133 Xe135 Cs134 Cs137 Ba133 Ba140 La140 Ce141 Ce144 Pr144 Pm147 Sm151 Eu152 Eu154 Eu155 Gd153 Tm170 Yb169 Lu177 Ta182 W187 Re186 Ir192 Au198 Hg203 Tl201 Pb210 Bi207 Po210 Ra223 Ra224 Ra226 Rn222 Ac225 Th227 Th228 Th229 Th230 Th232 Th234 Pa233 U232 U233 U234 U235 U236 U238 Np237 Np239 Pu236 Pu238 Pu239 Pu240 Pu241 Pu242 Am241 Am242m Am243 Cm242 Cm244 Cm245 Cm246 Bk249 Cf249 Cf250 Cf252 F18 N13 O15 C11 Be7 Be10""".split()

KEEP = ("photon", "neutron", "alpha")


def main(src, dst):
    root = ET.parse(src).getroot()
    nuclides = {n.get("name"): n for n in root.findall("nuclide")}
    wanted = set()
    stack = [p for p in PARENTS if p in nuclides]
    while stack:
        name = stack.pop()
        if name in wanted or name not in nuclides:
            continue
        wanted.add(name)
        for d in nuclides[name].findall("decay"):
            stack.append(d.get("target"))
    out = ET.Element("depletion_chain")
    for name in sorted(wanted):
        n = nuclides[name]
        attrs = {k: v for k, v in n.attrib.items() if k in ("name", "half_life", "decay_energy")}
        e = ET.SubElement(out, "nuclide", attrs)
        for d in n.findall("decay"):
            ET.SubElement(e, "decay", d.attrib)
        for s in n.findall("source"):
            params = s.find("parameters")
            if s.get("particle") in KEEP and params is not None and (params.text or "").strip():
                e.append(s)
    ET.indent(out)
    ET.ElementTree(out).write(dst, encoding="utf-8", xml_declaration=True)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
