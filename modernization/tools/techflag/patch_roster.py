import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import re
p = (_SUN_DEV.replace("/", "\\") + '\\OpenTS-src\\code\\scenario.cpp')
raw = open(p, 'rb').read()
crlf = b'\r\n' in raw
s = raw.decode('latin-1').replace('\r\n', '\n')

old_start = "\t\tint deployed_value = 0;\n\n\t\t/*\n\t\t**\tPlace objects; loop through all unit in this category\n\t\t*/\n\t\twhile (deployed_value < max_value) {\n"
a = s.index(old_start)
b = s.index("\t\t\t\tif (!hptr->Is_Human_Player()) {", a)
end_marker = "\t\t\t}\n\t\t}\n\t}\n"
e = s.index(end_marker, b) + len("\t\t\t}\n\t\t}\n")   # through the close of the while loop
old = s[a:e]

new = '''\t\t/*
\t\t**\\tStarting armies are not a lottery: the roster is drawn once per side, from a shuffled bag
\t\t**\\tso no type repeats until every type has appeared, and each player of that side then
\t\t**\\tstarts with exactly that roster.
\t\t*/
\t\tint side = hptr->Class->HeapID;
\t\tDynamicVectorClass<TechnoTypeClass const *> local_roster;
\t\tDynamicVectorClass<TechnoTypeClass const *> & roster = (side >= 0 && side < MAX_ROSTERS) ? rosters[side] : local_roster;
\t\tif (side < 0 || side >= MAX_ROSTERS || !roster_built[side]) {
\t\t\tDynamicVectorClass<TechnoTypeClass const *> unit_bag;
\t\t\tDynamicVectorClass<TechnoTypeClass const *> inf_bag;
\t\t\tint drawn_value = 0;
\t\t\twhile (drawn_value < max_value) {
\t\t\t\tTechnoTypeClass const * pick = NULL;
\t\t\t\tif (drawn_value < (max_value * 2) / 3 && units.Count() > 0) {
\t\t\t\t\tif (unit_bag.Count() == 0) {
\t\t\t\t\t\tfor (int k = 0; k < units.Count(); k++) unit_bag.Add(units[k]);
\t\t\t\t\t}
\t\t\t\t\tint at = Random_Pick(0, unit_bag.Count() - 1);
\t\t\t\t\tpick = unit_bag[at];
\t\t\t\t\tunit_bag.Delete_Index(at);
\t\t\t\t} else if (infantry.Count() > 0) {
\t\t\t\t\tif (inf_bag.Count() == 0) {
\t\t\t\t\t\tfor (int k = 0; k < infantry.Count(); k++) inf_bag.Add(infantry[k]);
\t\t\t\t\t}
\t\t\t\t\tint at = Random_Pick(0, inf_bag.Count() - 1);
\t\t\t\t\tpick = inf_bag[at];
\t\t\t\t\tinf_bag.Delete_Index(at);
\t\t\t\t}
\t\t\t\tif (pick == NULL) {
\t\t\t\t\tDebugString("House %s has nothing left to draw\\n", (char const *)hptr->Class->IniName);
\t\t\t\t\tbreak;
\t\t\t\t}
\t\t\t\troster.Add(pick);
\t\t\t\tdrawn_value += pick->Raw_Cost();
\t\t\t}
\t\t\tif (side >= 0 && side < MAX_ROSTERS) roster_built[side] = true;
\t\t}

\t\t/*
\t\t**\\tPlace the roster; Unlimbo calls Enter_Idle_Mode(), which assigns HUNT, so the mission is
\t\t**\\toverridden with Set_Mission().
\t\t*/
\t\tfor (int r = 0; r < roster.Count(); r++) {
\t\t\tTechnoTypeClass const * tech = roster[r];
\t\t\t{
\t\t\t\tObjectClass * obj = tech->Create_One_Of(hptr);
\t\t\t\tTechnoClass * tobj = Dynamic_Cast<TechnoClass *>(obj);

\t\t\t\tif (!Scan_Place_Object(obj, centroid, MIN_PLACEMENT_DISTANCE, MAX_PLACEMENT_DISTANCE)) {
\t\t\t\t\tdelete obj;
\t\t\t\t} else {
\t\t\t\t\tDebugString("House %s deployed object %s\\n", (char const *)hptr->Class->IniName, (char const *)tech->IniName);

\t\t\t\t\tif (Scen->Special.IsInitialVeteran) {
\t\t\t\t\t\ttobj->Veterancy.Set_Elite(true);
\t\t\t\t\t}

\t\t\t\t\tif (!hptr->Is_Human_Player()) {
\t\t\t\t\t\ttobj->Set_Mission(MISSION_GUARD_AREA);
\t\t\t\t\t} else {
\t\t\t\t\t\ttobj->Set_Mission(MISSION_GUARD);
\t\t\t\t\t}
\t\t\t\t}
\t\t\t}
\t\t}
'''
new = new.replace('**\\t', '**\t')
s = s[:a] + new + s[e:]

decl_anchor = "\tDynamicVectorClass<Cell> homes;\n"
assert decl_anchor in s
s = s.replace(decl_anchor, decl_anchor + "\n\tconstexpr int MAX_ROSTERS = 32;\n\tDynamicVectorClass<TechnoTypeClass const *> rosters[MAX_ROSTERS];\n\tbool roster_built[MAX_ROSTERS] = {};\n", 1)

out = s.replace('\n', '\r\n') if crlf else s
open(p, 'wb').write(out.encode('latin-1'))
print('patched; removed', old.count('\n'), 'lines; crlf', crlf)
