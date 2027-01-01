# Tiberian Sun Definitive Edition: Changes from 26.12.16 to 26.12.21a

Detailed list of new features, artwork, rules, options, performance improvements and fixes added from 26.12.17 through 26.12.21a (everything after 26.12.16). Features changed across multiple versions are described once as they work in 26.12.21a, and new skirmish, LAN and online lobbies run Definitive rules unless noted otherwise.

## Highlights

- Real-time 3D models replace 2D sprites for buildings, vehicles, aircraft, bridges, tunnels, Tiberium, veins, plants, wildlife, crates and props, while Classic 1999 visual mode is retired. (26.12.20–26.12.21a)
- Three new theatres join skirmish, multiplayer and random maps: Pacific Northwest rainforests, Tokyo Blue-Zone cities and Badlands canyons with flash-flood washes. (26.12.20)
- New Definitive structures and units add four-pad GDI and Nod Heliports, Offshore Processing Platforms with Orca Harvesters, OLL War Factories with five First War vehicles, Civilian Helipads, Tech Mech Bays, Mutant Grunts and Forgotten Medics. (26.12.20–26.12.21)
- Definitive movement and combat add flight and ground dynamics, smooth wheeled cornering, convoy spacing, smart reversing, harvester reverse docking and a 360-degree Nod Attack Buggy turret. (26.12.18–26.12.21a)
- Definitive skirmish, multiplayer and Sole Survivor matches open with dropship and Montauk landings, Reinforcements adds Nod, and World Domination Tour expands to 12 theatres with Firestorm installed. (26.12.17)
- A built-in Map Editor on the main menu places units, edits scripts with full undo and plays live battles with single-frame stepping on single-player maps. (26.12.20)
- Visual upgrades add full-resolution zoomed lighting, smooth terrain slopes, interactive water waves, GPU cutscene restoration, rolling explosions, blast ragdolls and burrowing soil trails. (26.12.20–26.12.21a)
- Observer mode tracks up to 16 houses with player comparison and a live activity feed, while players gain taunt, quick-reply and beacon wheels, team credits and a 32-card support power block. (26.12.17–26.12.21a)
- Built-in capture adds clean and area PNG screenshots with clipboard copy, battle MP4 clip recording and an optional instant replay buffer. (26.12.20)
- Multiplayer adds an Invite a Friend picker for Discord, Steam chat and scannable room codes, host packet relaying, sealed local network rooms and stronger launch and sync checks. (26.12.20)
- Audio adds classic music enhancement, live previews in Options, full playlist enforcement across every screen, corrected 22 kHz movie sound speed, native OGG Vorbis soundtrack streaming and automatic audio-device recovery. (26.12.20–26.12.21a)
- Storage and memory optimisations cut the full install size by over 70% (`61.82 GiB` to `18.11 GiB`, public `53.83 GiB` to `15.20 GiB`) and lower 4K video memory use by roughly a third while eliminating first-zoom and campaign-load stalls. (26.12.21a)

## New units, structures and theatres

- **Pacific Northwest theatre**: A new rainforest-coast theatre (`PACIFICNW`) arrives with its own artwork, lighting, weather, soundscape and random maps. Maps in this theatre stay hidden from multiplayer lists and refuse to load if its files are missing. (26.12.20)
- **Pacific Northwest terrain**: Random maps feature dense forests, open seas, sandy and rocky beaches, crossable dry river beds, swamp pools and crystal ground near Tiberium. (26.12.20)
- **Pacific Northwest alpine peaks**: Giant mountain blocks and high glacier massifs rise beyond the playable upper edge on non-symmetric Definitive random maps. (26.12.20)
- **Pacific Northwest creeks**: One to eight wading creeks flow down slopes and cliffs into lakes, seas or swamps alongside extra sandy and rocky beach pieces. (26.12.20)
- **Pacific Northwest natural slopes**: Fallen rock, grey or pale gravel, forest, low plants, landslides and stepped escarpments replace parts of plain cliffs on random maps. (26.12.20)
- **Pacific Northwest curved ramps**: Curved earth and road climbs add sweeping and S-bend routes up cliffs on random maps. (26.12.20)
- **Pacific Northwest collapsible slopes**: Fragile cliff slopes collapse into passable ramps when blasted, alongside new flank openings. (26.12.20)
- **Pacific Northwest coastal roads and walk paths**: Coastal roads run along retaining walls with log and stone creek bridges, while winding dirt paths with furnished clearings replace straight footpaths. (26.12.20)
- **Pacific Northwest arch bridges**: Roughly two-thirds of elevated road bridges on Pacific Northwest random maps rest on weathered concrete arches. (26.12.20)
- **Pacific Northwest suspension bridges**: Eligible longer crossings on Pacific Northwest random maps can generate as two-lane suspension bridges. (26.12.20)
- **Pacific Northwest tunnels**: Four narrow road and railway tunnel mouths join random maps, including lit two-lane concrete and single-lane stone portals. One- and two-lane tunnels now connect pathfinding in every theatre. (26.12.20)
- **Pacific Northwest small towns**: Random maps place small paved towns with houses, shops, motels, filling stations, fire halls, chapels, canneries, sawmills, ranger stations and fire lookouts. (26.12.20)
- **Pacific Northwest farms**: One to three abandoned farms place buildable ploughed fields, cranberry bogs and barns beside random-map roads. (26.12.20)
- **Pacific Northwest harbours**: Small coastal harbours place wharves, floating docks, derelict boats and garrisonable sheds while blocking shipyards on sea walls. (26.12.20)
- **Pacific Northwest logged clearings**: One to four logged forest clearings scatter mud landings, slash piles and derelict logging machines on random maps. (26.12.20)
- **Pacific Northwest traffic signals and crossings**: British Columbia traffic lights, pedestrian half-signals, crosswalks, concrete barrier ends and railway crossing gates regulate road junctions. (26.12.20)
- **Pacific Northwest regional airfields**: Random maps can generate municipal civilian airfields, valley bush strips or barricaded strips. (26.12.20)
- **Tokyo Blue-Zone theatre**: A new inhabited urban theatre (`TOKYO`) features inverted park cities, four-lane left-hand-traffic avenues, electrified commuter railways and elevated monorails. City asphalt forbids construction, so bases grow inside symmetric autumn parks and riverbank strips. (26.12.20; refined 26.12.21)
- **Tokyo airports and ports**: Random Tokyo maps can place large international airports with parked futuristic aircraft and deepwater container and ferry ports lit by tall floodlights. (26.12.20)
- **Tokyo Tiberium quarantine zones**: Tiberium fields on Tokyo maps sit inside concrete containment pads or walled yards with decontamination structures, volcanic-ash patina on nearby buildings and night neon blackouts within five cells. (26.12.20)
- **Tokyo street vehicles**: Seventeen 3D civilian and municipal vehicles populate Tokyo maps, including cars, vans, hover taxis, hover shuttles, police cruisers, fire engines, ambulances and sweepers with working headlights and strobes. (26.12.20)
- **Badlands theatre**: A new arid canyon theatre (`BADLANDS`) adds sandstone arches, painted cliff bands, stepped hills, salt pans, road tunnels, quarry railways, cliff-face Tiberium outcrops and venting hoodoos. (26.12.20)
- **Badlands flash-flood washes**: Seasonal dry washes on Badlands maps flood for 12 seconds during heavy rain after a 3-second warning and damage stranded ground units. Building, deploying and laying mines are forbidden in washes. (26.12.20)
- **Four-pad GDI and Nod Heliports**: Under Definitive rules, both sides can build a 4x4 Heliport (cost 1,600, strength 1,400, requires Radar) with four simultaneous VTOL pads and an Air Raid power. (26.12.20)
- **Offshore Processing Platform**: Under Definitive rules, coastal maps with Tech structures on place neutral Offshore Processing Platforms (strength 1,100, storage 60) in water. Capturing one spawns an autonomous Orca Harvester that harvests on wheels and flies back to unload. (26.12.20)
- **OLL War Factory**: Under Definitive rules, neutral OLL War Factories (strength 1,400, SAM defence) spawn on random maps with Tech structures on. Capturing one speeds up vehicle production and unlocks five First War vehicles. (26.12.20–26.12.21)
- **Heavy Tank and Gurkha RPV**: Capturing an OLL War Factory under Definitive rules unlocks the twin-gun Heavy Tank (cost 1,200, strength 495) and the fast wheeled Gurkha RPV scout (cost 475, sight 8). (26.12.21)
- **M548 Minelayer**: Capturing an OLL War Factory under Definitive rules unlocks the M548 Minelayer (cost 750), carrying eight anti-tank mines that deal 250 damage to hostile ground vehicles. (26.12.21)
- **M923 Supply Truck**: Capturing an OLL War Factory under Definitive rules unlocks the M923 Supply Truck (cost 450). When stationary, it refills mines on friendly and allied minelayers and mine-laying soldiers within three cells. (26.12.21)
- **Mobile Radar Jammer**: Capturing an OLL War Factory under Definitive rules unlocks the Mobile Radar Jammer (cost 950), which hides itself and nearby friendly ground units from enemy radar and Threat Sensors. (26.12.21)
- **Civilian Helipad and First War helicopters**: Under Definitive rules, neutral Civilian Helipads (strength 850) spawn on random maps with Tech structures on and in the Map Editor. Capturing one builds the AH-64D Longbow (1,250), Mi-24D Hind (1,350) and CH-47D Chinook (1,150). (26.12.21)
- **Capturable tech silos**: Under Definitive rules, Civilian Silos (storage 120) and Blue-Tiberium OLL Silos (storage 120) spawn half full beside Tiberium fields. Capturing a silo transfers its stored Tiberium, while destroying one scatters its stock. (26.12.20)
- **Tech Mech Bay**: Under Definitive rules, the neutral capturable Tech Mech Bay (strength 900) replaces legacy gas-station repair placeholders on random maps. (26.12.20)
- **Mutant Grunt**: Under Definitive rules, the Mutant Grunt joins the random Forgotten infantry pool whenever Mutants are trained. It heals in Tiberium and cannot be queued directly on the sidebar. (26.12.20)
- **Forgotten Medic**: Under Definitive rules, capturing a Mutant Hovels alongside a barracks unlocks the Forgotten Medic (cost 600, strength 125). It heals only infantry that heal in Tiberium. (26.12.20)
- **Tiberium wildlife**: Under Definitive rules outside campaigns, Snow, Tokyo and special modes, turning on Lifeforms populates maps with seven wild species bound to water, shores, swamps, waterfalls, cliffs, cities or ion storms. Lifeforms starts off on new custom random maps. (26.12.20)
- **Xenoflora colonies**: Definitive random maps outside Snow and Tokyo plant looping alien flora colonies near Tiberium fields and shores, including glowing blue-Tiberium seeders. Megawealth matches clear these colonies automatically. (26.12.20)

## 3D models and artwork

- **Real-time 3D building renderer**: Structures now render as live 3D models with four damage states, winter variants, night window maps, cast shadows, 3D rubble and 3D upgrade plugs. (26.12.20–26.12.21)
- **Complete 3D structure coverage**: Base structures, the Drop Pod Node, Otani-Lincoln and civilian tech structures, walls, sandbags, rising walls, straight-ramp walls, gates and Tokyo and Pacific Northwest town houses all render in 3D. (26.12.21)
- **3D building assembly and deployment**: Structures build up and sell from their own 3D parts, while MCVs and Mobile War Factories unfold smoothly in 3D. (26.12.21)
- **3D building collapse**: Destroyed 3D structures fracture into up to 24 ragged pieces that collapse, pile and sink with dark interiors and attached upgrades, turrets and flags. (26.12.21)
- **Faction Construction Yards**: Construction Yards show GDI eagle, Nod hexagon or neutral walls that update on capture, and GDI's yard MCV matches the driving GDI MCV's tan-and-grey paint. (26.12.21)
- **Below-ground structure openings**: The Hand of Nod's recessed stairwell and the Nod Tunnel Entrance ramp stay visible below ground level instead of clipping into the terrain. (26.12.21)
- **3D structure lamps and classic cycles**: Building lamps keep true night colours and follow classic 1999 status cycles across pads, barracks, refineries and radars, with warm stairwell lighting under the Hand of Nod. (26.12.21)
- **Consistent building animation speeds**: Dishes, fans, turbines, Tiberium Spike pistons and falling upgrades keep a steady pace at every game speed, and open 3D gates keep their crown visible in the slot. (26.12.21)
- **Construction Yard crane and crate**: GDI, Nod and neutral Construction Yard cranes fetch a steel-carrying crate from the bay, lower and open it on the pad and return it whenever a building is placed. (26.12.21a)
- **Nod Power Plant cooling-tower fans**: Fans inside the Nod Power Plant and Advanced Power Plant cooling towers spin clockwise while powered and run down when power fails. (26.12.21a)
- **Animated building doors, hatches and silos**: GDI Barracks doors open for exiting soldiers, Nod Laser Turrets rise from armoured hatches, Missile Silos and SAM Sites open hatches, Tiberium Silos show rising liquid under glass and GDI Refinery grippers clamp harvester tanks. (26.12.20–26.12.21)
- **Firestorm Wall model**: Firestorm Walls use all 16 classic joints with emitter discs only at ends, corners and junctions. Sections close their seams and stay centred without shifting when powered on. (26.12.21a)
- **Component Tower RPG upgrade**: The RPG launcher sits flush on its Component Tower turntable with a rear hinge instead of standing on posts. (26.12.21a)
- **Nod Heliport radar dish**: The Nod Heliport radar dish removes stray ribs, struts and protruding supports for a clean bowl with a single central feed across every damage and snow state. (26.12.21a)
- **GDI Refinery model**: The GDI Refinery balances house colour and caution stripes evenly around its ring, adds a crisp painted GDI emblem on its left arm and replaces flat fan plates with recessed dark shafts. (26.12.21a)
- **Natural winter snow drifts**: Uneven snow drifts replace striped snow patterns across nine winter buildings, including the GDI Refinery, GDI Heliport, Dropship Bay, Nod Tunnel Entrance, Power Turbine and Upgrade Center plugs, while keeping entrance stripes readable. (26.12.21a)
- **Obelisk of Light skirt**: The Obelisk of Light repairs its inverted ground skirt and exterior shading across all standing states. (26.12.21a)
- **Damaged Tokyo buildings**: Over a hundred damaged Tokyo building models remove floating sky shards, beacons, rods and unframed glass panes while restoring missing structural supports and damaged surface maps. (26.12.21a)
- **Garrisoned buildings in 3D**: Garrisoned 3D buildings remain 3D models dressed with sandbags, steel plates, glowing firing slits that leave house lights unchanged, crates and waving faction banners (toggleable under Video). (26.12.17; upgraded 26.12.20–26.12.21)
- **Garrisoned sandbag and banner repair**: Tokyo and Pacific Northwest garrison kits repair inward-facing sandbag and banner geometry so sandbags appear khaki and banners match house colours cleanly. (26.12.21a)
- **Tech structure 3D flags**: Functional neutral and captured tech structures fly a waving 3D yellow wrench-and-hazard flag that turns house-coloured on capture and tatters below half health. (26.12.20–26.12.21)
- **Faction Harvesters and reworked 3D vehicles**: GDI uses a five-axle round-tank Harvester while Nod uses a ribbed-hopper Harvester, both with lowering rakes and crystal conveyors. Field Artillery, Light Tanks, Mammoth Tanks, Dropships, Montauks and an eagle-marked Medium Tank also get updated 3D shapes. (26.12.20–26.12.21)
- **3D walkers and Classic gaits**: Wolverines, Juggernauts, Titans, Mammoth Mk. IIs, Reapers and Core Defenders step cleanly on slopes and turns, fold on death and leave matching footprints. Titans default to their classic 1999 walk, and Mammoth Mk. IIs keep their original diagonal step order. (26.12.20–26.12.21)
- **Animated 3D ground vehicles**: Devil's Tongue nose rollers spin with motion and throw sparks, Tick Tanks show their turret while moving, Mobile EMP coils rise and slam down, APC rear ramps fold open and sinking vehicles keep their shape underwater. (26.12.20–26.12.21)
- **Animated 3D aircraft and drop pods**: Orca Bombers drop red 3D bombs from their belly, Orca Harvesters fold their wheels and collector in flight and infantry drop pods open four 3D petals on landing. (26.12.21)
- **3D bridges**: Wide, low, narrow steel-truss and suspension bridges render as 3D models across all theatres with clean joints, matching water reflections and vehicles passing between suspension cables. (26.12.19; upgraded 26.12.21)
- **3D tunnel mouths**: Road, railway and dirt tunnel mouths render as true 3D models in Temperate and Snow. Other theatres keep 2D tunnel mouths. (26.12.21)
- **3D Tiberium fields**: Every green and blue Tiberium cell renders as 3D crystals at every zoom over darkened field earth, rising with growth and sinking as harvested, with buried pod bases hidden. (26.12.21)
- **3D veinholes and veins**: Veinhole mouths, pulsing veins and vehicle-gripping tendrils render in 3D, with harvested vein tips retracting smoothly. (26.12.21)
- **3D wildlife and street pedestrians**: Visceroids, Floaters, Fiends, all seven wild Tiberium species and Tokyo street pedestrians render as 3D models. (26.12.21)
- **3D trees, plants and plant deaths**: Trees, alien plants and rocks render as 3D models with multiple variants per species, field-matched crystals on infested trees and animated toppling, crumbling, wilting or shattering deaths. (26.12.20–26.12.21)
- **3D crates and loose map props**: Land and waterborne crates remain 3D models for their whole life with 3D pickup signs, and loose map crates, barrels, pipes, pallets and rocks also render in 3D. (26.12.21)
- **Infantry HD art and smooth motion**: GDI and Nod gain distinct Light Infantry and Engineer art alongside HD sheets for named characters, and soldiers with in-between frames glide smoothly while walking. (26.12.20)
- **Continuous HD ground sheets**: Temperate, Snow, Pacific Northwest and Tokyo render ground from continuous HD sheets with animated water motion, night glow maps, rimless beaches, context-aware road joins and 3D colour grading. (26.12.20)
- **Modular HD ground overrides**: Modders can override individual HD grounds with smaller files, lettered Pacific Northwest pieces draw in HD, and Pacific Northwest footpaths, airfields and crosswalks drop green rims and slope breaks. (26.12.21)
- **Clean 3D edges and zoomed structure detail**: Thin 3D surfaces render double-sided without holes, panel lines stay smooth at every zoom, and zoomed structures load full-detail build-ups, Obelisk visors and SAM launchers when **Zoom detail** is on (default). (26.12.17; upgraded 26.12.20–26.12.21)

## Light, weather, water and effects

- **Full-resolution zoomed lighting**: Lighting, shadows, reflections, weather, fog of war and shroud edges render at full zoomed resolution by default, stepping down automatically if video memory runs low. (26.12.21)
- **Soft terrain slopes and draped shadows**: Sloped ground and craters use a smooth virtual surface mesh by default, while cast shadows track the sun's hour and drape cleanly across slopes without clipping. (26.12.20)
- **Night lighting from HD pictures only**: Automatic lamp guessing from bright 8-bit pixels is removed so night light comes only from placed lamps, 3D model lights, map light posts and HD pictures. Deployed Limpet Mines and laser fences no longer light the ground. (26.12.21a)
- **Light posts**: Light post heads display all eight player-chosen colours on both lamps and illuminate 25% farther than before, with faint wind-drifted dust visible beneath them at night. (26.12.20; updated 26.12.21a)
- **Dynamic neon and lit sign colours**: Animated neon signs, video screens and illuminated boards cast coloured light that shifts with their current frame. (26.12.21a)
- **Vehicle tail lights**: Vehicle tail lights and reversing lights glow visibly without painting coloured pools onto the ground below. (26.12.21)
- **HD surface relief under lamps**: HD buildings, map props and Pacific Northwest gravel, paving and asphalt show surface relief when lit by lamps and headlights. (26.12.20)
- **Pacific Northwest night lighting and mountain shadows**: Street lamps and glowing undergrowth turn on only at night under silvery moonlight, full mountain heights cast shadows and hidden-object outlines reveal units behind tall peaks. (26.12.20)
- **Reworked drop-zone and team map beacons**: Drop zones now show a high-detail Fresnel strobe and wind-sheared emerald smoke, while team map beacons become house-coloured tripod transponders with urgent red double strobes for distress calls. (26.12.19)
- **Tactical flares and emergency strobes**: Ambient crash-site road flares and critical-damage building strobes are on by default. Under Definitive rules, players can also bind keys to drop house-coloured illumination flares (requiring a Barracks or Radar, countering night accuracy penalties) and emergency flares. (26.12.19–26.12.20)
- **Unified wind direction**: Wind changes dynamically with the weather and drives dust, smoke, rain, snow, exhaust, leaves, lamp dust and veinhole gas in the direction shown on the clock compass. (26.12.18; unified 26.12.21)
- **Pacific Northwest weather**: Pacific Northwest maps add river fog, extended coastal rain, squalls, canopy spores, sunbreaks, copper-coral dusk, ochre-and-slate ion storms and harmless yellow-green mire haze in hollows. (26.12.20)
- **Tokyo autumn weather**: Tokyo maps feature drifting maple and ginkgo leaves, harbour mist, autumn rain and typhoon squalls with rain-slicked neon reflections and no Tiberium spores, dust storms or automatic ion storms. (26.12.20)
- **Tiberium vapour haze**: Layered atmospheric haze rises gently above Tiberium fields, leans with the wind and lies evenly across slopes. (26.12.20–26.12.21)
- **Gradual snow, softer dust devils and clean storms**: Snow settles and thaws building by building, ion storms no longer show a drifting vertical seam, and dust devils are softer and rarer in Badlands. (26.12.20–26.12.21)
- **Ambient bird flocks**: Bird flocks glide over the battlefield and scatter from combat, configurable per map in `[Weather]`. (26.12.20)
- **Map edge scenery**: Full-colour non-playable land fades into mist beyond the map border when **Edge scenery** is on (default). (26.12.20)
- **Interactive water waves**: Amphibious wakes, blasts, splashes, sinking wrecks, falling bridges, low aircraft and bursting dams create interacting waves that bounce off banks and persist across zooms (on by default). (26.12.20–26.12.21)
- **Sun and moon water glint**: Water glitter tracks the sun's arc and moon phases with cliff and bridge shadow cuts, calm water looks smooth again, and straight noise seams are gone. (26.12.17; 26.12.20–26.12.21)
- **Shore surf, waterfalls and sky-mirroring bogs**: Wide HD shores add swashing surf foam, mountain waterfalls throw mist and steam at their foot, and Pacific Northwest bogs and puddles mirror the sky. (26.12.20)
- **Ballistic water splashes**: Shells, bombs, falling bridge slabs, breaking ice and bursting dams throw up night-tinted crowns of water that fall back into ripples. (26.12.21)
- **Breakable snow ice**: Cracked ice updates immediately with dark fissures, bright rims, floating floes and restored warning audio outside campaigns, then refreezes gradually over about five seconds. Ice warnings appear as text tooltips and cursors only, with ground diamonds removed. (26.12.20–26.12.21)
- **Rolling fire-to-smoke explosions**: Explosions billow from rolling fire into smoke with true night colours, sort cleanly in front of falling buildings and leave blast marks only where marks can persist. (26.12.21)
- **Disruptor sonic pulses and classic EM pulse**: Disruptors fire widening blue-white sonic pulses, EM pulses restore their classic full-resolution electrical ball and light tower pools follow beams across cliffs. (26.12.20–26.12.21)
- **Burning and falling trees**: Burning trees now show broad licking flames instead of glowing lines and topple naturally around the base of their trunk. (26.12.21)
- **Bridge collapse and bursting dams**: Destroyed bridge sections drop deck slabs onto land, sink in water, crack ice and harm units beneath them. Destroyed dams burst outward into tumbling blocks and a white-water surge. (26.12.17; 26.12.20)
- **Infantry blast ragdolls**: Blast-killed 3D soldiers fly limp through the air, drop weapons, bounce off walls and cliffs, sink in water and rest on slopes until fading (visual only, on by default). (26.12.20)
- **Vehicle tracks**: Tyre and tread tracks follow turns and slopes, stop at bridges and visible waterlines, and offer High (with snow ruts), Standard or Off quality under Video. (26.12.21)
- **Convoy dust and vein tendril glint**: Unified vehicle movement dust matches track width and thickens around dense convoys, while vein tendrils gripping vehicles pick up a moving copper sheen. (26.12.20)
- **Subterranean burrowing trails**: Underground vehicles leave a moving ground-tinted soil ridge and settling furrow, with pulsing house-coloured outlines for sensor-detected enemy diggers (on by default under Video). (26.12.20)
- **Swaying trees, moving plants and flickering lamps**: Wind sways HD tree branches while trunks stay planted, alien plants breathe or writhe, and worn street lamps flicker gently. (26.12.20)
- **Ground plants and scenic terrain polish**: Pacific Northwest scatters clustered low ground plants and avoids identical side-by-side cliffs. Shared cliff shadows, foam-preserving waterfalls, fading surf crests and glowing Tiberium facets refine environment detail. (26.12.20)
- **Decorative urban crowds**: Render-only city pedestrians walk sidewalks, open umbrellas in rain, obey crosswalks and take shelter from combat or ion storms. This visual effect defaults to Standard density under Video and can be tuned per map. (26.12.20)

## Vehicles, soldiers and movement

- **Flight dynamics**: Under Definitive rules in skirmish, World Domination Tour and multiplayer, aircraft fly with inertia, turn bleed, terrain look-ahead, squadron spacing, wind drift, spiral crash arcs and 3D pitch and roll. Campaigns stay unchanged, and skirmish or tour players can disable it in Developer options. (26.12.20)
- **Ground vehicle dynamics and suspension**: Under Definitive rules in skirmish, World Domination Tour and multiplayer, ground vehicles simulate payload weight, surface traction, hill momentum, hovercraft drift and visual suspension. Campaigns stay unchanged, and skirmish or tour players can disable it in Developer options. (26.12.20)
- **Smooth wheeled cornering and Attack Cycle motion**: Under Definitive rules, wheeled vehicles steer through wide smooth arcs and pivot on their front wheels instead of spinning in place. The Nod Attack Cycle drives as a motorcycle that leans into turns and never reverses. (26.12.18)
- **Convoy spacing**: Under Definitive rules, vehicles, walkers and hovercraft match speed roughly one cell behind a slower friendly vehicle travelling the same way and overtake where room allows. (26.12.20)
- **Vehicles turning round instead of backing up**: Under Definitive rules, tracked and wheeled vehicles turn round in a curve whenever one side is clear, even for short moves. They back up only when boxed in or for one cell straight behind when faster, while manual Reverse (`Alt+D`) is unchanged. (26.12.20; refined 26.12.21a)
- **Harvester reverse docking**: Under Definitive rules, ground harvesters and weed eaters turn round ahead of refineries and waste facilities and back straight onto the dock pad. They fall back to nose-first entry if blocked. (26.12.21a)
- **Wolverine walk from the films**: The Wolverine walks as in its film scenes, with flatter feet, more bounce and arms that swing against the legs, and it settles when it stops. Its footsteps and servos have their own recordings. (26.12.21a)
- **Cliff leaps**: Under Definitive rules, Attack Cycles and Hover MLRS accelerate into flat drops and land with dust or splashes at reduced speed. Cyborg Reapers crouch briefly and leap across cliffs in both directions. (26.12.17)
- **Amphibious APC bow ramp**: Under Definitive rules, the Amphibious APC turns its bow toward the exit and unloads passengers forward first, falling back to side or rear cells when blocked. (26.12.21)
- **Aircraft waypoints**: Aircraft now follow queued move orders and land only at the final waypoint instead of touching down at every stop. (26.12.17)
- **Ordering aircraft to busy pads**: Ordering an aircraft onto an occupied helipad or depot sends it to a free pad or makes it wait nearby. Loaded air transports also accept Deploy orders over buildings. (26.12.17; 26.12.20)

## Combat and balance

- **Nod Attack Buggy 360-degree turret**: Under Definitive rules, the Attack Buggy's twin guns rotate a full circle and fire while driving without turning the hull. Range, damage, rate of fire, armour, speed and cost stay unchanged, and older saves keep fixed guns. (26.12.21a)
- **Infantry land mines**: Under Definitive rules, Disc Throwers and Rocket Infantry carry five land mines (100 damage to enemy ground vehicles) laid via Deploy and refilled free at barracks. Mines stay hidden without sensors or nearby mine-laying soldiers, and one close hit destroys them. (26.12.17; refined 26.12.21)
- **Cyborg refits**: Under Definitive rules, legless Cyborgs and Cyborg Commandos can enter a Hand of Nod to emerge walking at full health without interrupting infantry training. (26.12.17)
- **Soldiers jumping off cliffs**: Under Definitive rules, clicking a soldier beside a cliff to the same spot below ten times makes him jump off and die. Skirmish players can turn this off under Developer options. (26.12.17)
- **Automatic defence targeting**: In skirmish, Horde Defence and multiplayer (not campaigns), defensive structures, firing garrisons and deployed artillery fire automatically at discovered enemy structures after prioritising enemy units, aircraft and other defences. (26.12.17)
- **Cyborg Reaper web targeting**: Web weapons aim only at enemy infantry that can be webbed and are not already webbed. Forced attacks on ground, buildings, vehicles or allies fire rockets instead. (26.12.17)
- **Healer triage and persistent escorts**: Under Definitive rules, Medics, Mobile Repair Vehicles and repair IFVs prioritise wounded allies by urgency and Tiberium danger. They also keep escorting groups across Attack-Move, Patrol, re-micro and area-guard orders. (26.12.18)
- **Smart multi-engineer dispatch**: Under Definitive rules, sending multiple Engineers to a structure assigns only as many as the capture or repair requires and sends extras to matching nearby targets. Redundant allied Engineers cancel automatically once a target is captured or repaired. (26.12.18)
- **Paused structure repairs**: Under Definitive rules, human building repairs pause with a blinking wrench when funds run out and resume automatically once credits return. (26.12.17)
- **Larger production queues**: Under Definitive rules, factories can queue up to 100 units of one type instead of five. (26.12.17)
- **Hospital and armoury queues**: Injured or non-elite infantry now queue neatly outside busy hospitals and armouries instead of wandering away. (26.12.20)
- **Hovering aircraft salvos**: Hovering aircraft spend ammo per salvo and keep queued move or attack orders after strafing passes. (26.12.20)
- **Disruptors clear Tiberium**: Under Definitive rules, Disruptor sonic blasts clear Tiberium crystals where they strike. (26.12.21)
- **Red Vinifera spreading**: Under Definitive rules, Red Vinifera spreads again across skirmish and multiplayer maps. (26.12.20)
- **Blue Tiberium chain reactions**: Under Definitive rules, Blue Tiberium explosions chain across neighbouring patches and fling explosive crystal shards. Destroyed harvesters carrying Blue Tiberium scale blast radius with their load and fuse half of spilled crystals. (26.12.18)
- **Sloped building placement**: Under Definitive rules, human players can place ordinary land structures on sloped terrain, automatically levelling the foundation for a 25% surcharge. (26.12.20)
- **Permanent rubble**: Structures configured to leave rubble collapse into permanent ruins that infantry can cross while blocking vehicles. (26.12.20)
- **Veinhole slope reach**: Under Definitive rules, veinhole monsters limit how far their veins grow onto or past slopes outside their pit to two cells. (26.12.18)
- **Pacific Northwest gas vents**: Ground vents on Pacific Northwest maps periodically puff poison gas that injures unprotected infantry down to 30% health. (26.12.20)

## Game modes and match rules

- **Delivered match starts**: Under Definitive rules, skirmish, multiplayer and Sole Survivor matches open with GDI dropships and Nod Montauks delivering starting units before orders and AI begin. Campaigns, Capture the Flag, Land Rush, Disc Arena, Horde Defence and Reinforcements keep their own starts. (26.12.17)
- **Nod in Reinforcements mode**: Reinforcements mode (formerly Orbital Drop) supports Nod with a Tunnel Entrance bay, Montauk tunnelling deliveries and Nod briefing art. Captured bays serve their new owner. (26.12.17)
- **Shared team credits**: Skirmish, LAN and online lobbies add a **Shared credits** toggle (off by default) that pools money among mutual allies, including computer allies. (26.12.17)
- **Gifting credits to allies**: When **Shared credits** is off, **Give credits** on the command bar or `Ctrl+G` opens a wheel to send fixed amounts, half or all of your credits to an ally. (26.12.17)
- **Horde Defence game-time timers**: Both Horde Defence modes run all wave intervals and countdowns on game time rather than real-world wall-clock time. (26.12.17)
- **Horde Defence squad leashing**: With multiple defenders in Horde Defence, attacking groups divert only within their leash range and clear out if stuck against repaired buildings. (26.12.17)
- **Observer sidebar and player comparison**: Observer mode uses one unified layout for up to 16 players sorted by team, letting you inspect any house without moving the camera or press `C` to compare two players or teams side by side. (26.12.18–26.12.20)
- **Observer activity feed and superweapon rows**: Observers gain a full-height feed of fights, losses, power shifts, eliminations, city events and superweapons with click-to-jump and history controls. Each superweapon timer gets its own clickable sidebar row. (26.12.18–26.12.20)
- **Live ambient trains**: Under Definitive rules in skirmish and multiplayer (off in campaigns and World Domination Tour), **Ambient trains** is on by default and runs neutral trains along continuous railways. Destroyed cargo cars can drop crates, and orphaned cars stay raidable for 60 seconds. (26.12.20)
- **Tokyo interactive pedestrians**: Under Definitive rules on Tokyo maps, **Urban civilians** is on by default in skirmish and multiplayer (off in World Domination Tour, optional in campaigns). Synced pedestrians walk streets, flee combat, risk Visceroid mutation in Tiberium and add a Civilians Killed stat. (26.12.20–26.12.21)
- **Tokyo ambient road traffic**: On Tokyo maps with **Urban civilians** on, neutral cars spawn from and return to parking garages, obey intersection lights, halt for crossing pedestrians, yield to military units and bail out drivers when heavily damaged. (26.12.20–26.12.21)
- **Tokyo emergency responders**: On Tokyo maps with **Urban civilians** on, municipal stations dispatch police cordons, firefighters, ambulances that heal non-aggressor soldiers and Tiberium sweepers. Causing four or more civilian deaths raises citywide alert and deploys neutral Riot Police. (26.12.20–26.12.21)
- **Match tallies in every mode**: Built, destroyed and captured unit counts now record in skirmish and LAN matches as well as internet games, and carry into saved games. (26.12.17)
- **Shared allied and spied vision**: Outside campaigns, you now see what allies and spied enemy radar stations uncover. (26.12.17)
- **Stock map animals obey Lifeforms**: Turning Lifeforms off now also hides pre-placed Tiberium creatures on stock multiplayer maps. (26.12.20)
- **Persistent preferred game speed**: Your chosen game speed stays saved even after playing a match hosted at another speed, and single-player play time pauses while the game sits in the background. (26.12.20–26.12.21)

## Computer players

- **Computer defence engagement range**: Computer defences, including deployed artillery, fire at any non-cloaked enemy unit or aircraft inside weapon range even out of sight across skirmish, multiplayer and Horde Defence. Enemy structures still need to be discovered. (26.12.17)
- **Computer silo storage**: Skirmish and Horde Defence computer players using the new AI store harvested Tiberium in refineries and silos, pause harvesters when full and build silos when storage runs low. (26.12.17)
- **Computer veinhole clearing**: Skirmish computer players using the new AI send three to six direct-fire vehicles to destroy any veinhole that kills units, deals heavy damage, threatens harvesters or spreads near their base. (26.12.17)
- **Computer towers and walls**: Computer players remove their own underlying wall segment when placing a Component Tower or gate so tower weapons can install. Selling buildings for funds keeps unsellable walls in the base plan for rebuilding. (26.12.17)
- **Computer commander names and titles**: Computer houses receive commander names in every skirmish and multiplayer mode, and observers see each computer's difficulty and play style. Two default Nod commanders are renamed **Brother Drakov** and **Gen. Moros** while preserving `COMMANDERS.INI` records. (26.12.17)
- **Campaign AI structure repairs**: Campaign computer houses repair structures they build when a mission or rules file sets `AIRepairBaseNodes=yes`. (26.12.20)

## Superweapons and support powers

- **Collapsible left-edge support power block**: Support power cards stand along the battlefield's left edge and hold up to 32 powers so every power stays clickable. Unready cards tuck behind a count button while ready, targeted and active Firestorm cards stay visible. (26.12.17; expanded 26.12.21a)
- **Accidental double-click protection**: Clicking a support power card ignores map clicks inside the Windows double-click window so a fast double click never selects and fires a power at once. (26.12.17)
- **Drop Pod Node vehicle power**: Under Definitive rules with Firestorm enabled, the GDI Upgrade Center's Drop Pod Node grants infantry Drop Pods and the free **Elite Orbital Capsule**, delivering an elite heavy vehicle by 3-petal orbital drop pod. The paid Orbital Mech Drop is removed from the node. (26.12.20; updated 26.12.21a)
- **Superweapon timers**: Individual superweapons can choose whether to display a timer, players can toggle timers with **Show superweapon timers** (on by default), and an unbound `ToggleSuperTimers` hotkey switches them outside campaigns. (26.12.18)
- **Third superweapon slot and Nod cameos**: Buildings can now grant a third superweapon (`SuperWeapon3=`), and superweapons can specify alternate Nod sidebar cameos (`NodSidebarImage=`). (26.12.20)

## Maps, random maps and Map Editor

- **Built-in Map Editor**: A **Map Editor** button on the main menu opens single-player, skirmish or campaign maps paused with shroud and fog off to set up live battles. It requires a display at least 700 pixels tall, stays unrated and disables cheats and regular saves. (26.12.20)
- **Map Editor unit tools and live playback**: You can place GDI and Nod infantry and vehicles for any house, Move, Copy (`Ctrl+C`), Remove (`Delete`) and Undo (`Ctrl+Z`). Live controls include Play or pause (`Space`), single-frame step (`.`), Reset (`Ctrl+R`), Mark (`Ctrl+M`) and To mark (`Ctrl+B`). (26.12.20)
- **Map Editor scripting screen**: Pressing `F6` opens a full editor for triggers, teams, task forces, scripts, AI triggers, variables, houses and waypoints with cross-references, fault checking and undo. Saving writes copies into `Maps\Custom` without altering shipped maps. (26.12.20)
- **Half-height cliffs**: Temperate and Snow add a two-level cliff set with matching two-cell ramps, one-cell rear impassability and half the top-edge sight occlusion of full cliffs. (26.12.17)
- **Narrow elevated and low bridges**: Maps gain two-lane concrete and single-lane steel-truss elevated road and rail bridges plus one-lane timber low bridges for narrow crossings. (26.12.17)
- **Dedicated road sets and rail pillars**: Theatres can load two-lane roads, one-lane roads and footpaths from dedicated tile sets, and maps can place standalone elevated-rail support pillars. (26.12.20)
- **Huge and Gigantic random maps**: The random map generator adds Huge (230x230) and Gigantic (350x350) map sizes that scale resources, towns, tech structures and veinholes by area. Seed files asking for Colossal generate Gigantic instead. (26.12.20)
- **Fairer and deterministic random maps**: Every starting base receives Tiberium, land connectivity, wider spacing and 25 cells of clearance from veinholes. Symmetric maps mirror resources, roads and towns, the generator retries fresh terrain when starts do not fit, and veinhole growth follows the map seed. (26.12.17; 26.12.20)
- **Organic random-map cliffs and plateaus**: Random maps build multi-lobe half-height plateaus and uneven full-height cliff ridges without long straight walls, repeated cliff tiles, black cliff holes or straight shore cuts. Slope runs that isolate starts roll back automatically. (26.12.17; 26.12.20–26.12.21)
- **Connected random-map road networks**: Towns, hamlets, bridges, shore roads, tunnel mouths, quays and highway portals connect into one road network with rounded open ends and river bridges. Isolated house-to-house road stubs and duplicate roads beside shore roads are eliminated. (26.12.20–26.12.21)
- **Continuous random-map railways**: Medium and larger Pacific Northwest, Winter and Tokyo random maps plan continuous railways before towns and plateaus, staying clear of starts and crossing water only on bridges. (26.12.20–26.12.21)
- **More room for Tokyo and Pacific Northwest sites**: Tokyo and Pacific Northwest random maps fit more tunnels, high bridges, clearings, farms, lakeside harbours and airfields while keeping Pacific Northwest mutated flora close to Tiberium. (26.12.21)
- **Random map generator screen**: The setup screen displays actual tech and veinhole counts, honours typed seeds, advances generation progress once without resetting, skips duplicate Tokyo searches on START and cancels previews with `Escape`. (26.12.20–26.12.21)
- **Higher waypoint limit**: Maps can now define up to 32,767 waypoints instead of 101. (26.12.17)
- **Integer trigger variables and quarry filters**: Map triggers gain integer global and local variables with arithmetic and comparison checks, house-modifier actions, building-absent checks, any-human-player entry triggers and a harvesters-only quarry filter. (26.12.17–26.12.18)

## Campaign and World Domination Tour

- **World Domination Tour 12-theatre expansion**: World Domination Tour (requires Firestorm installed) expands to 12 theatres of 30 territories each (360 total) and migrates older `WDT.INI` progress automatically. `F1`–`F12` and `Page Up`/`Page Down` switch theatres, contested fronts build first and faction and difficulty lock for each tour. (26.12.17; updated 26.12.19–26.12.20)
- **World Domination Tour commanders**: Each territory defines named GDI and Nod commanders with play styles that share `COMMANDERS.INI` habit memory across battles. (26.12.17)
- **World Domination Tour challenges**: Territories can carry optional battle challenges such as speed runs, zero structure losses, low casualties or elite unit counts tracked per tour cycle. (26.12.17)
- **Campaign 3D globe map**: The campaign Operations and Directive Map upgrades to the 3D globe with sharper coastlines, calm post-victory pans (`Enter` skips, GDI stage 18 centres on Hammerfest), faction emblems and cleaner mission rows. (26.12.17; 26.12.19)
- **Campaign intros, loadout and debriefings**: Campaign lists add difficulty medals and a difficulty selector, while `BATTLE.INI` supports per-campaign intro movies and presentation sides. Briefings and debriefings drop repeated lines, show kept forces and credits and name each mission under Best efficiency. (26.12.18–26.12.20)
- **Firestorm and Nod campaign fixes**: Firestorm team-change scripts load custom AI teams in the right order, fixing Nod missions 1, 2 and 6 and GDI missions 5, 7 and 8. Nod campaign MCVs preserve faction tech trees across deploy and capture, and Mammoth Prototype triggers fire reliably. (26.12.17; 26.12.19)

## Menus, sidebar and controls

- **Themed startup intros**: Three theme-matched opening films now play after the Westwood logo and dissolve straight into the live menu. **Skip intro** starts on under Options > Game > Interface, so turn it off to watch them (`Esc` skips, and reduced flashes skip them). (26.12.21–26.12.21a)
- **Open 32-bit menus**: The shell and HUD now render in native 32-bit colour without outer boxes, row numbers or repeated labels. Pages follow one layout with Back at lower left, primary actions at lower right, immediate tab switching and a single-line logo. (26.12.17; 26.12.19–26.12.20)
- **Holotable main menu globe**: The main menu places a tilted 3D globe in the open with scan lines, orbital markers, hover-turning logos and clickable EVA and CABAL badges. The overlapping build number leaves the main menu but stays in Version. (26.12.17–26.12.20)
- **Skirmish setup tabs**: Skirmish separates Official or Custom maps and Random maps into two tabs with one-click **New map**, saved map deletion, arrow-key tab switching and remembered random-map choices. (26.12.17; 26.12.20)
- **Picture save archive and unified prompts**: The saved games screen displays continuous picture previews with faction emblems, silent loops and an Expand view. Overwrite, delete and Abort battle confirmations now share one consistent layout. (26.12.20)
- **Team score pages and quitting**: Score pages now open after quitting (showing a five-second defeat banner before spectating), group players by team, count lost Horde matches as defeats and use Windows locale dates. (26.12.20)
- **Named Options tabs and paired rows**: Options screens group settings under named tabs with paired settings on shared rows and hover explanations at the foot of each column. Online matches now open the same options menu with a connection row. (26.12.17; 26.12.20–26.12.21)
- **Desktop-fraction resolutions**: The Video Resolution list now offers exact 2x, 3x and 4x integer fractions of your desktop size down to 640x400. (26.12.17)
- **Live Options previews**: Video and Interface options display side-by-side image and short video previews as you change settings. Previews switch to still images during network matches or when flashes are reduced. (26.12.20)
- **Interactive Hotkeys keyboard**: The Hotkeys page draws an interactive keyboard matching your Windows layout, blocks plain `Delete` and `Escape` rebinding and reads and writes modifier keys in `KEYBOARD.INI`. (26.12.18; 26.12.20)
- **Read-only hotkey reference**: An unbound `HotkeyHelp` command opens a read-only overview of your active commands and key conflicts during play. (26.12.18)
- **GPU cutscene restoration and shape**: Full-screen cutscenes decode, filter and scale on the GPU with crisp native captions under **Movie filter** (default Restore, plus Sharp, Smooth, de-dither and live AI upscaling) and **Movie shape** (Original 16:10 default, 4:3 or Fill). (26.12.20)
- **Built-in PNG screenshots**: Pressing `F11` saves letterbox-trimmed PNG screenshots across battles, menus and cutscenes and copies them to the clipboard by default. **Clean Screenshot** (`Shift+F11`) hides all UI, and **Area Screenshot** (`Ctrl+Shift+F11`) captures a dragged rectangle without changing unit selection. (26.12.20)
- **Battle MP4 clip recording**: Pressing `Shift+F9` during live battles (not in menus or cutscenes) records MP4 clips up to five minutes long with internal game audio (on by default) and 720p30, 1080p30 or 1080p60 quality options under Options > Controls > Capture. (26.12.20)
- **Instant replay buffer**: An optional rolling RAM buffer (off by default under Options > Controls > Capture) keeps the last 15, 30 or 60 seconds of battle footage. Pressing `Shift+F10` writes the buffered clip straight to your Clips folder. (26.12.20)
- **Sidebar, radar and transmission windows**: The sidebar adds harvesting income under credits, a segmented low-power gauge and local time and weather in the radar header. Offline radar drops its status caption, and incoming transmission windows wear faction HUD metal. (26.12.17–26.12.21)
- **Uniform build cards and new cameos**: Build cards display single-line capital titles (moving price and build time to tooltips), 91 cameos are new or updated, sidebar cameos animate under the pointer and selected-unit cameos animate while selected. (26.12.17–26.12.21)
- **Batch queue cancellation and side-by-side placement**: Pressing `Ctrl`+right-click cancels five queued items (`Shift`+right-click cancels all). Under Definitive rules, a completed structure and a defence can wait for placement side by side. (26.12.18; 26.12.20)
- **Direct sidebar tab hotkeys**: Four unbound commands (`StructureTab`, `InfantryTab`, `UnitTab`, `SpecialTab`) let you assign direct hotkeys to each production tab. (26.12.18)
- **Notched command bar tabs**: Command bar buttons group into notched bottom tabs with a dedicated Options button, single selected units drop the x1 count and 4:3 screens fit all nine control groups. (26.12.17)
- **Passenger roster strip**: Under Definitive rules, selecting friendly transports or garrisoned buildings displays a passenger roster strip above the selection bar (hidden for observers). Clicking disembarks one passenger, and `Shift`+click disembarks all ready passengers of that type. (26.12.18)
- **Radial taunt wheel**: Pressing `Ctrl+T` or clicking **Taunts** opens a categorised wheel with icons, audio previews, a five-second cooldown, a mute switch and custom `TAUNTS.INI` labels. (26.12.17)
- **Radial quick-reply wheel**: Clicking **Chat** opens an eleven-reply wheel with Allies or All routing, manual typing and chat log access. All eleven replies and icons can be edited under Options > Game > Interface. (26.12.17)
- **Radial map beacon ring**: Placing or clicking a team beacon opens a ten-choice labelling ring with drag-and-release or two-click selection so you can label or remove beacons without touching the keyboard. (26.12.17)
- **Selected unit indicators**: Options > Game > Interface > **Selected units** chooses Classic (default, now resting on the ground for 3D soldiers), Ring, Arrow or Outline marks that adapt colour for status effects and cut clutter on large groups. (26.12.20–26.12.21)
- **Crisp zoomed overlays and power-off icon**: Powered-down buildings display the sharp vector red ring and pulsing bolt again. Range rings, placement outlines, marching order dashes and selection drag boxes all stay sharp at every zoom level. (26.12.21)
- **Drag-box selection filtering**: Dragging an empty box keeps your current selection, and transports stay out of mixed drag boxes unless only filtered units are boxed or `Alt` is held (on by default under Interface). (26.12.17–26.12.18)
- **Engineer demolitions cursor**: Engineers display a distinct demolitions cursor over buildings they will damage instead of capture. (26.12.18)
- **Tactical flare hotkeys**: Under Definitive rules, two unbound commands (`DropIllumFlare` and `DropEmergencyFlare`) place illumination and emergency flares on the map (`Escape` cancels). (26.12.20)
- **Smooth camera zoom**: Under Definitive rules, camera zoom glides smoothly between 1x, 2x, 3x and 4x stops with a sharp intermediate drawing step and no slow-frame leaps. (26.12.17; improved 26.12.21)

## Sound and music

- **Music playlist enforcement**: Tracks switched off in the music playlist stay silent across menus, mission maps, score screens, ion storms, loadout screens and credits. Previewing inside the playlist still plays disabled tracks, and ion storm music loops until the storm passes. (26.12.21–26.12.21a)
- **Intro logo and 22 kHz video audio**: MP4 videos with 22.05 kHz sound, including the Westwood logo, play at their true sample rate and full length instead of double speed and an octave high. (26.12.21a)
- **Stealth Tank rocket sound**: Nod Stealth Tank missile salvos now play the Renegade stealth tank firing sound. (26.12.21a)
- **Compressed soundtrack and voice streaming**: Soundtrack playback streams native OGG Vorbis (`Music/*.OGG`) and unit/ambient packs decode IMA-ADPCM WAVs via `miniaudio` and `stb_vorbis`, keeping exact track seeking, smooth crossfades and loop recovery while cutting soundtrack storage from `4.70 GiB` to `0.64 GiB`. (26.12.21a)
- **Classic music enhancement**: Audio > Mixer & Music adds **Classic music enhance** (Subtle by default, plus Off and Rich) to warm and widen mono and low-rate tracks while leaving 44.1 kHz stereo tracks untouched. (26.12.20)
- **Live audio previews and waveform seeking**: Releasing audio sliders or toggling audio switches plays an immediate preview sound, and Audio > Mixer & Music adds a seekable music waveform (`Space` pauses or resumes). (26.12.20)
- **Stereo panning, effects volume and device recovery**: Sounds panned to the side keep their perceived loudness, effects volume is no longer applied twice and audio recovers automatically when speakers or headphones unplug. Original voices return for Cyborgs, Reapers, Devil's Tongues and Umagon. (26.12.19; 26.12.21)
- **Defeated commander and promotion announcements**: EVA and CABAL announce each defeated default computer commander by name and speak every friendly soldier promotion, including inside garrisons and Armouries. (26.12.17; 26.12.21)
- **Spy theft notices**: When a spy steals credits, both players receive spoken and on-screen alerts confirming the theft. (26.12.17)
- **Mobile EMP and regional spatial ambience**: Spatial audio hooks now cover Mobile EMP discharges, wildlife, Pacific Northwest bogs, mutated flora and waterfalls, and Tokyo urban ambience and emergency sirens. (26.12.20–26.12.21)
- **Train spatial audio**: Trains play horns, crossing bells and brake cues with bridge resonance and muffled sound inside tunnels. (26.12.20)
- **Read-aloud chat limits**: Text-to-speech chat limits spoken words to 48 characters and numbers to 15 digits, splitting long unbroken strings cleanly so nothing is skipped. (26.12.20)

## Multiplayer and network

- **Unified Invite a Friend picker**: **Invite a Friend** opens a service picker for CnCNet rooms using Room Codes (with a scannable QR code), Steam chat, Discord or Epic Games. Invited guests enter passworded CnCNet rooms without retyping the password, and the main menu counts open compatible rooms. (26.12.20)
- **Steam friend invitations**: The Steam tab copies a room code and opens your Steam friends list whenever Steam is installed so your guest can use **Paste & Join**. Native in-overlay friend selection requires a Steamworks-enabled build and the Steam overlay. (26.12.20)
- **Discord invitations and account linking**: Discord status and invites are on by default, while the in-game Discord friend picker and room-chat sync require the optional Discord bridge helper and linking a Discord account under Options > Online. Saved Discord sign-in binds to your local Windows account. (26.12.20)
- **Epic Private Game**: **Epic Private Game** connects two players over an Epic relay by friend code or Discord invite without exposing direct IP addresses. It requires the optional Epic relay helper configured with Epic Online Services launch credentials. (26.12.20)
- **Epic friend invites**: **Invites from Epic friends** (off by default under Options > Online) lets Epic friends invite each other to CnCNet rooms from the menus. It requires the optional Epic profile helper configured with Epic Online Services launch credentials and Epic sign-in. (26.12.20)
- **Epic Cloud backup and Restore Saves**: One profile can link to an Epic account in Player Profiles to back up and restore saves, campaign medals, achievements and career totals. It starts off, needs the Epic profile helper with launch credentials and is unavailable in spawner games. (26.12.20)
- **Local network names, sealing and timeouts**: LAN lobbies enforce unique player names, never send passwords in plain text, seal match datagrams and time out silent rooms after 15 seconds. Incompatible game versions are separated automatically. (26.12.20)
- **LAN map previews, transfers and classic lobby seats**: Random-map previews check bounds before drawing, downloaded host maps never overwrite guest maps (`LANMAPS.TXT`), and the host's seat list is authoritative in the classic network lobby. (26.12.17; 26.12.20)
- **CnCNet room ownership and clean exits**: CnCNet rooms bind to the channel operator host, require guest Ready and displayed relay before starting and keep host rooms open until server acceptance. **LEAVE** and `Escape` exit immediately, and lobby notices stay clear of top status tiles. (26.12.20)
- **Multiplayer launch and map verification**: Launch files support `HostName=` in `spawn.ini`, clamp unit count and tech level, block path traversal in scenario names, verify mode rules files and confirm every player generated identical random-map ground before frame 1. (26.12.17; 26.12.20)
- **Host packet relaying**: When two peers lose direct contact while the host hears both, the host relays their packets so the match continues until direct traffic recovers. (26.12.20)
- **Network packet pacing and speed floor**: Matches drain every waiting network packet per poll, retry lost packets within one second after pauses and cap frame-rate slowdowns from one slow machine at 10 fps. (26.12.20)
- **Shared allied victories**: A defeated player now shares victory when a surviving human ally wins the match. (26.12.17)
- **Disconnects, sync checks and order validation**: The host decides silent-player drops (with failover if the host leaves), out-of-sync dialogues require two machines to agree, unit stances stay synchronised and incoming orders and kick votes validate ownership and bounds. (26.12.20)

## Options and INI keys

- **INI file inheritance and includes**: INI files now support `[$Inherit]` and `[$Include]` blocks, while individual sections support `$Inherits` so mods and maps can share settings cleanly. (26.12.17)
- **Data-driven cursors, loading screens and window titles**: `MOUSE.INI` defines cursor frames and hotspots, `ACTION.INI` overrides normal and shroud cursors, `UI.INI` and campaign maps support `[LoadingScreens]` layouts and `OPENTS.INI` adds `[Deployment]` `ProjectName` and `ProjectVersion` for custom window titles. (26.12.17–26.12.18)
- **Vehicle-carrying transports**: Setting `IsVehicleTransport=yes` with `Passengers=`, `Size=` and `SizeLimit=` lets transports carry vehicles alongside infantry, weighing each passenger by size with escape on destruction and team-script loading. (26.12.17)

| Key | Section | Default | Effect | Version |
| --- | --- | --- | --- | --- |
| `AntiAliasMode` | `[Video]` (`SUN.INI`) | `SMAA` | Post-process anti-aliasing (`Off`, `FXAA`, `SMAA`). | 26.12.20 |
| `AnisoMode` | `[Video]` (`SUN.INI`) | `16x Crisp` | Anisotropic texture filtering and mip sharpness (`Off`, `16x Soft`, `16x Sharp`, `16x Crisp`). | 26.12.20 |
| `WorldSsaaMode` | `[Video]` (`SUN.INI`) | `Auto` | World render-target supersampling (`Auto`, `1x`, `2x`). | 26.12.20 |
| `Sharpen3D` | `[Video]` (`SUN.INI`) | `0` | 3D model sharpening strength (`0`–`100`). | 26.12.20 |
| `SceneDensity` | `[Video]` (`SUN.INI`) | `Full` | Zoomed lighting, shadow and weather pixel density (`Full` or `Map`). | 26.12.21 |
| `MovieFilter` | `[Video]` (`SUN.INI`) | `Restore` | GPU cutscene filter (`Sharp`, `Smooth`, `Restore`, `RestoreDeDither`, `AiClearReality`, `AiClearRealitySoft`). | 26.12.20 |
| `MovieShape` | `[Video]` (`SUN.INI`) | `Original` | Cutscene display aspect ratio (`Original` 16:10, `4:3`, `Fill`). | 26.12.20 |
| `SoftTerrain` | `[Video]` (`SUN.INI`) | `yes` | Smooth virtual surface mesh for terrain slopes and craters. | 26.12.20 |
| `WaterDisplacement` | `[Video]` (`SUN.INI`) | `yes` | Interactive water waves, wakes, splashes and dam surge. | 26.12.20 |
| `EdgeScenery` | `[Video]` / `[Map]` | `yes` / `no` | Displays full-colour terrain fading into mist beyond playable map borders. | 26.12.20 |
| `TrackQuality` | `[Video]` (`SUN.INI`) | `High` | Vehicle ground tracks (`High` snow ruts, `Standard` bands, `Off` footprints only). | 26.12.21 |
| `CrowdDensity` | `[Video]` (`SUN.INI`) | `Standard` | Local decorative urban pedestrian density (`Off`, `Low`, `Standard`, `Dense`). | 26.12.20 |
| `EmergencyFlares` | `[Video]` (`SUN.INI`) | `yes` | Ambient crash-site road flares and critical-damage or blackout structure strobes. | 26.12.19 |
| `BurrowTrail` | `[Video]` (`SUN.INI`) | `yes` | Subterranean soil ridges, settling furrows and sensor-detected enemy digger outlines. | 26.12.20 |
| `GarrisonArt` | `[Video]` (`SUN.INI`) | `yes` | Draws fortified garrisoned building sandbags, slits and banners. | 26.12.17 |
| `ZoomDetail` | `[Video]` (`SUN.INI`) | `yes` | Draws full-detail true-colour structure artwork when zoomed in. | 26.12.17 |
| `InfantryRagdolls` | `[Video]` (`SUN.INI`) | `yes` | Renders visual ragdoll deaths and resting corpses for blast-killed infantry. | 26.12.20 |
| `Vehicle3DGait` | `[Video]` (`SUN.INI`) | `Classic` | Named 3D walker gait style (ignores legacy numeric values). | 26.12.21 |
| `SkipIntro` | `[Options]` (`SUN.INI`) | `yes` | Skips the Westwood logo and themed startup intro movies. | 26.12.21 |
| `UnitIndicatorStyle` | `[Options]` (`SUN.INI`) | `0` (`Classic`) | Selected unit indicator style (`0` Classic, `1` Ring, `2` Arrow, `3` Outline). | 26.12.20 |
| `FilterBandBoxSelection` | `[Options]` (`SUN.INI`) | `yes` | Excludes flagged types and transports from mixed drag boxes unless `Alt` is held. | 26.12.18 |
| `ShowSuperTimers` | `[Options]` (`SUN.INI`) | `yes` | Shows superweapon countdown timers on screen. | 26.12.18 |
| `SubtitleMode` | `[Options]` (`SUN.INI`) | `None` | Filters custom `EVA.INI` text captions (`None`, `All`, `Scenario`, `System`). | 26.12.18 |
| `ClassicMusicEnhance` | `[Audio]` (`SUN.INI`) | `1` (`Subtle`) | Enhances classic mono and <=24 kHz music (`0` Off, `1` Subtle, `2` Rich). | 26.12.20 |
| `CopyToClipboard` | `[Capture]` (`SUN.INI`) | `yes` | Copies captured PNG screenshots to the Windows clipboard. | 26.12.20 |
| `ClipQuality` | `[Capture]` (`SUN.INI`) | `1` (HW) / `0` (SW) | MP4 clip quality (`0` 720p30, `1` 1080p30, `2` 1080p60). | 26.12.20 |
| `IncludeGameAudio` | `[Capture]` (`SUN.INI`) | `yes` | Includes internal game audio mix in MP4 clips and instant replays. | 26.12.20 |
| `ReplayBufferSeconds` | `[Capture]` (`SUN.INI`) | `0` (`Off`) | Rolling instant replay buffer length in seconds (`0`, `15`, `30`, `60`). | 26.12.20 |
| `1`..`11` | `[QuickReplies]` (`SUN.INI`) | 11 presets | Custom `icon,words` (up to 22 chars) for radial quick-reply slots. | 26.12.17 |
| `EpicInvites` | `[CnCNet]` (`SUN.INI`) | `0` (`no`) | Allows incoming CnCNet room invitations from Epic friends (requires Epic profile helper and credentials). | 26.12.20 |
| `Developer` | `[Debug]` (`SUN.INI`) | `no` | Unlocks the Developer options page and developer-only switches. | 26.12.20 |
| `HtolDemo` | `[Developer]` (`SUN.INI`) | `no` | Enables 10x5 airfields, Nod Fury, Firehawk X and fixed-wing dogfights in Definitive skirmish only. | 26.12.20 |
| `EpicLobby` | `[Developer]` (`SUN.INI`) | `no` | Shows the **Online · Epic** test lobby in Multiplayer (requires legal clearance and Epic relay helper). | 26.12.20 |
| `CliffJump` | `[Developer]` (`SUN.INI`) | `yes` | Lets ten repeated clicks below a cliff make a soldier jump off under Definitive rules. | 26.12.17 |
| `FlightDynamics` / `VehicleDynamics` | `[Developer]` (`SUN.INI`) | `yes` / `yes` | Disables or restores flight and ground vehicle dynamics in Definitive skirmish and World Domination Tour (always on in multiplayer). | 26.12.20 |
| `Enabled` / `GDITransport` / `NodTransport` / `TouchDown` / `HatchOpen` / `SeatGap` / `Settle` / `GatherLimit` / `SurfaceFrames` / `FlightCells` | `[StartDelivery]` | `no` (`yes` Def.) / `DSHP` / `MNTK` / `200`/`20`/`10`/`20`/`240`/`140`/`14` | Enables and times synchronised delivered match starts. | 26.12.17 |
| `FlightBase` / `FlightPerTenCells` / `UnloadFrames` | `[OrbitalDrop]` | `135` / `46` / `33` | Delivery travel frames and unload interval in Reinforcements mode. | 26.12.17 |
| `LeashCells` | Horde rules | `10` (`1`–`100`) | Maximum distance Horde Defence units divert from their march. | 26.12.17 |
| `SharedCredits` / `Force.SharedCredits` | `spawn.ini` / Mode INI | `no` | Enables or forces shared credit pools among mutual allies. | 26.12.17 |
| `AmbientTrains` / `Force.AmbientTrains` | `spawn.ini` / `[HostGame]` / Mode INI | `yes` | Enables or forces live ambient trains in Definitive skirmish and multiplayer. | 26.12.20 |
| `UrbanCivilians` / `Force.UrbanCivilians` | `spawn.ini` / `[HostGame]` / Mode INI | `yes` | Enables or forces synced Tokyo urban civilians, road traffic and responders. | 26.12.20 |
| `HostName` | `[Settings]` (`spawn.ini`) | (none) | Names the authoritative match host in multiplayer launch files. | 26.12.20 |
| `PauseRepairs` | `[General]` | `yes` (Def.) | Pauses human structure repairs when credits run out instead of cancelling. | 26.12.17 |
| `HalfCliffSight` | `[General]` | `50` | Percentage of full-cliff top-edge sight occlusion applied by half cliffs. | 26.12.17 |
| `VehiclesBackOut` / `VehiclesKeepDistance` | `[General]` | `yes` (Def.) | Enables smart reversing, harvester reverse docking and convoy spacing. | 26.12.20; 26.12.21a |
| `BuildingLevels` / `BuildingLevelCostPercent` / `BuildingLevelReach` / `BuildingLevelSlopeSpan` | `[General]` | `yes` / `25` / `2` / `4` | Allows human structures to level sloped foundations for a percentage surcharge. | 26.12.20 |
| `InfantryPhysics` | `[General]` | `no` | Opt-in vehicle-vs-infantry collision, glancing and blast knockback simulation (unset in shipped rules). | 26.12.20 |
| `VeinholeSlopeReach` | `[General]` | `-1` (`2` Def.) | Cells a veinhole grows on or past slopes outside its pit (`0` forbids slopes). | 26.12.18 |
| `HarvesterPreferLastRefinery` | `[General]` | `no` | Scores ordinary harvester searches by Tiberium value minus distance to last refinery. | 26.12.18 |
| `HasPlayerNormal` | `[General]` | `no` | Lets human players on Normal difficulty read `[PlayerNormal]` modifiers. | 26.12.18 |
| `IronCurtains` / `IronCurtainDuration` / `IronCurtainRechargeTime` / `IronCurtainPriorityTarget` | `[General]` / Techno | empty / `675` / `11 min` / `no` | Configures rechargeable Iron Curtain buildings, duration, recharge and auto-shield targets. | 26.12.18 |
| `IronCurtainFlashIntensityMultiplier` / `IronCurtainFlashRate` / `IronCurtainPulseTable` / `IronCurtainSound` | `[AudioVisual]` | `50` / `8` / `-16..-12` / `none` | Configures Iron Curtain brightness pulse intensity, rate, offsets and sound. | 26.12.18 |
| `PersistTagsOnAIDeploy` | `[General]` | `no` | Transfers trigger tags from deploying AI vehicles to the resulting structure. | 26.12.18 |
| `RankedRandomStartPositions` | `[General]` | `no` | Uses 20 farthest tracked-ground candidates without extra padding for missing MP starts. | 26.12.18 |
| `SortSuperWeaponsByRecharge` | `[General]` | `no` | Sorts superweapon cameos by ascending recharge time when `CameoSortOrder` is unset. | 26.12.18 |
| `TiberiumModernQueues` | `[General]` | `no` | Randomised priorities, requeue delays, dead-entry skipping and recyclable slots for Tiberium. | 26.12.18 |
| `TiberiumStorage` | `[General]` | `yes` | Controls whether harvested Tiberium uses silo storage or pays straight into credits. | 26.12.18 |
| `EscortRange` / `AbandonTargetEscortRange` | `[General]` / Techno | (unset) | Cell ranges controlling when area-guard escorts return to or drop targets for their ward. | 26.12.18 |
| `AIOneHarvesterInSingleplayer` | `[AI]` | `yes` | Caps single-player campaign AI houses at one harvester per refinery. | 26.12.18 |
| `HarvestersPerRefinery` | `[AI]` | `2,2,1` | Difficulty-indexed target AI harvesters per refinery. | 26.12.18 |
| `AIRepairBaseNodes` | `[AI]` | `no` | Lets campaign AI houses repair structures they build. | 26.12.20 |
| `AircraftExplosionHalfDistanceAirborneOnly` | `[CombatDamage]` | `no` | Halves explosion distance only for airborne aircraft, leaving landed craft at full distance. | 26.12.18 |
| `BridgeArmor` / `UseBridgeHealth` | `[CombatDamage]` | `none` / `no` | Deterministic cumulative bridge health counters scaled by `BridgeArmor`. | 26.12.18 |
| `BuildingFlameSpawnBlockFrames` | `[CombatDamage]` | `0` | Cooldown frames blocking repeated major-damage flame spawns on a building. | 26.12.18 |
| `ExplosionEdgeInclusive` | `[CombatDamage]` | `no` | Changes legacy `Spread` explosion checks from `<` to `<=` range. | 26.12.18 |
| `IceStrength` | `[CombatDamage]` | `0` | Random strength threshold required before explosions crack ice. | 26.12.18 |
| `IceDestructionEnabled` | `[Basic]` (Map) | `yes` | Enables or disables explosion cracking of ice tiles in a scenario. | 26.12.18 |
| `SidebarSide` | `[Basic]` (Map) | (country side) | Overrides campaign interface side archives and colours independently of country and speech. | 26.12.18 |
| `Side` / `IntroMovie` | Campaign (`BATTLE.INI`) | (Player/CD) | Overrides loading-screen art side and first-mission intro movie independently of `CD`. | 26.12.18 |
| `Birds` / `Crowds` | `[Weather]` / `[Basic]` | `Auto` | Per-map overrides for ambient bird flocks and urban pedestrian density (`Auto`, `None`, `Sparse`, `Rich`). | 26.12.20 |
| `BrakeForHeavy` | `[RailTraffic]` | `no` | Makes ambient trains halt and yield for non-crushable heavy units or structures. | 26.12.20 |
| `BurrowSpeed` / `BurrowSpeedModifier` | Unit type | (unset) | Sets underground travel speed directly or as a multiple of surface speed. | 26.12.17 |
| `VeteranSight` / `EliteSight` | Techno type | (`Sight`) | Overrides sight range at Veteran and Elite ranks. | 26.12.17 |
| `VoiceCapture` / `VoiceEnter` / `VoiceDeploy` / `VoiceHarvest` | Object type | (`VoiceMove`) | Dedicated per-order response voices. | 26.12.17 |
| `AmbientSound` | Object type | (none) | Attaches a following `SOUND.INI` loop to an object type. | 26.12.18 |
| `IsVehicleTransport` / `SizeLimit` / `Size` | Unit / Techno | `no` / `1` / `1` | Enables vehicle-carrying transports with size-weighted `Passengers` capacity. | 26.12.17 |
| `Landmine` / `LandmineRange` / `LandmineDamage` / `MineType` / `Mines` | Building / Infantry | `no` / `0` / `0` / (none) / `0` | Configures land mines (`0.75` cells, `100`/`250` damage) and infantry mine carry (`5` on Disc Thrower and Rocket Infantry). | 26.12.17 |
| `Flares` / `FlareType` | Infantry type | `0` / (none) | Configures deployable illumination or emergency flare carry on infantry (unused by shipped units). | 26.12.20 |
| `BuildTimeMultiplier` | Techno type | `1.0` | Scales production build time per techno type. | 26.12.18 |
| `BuiltAt` / `ExclusiveFactory` | Techno / Building | (any) / `no` | Restricts which factories build a type, or locks a factory to types listing it. | 26.12.18 |
| `CameoSortOrder` | Techno / SuperWeapon | (implicit) | Places explicit entries ahead of default sidebar cameo sorting. | 26.12.18 |
| `CrewCount` | Techno type | `1` (`0`–`32`) | Sets number of crew survivors leaving a destroyed structure or vehicle. | 26.12.18 |
| `Engineer` | Unit type | `no` | Grants engineer repair, bridge repair, multi-engineer damage and capture to vehicles. | 26.12.18 |
| `RequiredHouses` / `ForbiddenHouses` | Techno type | (all) / (none) | Allowlist and denylist (`ForbiddenHouses` wins) restricting production and starts. | 26.12.18 |
| `OpportunityFire` | Techno type | `no` | Allows opportunistic firing during `Move` and `Harvest` missions. | 26.12.18 |
| `FilterFromBandBoxSelection` | Techno type | `no` (`yes` transports) | Keeps flagged types out of mixed drag-box selections unless `Alt` is held. | 26.12.18 |
| `SpecialPipIndex` | Techno type | `-1` | Custom `PIPS.SHP` frame for the special insignia pip slot. | 26.12.18 |
| `MaxPips` | `[AudioVisual]` / Techno | `5,5,5,10,8` | Maximum pip row counts for Ammo, Tiberium, Passengers, Power and Charge. | 26.12.18 |
| `TransformsInto` / `TransformRequiresFullCharge` | Unit type | (none) / `no` | Transforms deployable vehicles without `DeploysInto` into another unit type. | 26.12.18 |
| `TertiaryWhileMoving` / `TertiaryChewsWalls` | Unit type | `no` / (none) | Enables nose contact weapons active while driving or firing and lists shredded enemy walls (unset on shipped units). | 26.12.20 |
| `AerialHarvester` / `AerialRefinery` / `DockingAltitude` / `FreeUnitOnCapture` | Unit / Building | `no` / `no` / `0` / (none) | Aerial VTOL harvesters, aerial refinery rigs, dock height (`295`) and free capture units. | 26.12.20 |
| `InitialTiberium` | Building type | (`Riparius`) | Tiberium variety pre-stocked in neutral tech storage silos (`Vinifera` for OLL Silo). | 26.12.20 |
| `UnitBuildSpeedMultiplier` | Building type | `1.0` (`0.25`–`4.0`) | Scales vehicle production speed while active and powered (combined house clamp `0.5`–`2.0`). | 26.12.20 |
| `NumberOfDocks` / `DockingOffset0`..`7` | Building type | `1` / (centre) | Up to 8 simultaneous aircraft landing pads and dock offsets on one structure. | 26.12.20 |
| `LeaveRubble` | Building type | `no` | Leaves permanent infantry-passable, vehicle-blocking rubble on destruction. | 26.12.20 |
| `BarGate` | Building type | `no` | Applies 90-degree vertical depth sorting on every gate animation frame. | 26.12.18 |
| `EligibleForAllyBuilding` | Building type | (rules) | Gates mutual-ally adjacent building placement with `BuildOffAlly`. | 26.12.18 |
| `SuperWeapon3` / `ShowTimer` / `NodSidebarImage` / `ActionOutOfRange` | Building / SuperWeapon | (none) / `yes` / (none) | Third superweapon slot, timer display toggle, alternate Nod cameo and out-of-range EMP cursor. | 26.12.18–26.12.20 |
| `DropPodPickCount` / `DropPodElite` / `VehicleDropPod` / `VehicleDropPodWeapon` | SuperWeapon / Rules | `0` / `no` / `VPOD` | Random payload count, elite promotion, breach animation and impact weapon for vehicular drop pods. | 26.12.20 |
| `AttackController` / `Salvo` | Aircraft type | `Auto` / (stock) | Selects aircraft attack behaviour (`Auto`, `Hover`, `Shuffle`, `Strafe`) and shots per ammo round. | 26.12.20 |
| `JumpjetSpeed` / `JumpjetTurnRate` / `JumpjetClimb` / `JumpjetAcceleration` / `JumpjetCruiseHeight` / `JumpjetWobblesPerSecond` / `JumpjetWobbleDeviation` / `JumpjetCloakDetectionRadius` / `JumpjetNoWobbles` | Techno type | (`[JumpjetControls]`) | Per-type overrides for jumpjet flight parameters and hover wobble. | 26.12.18 |
| `Spawner` / `Spawns` / `SpawnsNumber` / `SpawnRegenRate` / `SpawnReloadRate` / `MaxRandomSpawnOffset` / `RevealOnFire` / `MissileSpawn` / `NoSpawnAlt` / `SecondSpawnOffset` | Weapon / Techno / Aircraft / `ART.INI` | `no` / `none` / `0` (max 32) / `400` / `200` / `0` / `no` / `no` / `no` / `0,0,0` | Aircraft and rocket spawner bays, regen and reload delays, launch offsets, reveal on fire and empty-bay alternate voxel. | 26.12.18 |
| `Habitat` / `HabitatRange` / `HabitatStorm` / `HideFrames` / `StartHideFrame` | Techno / `ART.INI` | (none) / `5` / `no` | Binds creatures to terrain habitats and ion storms with optional hide frames. | 26.12.20 |
| `WildBehavior` / `WildFlee` / `WildGas` / `WildGlow` / `WildGlowPower` / `WildGlowReach` / `WildGlowStorm` / `WildGrowAge` / `WildGrowMax` / `WildGrowsInto` / `WildHeal` / `WildHeight` / `WildHunts` / `WildlifeCells` / `WildlifeMax` / `WildlifePack` / `WildQuiet` / `WildRodRange` / `WildRodStrikes` / `WildSeedChance` / `WildSense` / `WildSlow` / `WildSlowTime` | Techno / Rules | (none) | Autonomous Tiberium wildlife behaviour, spawning caps, glow, growth, gas, lightning-rod strikes and slow effects. | 26.12.20 |
| `CellSpread` / `PercentAtMax` / `SnapToCellCenter` / `Volumetric` | Warhead type | `-1` / `1` / `no` / `no` | Circular blast radius with linear edge falloff, cell-centre snapping and airborne target collection. | 26.12.18 |
| `CellAnim` / `CellAnimChance` / `CellAnimPercentAtMax` / `CraterChance` / `CraterPercentAtMax` / `ScorchChance` / `ScorchPercentAtMax` | Warhead type | `OnFire` / `0` / `1` | Per-cell explosion animation, crater and scorch probabilities with edge scaling. | 26.12.18 |
| `ForceFire` / `PassiveAcquire` / `Retaliate` (and `.<Armor>`) | Warhead type | `yes` | Per-armour permissions for force-fire, passive acquisition and retaliation. | 26.12.18 |
| `Organic` / `TiberiumHealOnly` / `Knockback` | Warhead type | (steel) / `no` / (auto) | Explicit organic flag, Tiberium-only healing restriction and infantry blast knockback. | 26.12.18–26.12.20 |
| `CombatLightSize` / `ShakeXlo` / `ShakeXhi` / `ShakeYlo` / `ShakeYhi` | Warhead type | `0` | Flash scale (`0`–`1` across `0`–`63`) and presentation-only detonation screen shake. | 26.12.18 |
| `IsElectricBolt` / `EBoltSegmentCount` / `EBoltLifetime` / `EBoltIterations` / `EBoltDeviation` / `EBoltColor1`..`3` | Weapon type | `no` | Visual three-line jagged electric bolts instead of straight weapon lasers. | 26.12.18 |
| `SingleBurstReport` / `CursorAttack` / `CursorStayAttack` | Weapon type | `no` / (stock) | Plays `Report=` once per burst and sets custom normal and in-range attack cursors. | 26.12.18 |
| `Torpedo` / `SpawnDelay` | Projectile / `ART.INI` | `no` / `3` | Water-restricted torpedo projectiles and projectile trailer spawn frame interval. | 26.12.18 |
| `DamageRate` / `ExplosionDamage` / `ForceBigCraters` / `HideIfNoTiberium` / `MiddleFrame` / `Layer` / `Shadow` / `ZAdjust` | Anim type / `ART.INI` | `-1` / `0` / `no` / `no` / `Biggest` / `ground` / `no` / `0` | Animation damage cadence, middle explosion, large craters, hide-without-Tiberium, middle frame list, render layer, paired shadow frames and default depth offset. | 26.12.18 |
| `StartAnims*` / `MiddleAnims*` / `EndAnims*` (`Count`/`Delay`/`Minimum`/`Maximum`) / `SpawnsParticle` / `SpawnsParticleOffset` / `NumParticles` | Anim type | (none) / `0,0,0` / `0` | Spawns child animations on start, middle or end events and gas or smoke particles at middle events. | 26.12.18 |
| `NeonFlicker` / `ScreenNoise` / `WeatherForecast` | Anim type | `no` | Neon sign flicker, video screen noise and live weather display animations. | 26.12.20 |
| `StopSound` | VoxelAnim type | (none) | Plays a sound once at the centre when a voxel animation expires or is removed. | 26.12.18 |
| `GrowthMax` / `SpreadMax` / `HealAmount` / `MinSpreadStage` / `SpreadSpawnStage` / `TiberiumHeal` / `Overlay` / `UseSlopes` / `Variety` / `PipIndex` / `PipDrawOrder` / `WeedPipIndex` | Tiberium / `[AudioVisual]` | `50`/`25`/`-1`/`yes`/`1` | Per-Tiberium growth and spread caps, healing, overlay and slope counts and storage pip layout. | 26.12.18 |
| `SpawnsTiberiumCount` / `SpawnsTiberiumRange` / `SpawnsTiberiumScattered` / `SpawnsTiberiumStage` / `SpawnsTiberiumStageFalloff` | Terrain type | `1`/`1`/`no`/`5`/`0.0` | Configures terrain Tiberium spreader count, radius, pattern, initial stage and falloff. | 26.12.18 |
| `IsLightEnabled` / `LightIntensity` / `LightVisibility` / `LightRedTint` / `LightGreenTint` / `LightBlueTint` | Terrain type | `no` / `0` / `5000` / `1,1,1` | Dynamic coloured lighting emitted by terrain objects (night-only in Pacific Northwest). | 26.12.18; 26.12.20 |
| `GasVent` / `Motion` / `MotionAmount` / `Flickers` / `LivingRound` / `RailPillar` / `TrafficSignal` | Terrain type | `no` / (sway) | Gas-vent hazards, HD plant motion styles, flickering street lamps, looping xenoflora, rail pillars and synced traffic lights. | 26.12.20 |
| `AllowedSmudges` / `AllowedTiberiums` / `AllowVeins` / `AllowBuilding` / `WaterTunnel` | Theatre tile set / Overlay | all / all / `yes` / `yes` / `no` | Per-tileset controls for smudges, Tiberium germination, veins, building placement and water tunnels. | 26.12.18–26.12.20 |
| `HalfCliffSet` / `HalfCliffRamps` / `NarrowBridgeSet` / `IsGenerateVeinholesInRMG` / `DryShoreSet` / `DryRiverSet` / `SwampPatchSet` / `BeachPieceSet` / `MountainSet` / `ArchBridgeShare` / `SuspensionBridgeShare` / `DayGain` / `DayContrast` / `EnvFlora` / `[Airports]` / `[Harbors]` `Style` / `[Mountains]` `Peak*` | Theatre INI | (per theatre) | Tile set bindings, RMG veinhole, bridge, mountain, airport and harbour controls, daytime contrast and ambient flora. | 26.12.17–26.12.20 |
| `IdleRate` / `StartIdleFrame` / `IdleFrames` / `WakeAnim` / `WakeAnimRate` / `IdleWakeAnim` / `HideWakeWhenCloaked` / `WaterAlt` / `RoofDeployingAnim` / `UnderRoofDoorAnim` / `VoxelLightAzimuth` / `VoxelLightElevation` / `VoxelShadowOffset` / `Dug` | `ART.INI` / `[AudioVisual]` / `buildings.ini` | (stock) / `10` / `no` / `0,45,6` / `no` | Shape idle loops, moving and idle wakes, water alternate voxels, jumpjet roof door anims, voxel light angles and below-ground 3D building openings. | 26.12.18–26.12.21 |
| `BandBox*` / `HoverHighlightColor` / `UIColor` / `ToolTip*Color` / `TextLabelOutline` / `TextLabelBackgroundTransparency` / `[Pips]` `*Offset` | `UI.INI` | (stock) | Customises selection rectangle styling, hover highlight, per-side native UI and tooltip colours, text label outlines and pip pixel offsets. | 26.12.18 |

## Performance

- **Over 70% smaller install and download sizes**: Full install size drops from `61.82 GiB` to `18.11 GiB` (public package from `53.83 GiB` to `15.20 GiB`), shrinking DEFLATE downloads to `14.93 GiB` (public ZIP, down from `44.60 GiB`), `17.46 GiB` (full ZIP, down from `50.92 GiB`) and `17.41 GiB` across 9 installer slices (down from `28.13 GiB` / 15 slices). Gains come from Zstandard-compressed `TSM3` 3D meshes (with cross-variant prefix compression and half-resolution building auxiliary maps), merged `HDP v4` terrain packs, `.HDG` ground sheets, `MATP v2` / `DEPM v2` material and depth packs, Zstd `TC32` true-colour sprites, BC1 animated cameos, OGG Vorbis music, IMA-ADPCM voice/ambient packs and removal of retired 2D-era leftovers. (26.12.21a)
- **Clean in-place upgrades and bundled notices**: The `26.12.21a` installer automatically clears retired pre-`26.12.21a` `.hdp`/`.hdg`/`.MATP`/`.DEPM` shards, `Music/*.WAV` files and `HD/Voxels` before copying new files so old shards cannot override merged packs (manual ZIP upgraders should extract into a clean folder). Both ZIPs and the installer now ship complete `LICENSE.md`, `NOTICE.md`, `THIRD_PARTY_NOTICES.md` and `OpenTS_THIRD_PARTY_LICENSES/` bundles, including Zstandard and `stb_vorbis` (also credited in-game). (26.12.21a)
- **A third less video memory**: A 4K match on a Tokyo map peaks at about 6.9 GB of video memory instead of 10.6 GB, and one in the Pacific Northwest at about 6.3 GB instead of 9.9 GB. System memory falls by about 1.6 GB and 2.9 GB. (26.12.21a)
- **Room for zooming reserved at the start**: The memory for the large textures of the zoom stops is reserved when a match starts, so your first zoom to 4x over crowded Tokyo streets does not have to wait for it. (26.12.21a)
- **Compressed HD ground sheets**: HD ground sheets now store compressed colour and height data, cutting memory and disk use by more than half and saving roughly 300–350 MB of video memory and 2.5 GB on disk. (26.12.21)
- **Shared 3D model textures**: Models sharing the same texture keep one copy in video memory, saving around 15 MB on Tokyo maps and 64 MB on building-heavy Temperate maps. (26.12.21)
- **Adaptive world supersampling**: Setting **World supersampling** to Auto steps down zoomed lighting and battlefield resolution when frame times exceed 1/60 s and restores full detail after 10 smooth seconds. (26.12.21)
- **Lower busy-town CPU cost**: Shadow outlines, building states and radar panels cache across frames while terrain prep runs in smaller threaded chunks, lowering CPU spikes in dense cities. (26.12.21)
- **Steady VRAM streaming and faster map generation**: The renderer reserves VRAM ahead of scrolling so Pacific Northwest cliffs keep HD ground, evicts HD sprites incrementally instead of all at once and lays out random-map towns faster. (26.12.21)
- **Smoother opening, zooming and placement**: Single-player and skirmish maps wait for 3D models before opening so 2D sprites do not flash first. Mouse-wheel zooming preloads textures without stalling, and structure build-ups read ahead once production starts. (26.12.21)
- **Mission models ready before the start**: Bridges, tunnels, reinforcements and wreck pieces of a campaign mission load before it begins, instead of in the middle of it when a script brings them in. On cards with more than 8 GB, damaged stages and rubble load ahead too. (26.12.21a)
- **Neon signs load in small parts**: The animated sign sheets of Tokyo reach the graphics card a little with every picture, so a street full of signs no longer stops the game for a moment. (26.12.21a)
- **Drawing programs prepared for every theatre**: The game prepares all drawing programs of its current effects before a match, so the first match after an update no longer stops while they are made. (26.12.21a)

## Bugs repaired

- **Abandoned building day and dusk lighting**: Abandoned buildings and the snow on their roofs no longer glow by day or drop suddenly in brightness at dusk. (26.12.21a)
- **Bridge night lighting**: Elevated bridge decks and bridge heads now match the ground's lighting and contrast at every hour instead of glowing at night. (26.12.21a)
- **Tiberium vein night lighting**: 3D Tiberium veins, veinhole mouths and tendrils now take ground lighting at night instead of shining in the dark. (26.12.21a)
- **Damaged civilian window lights and Temple of Nod eye**: Thirteen damaged or snowed civilian buildings no longer borrow misaligned intact window lights, and lit civilian windows stay bright when zoomed out. Missing tower and terminal lights are restored, and the damaged Temple of Nod eye keeps shining. (26.12.21a)
- **Neon and lit signs on garrisoned buildings**: Tokyo neon signs and illuminated station boards paint directly onto 3D building walls behind units and banners. Captured, garrisoned and cloaked buildings keep ownership of their animations so neon stays behind garrison banners. (26.12.21a)
- **Single-pass gate build-up**: Under Definitive rules, placed GDI and Nod gates build up cleanly once without flashing finished first, completing roughly three seconds sooner to match computer players. (26.12.21a)
- **Helipad and heliport aircraft centring**: Vertical-landing 3D aircraft now land cleanly in the centre of GDI and Nod helipads, both four-pad heliports and the Civilian Helipad with matching deck shadows. (26.12.21a)
- **Chem Spray nozzle alignment**: Chem Spray Infantry jets now start at the 3D weapon nozzle in all eight facings whether standing or prone. (26.12.21a)
- **Jump Jet pack alignment**: Jump Jet Infantry flames, heat shimmer and trails now leave directly from both 3D backpack nozzles. (26.12.21a)
- **Soldiers aim at their target**: 3D soldiers no longer snap their upper body backward for a moment when they fire at long range, uphill or at a large structure. (26.12.21a)
- **Soldiers in coloured light**: 3D soldiers, thrown bodies, opened drop pods and flying debris take the coloured light of light posts and of the map, as vehicles and structures do. (26.12.21a)
- **Reaper scene in the seventh Firestorm GDI mission**: The Reaper of the scripted base scene finishes its attack and webs the three soldiers again, so the scenes that follow play. (26.12.21a)
- **Wheeled vehicles and script triggers**: A wheeled vehicle that turns round no longer sets off a trigger beside its way, and triggers it crosses in a curve now fire. (26.12.21a)
- **Attached 3D unit lamps**: Headlights, tail lights and beacons stay locked onto moving 3D turrets, walkers, soldiers and aircraft without lagging behind by a frame. (26.12.20)
- **Single-spiral aircraft crashes**: Shot-down aircraft now fall in one smooth spiral instead of starting a second tumble mid-fall. (26.12.21)
- **Harvester load pips and refinery docking visuals**: Unselected harvester load pips centre cleanly above the vehicle, and 3D refineries visibly lift, pull in and return harvester tanks while rakes extend properly. (26.12.21)
- **Thrown projectile shadows and invisible units**: Thrown discs, chemical canisters and web capsules cast ground shadows again, and previously invisible units and aircraft contrails now render reliably. (26.12.19; 26.12.21)
- **Loading and overwriting saved games**: Loading saves during a mission or skirmish works again via Options and Quick Load, and save filenames longer than 31 characters appear normally. Overwriting keeps the old save safe until writing finishes, and corrupt saves refuse cleanly. (26.12.20–26.12.21)
- **Restored map and AI state after loading**: Loaded games now restore ground passability, building animation links, campaign AI scouting memory, map gas vents and computer repair depot visits. (26.12.20)
- **Restored unit orders and pads after loading**: Loaded games preserve guard posts, heliport pad reservations (even under Stealth Generators), factory build speed bonuses, mid-turn wheeled vehicles and off-map aircraft orders. (26.12.17; 26.12.20–26.12.21)
- **Restored lights, effects and sounds after loading**: Loaded games restore night lamps, neon signs, active EM pulses, Titan barrels, ion-storm hover courses, finished ion strikes and looping sounds. (26.12.20–26.12.21)
- **Restored crowds and kill notices after loading**: Loaded Tokyo games keep crowds and traffic on their streets, non-Tokyo maps clear stray crowds on load, and Sole Survivor announces only new kills after loading. (26.12.20–26.12.21)
- **Tokyo cliffs, lanes and road lines**: Missing inner cliff corners are filled, four-lane wide roads share equal lane widths, and road markings carry smoothly across slope joints. (26.12.21)
- **Tokyo rails, walls, slopes and rocks**: Tokyo commuter and freight trains run on two-rail sleeper track, walls and railings meet cleanly, and slopes, cliff notches and loose rocks use the right models. (26.12.21)
- **Synchronised intersection traffic signals**: Traffic lights at each Tokyo and Pacific Northwest junction now run on one shared clock so cars and pedestrians obey the signals at their corner. (26.12.20–26.12.21)
- **Elevated bridge shading and cliff banks**: Ground, water and units beneath elevated bridges receive proper shade, cliff holes beside narrow bridge ends are closed, and suspension bridge towers and lamps sort steadily. (26.12.20)
- **Railway joints, monorails and bridge huts**: Flat-to-slope railway joints align cleanly, monorails use one continuous track across ground and bridges, and Pacific Northwest bridge heads and repair huts no longer overlap decks. (26.12.21)
- **Seawalls, surf edges and curved shorelines**: Seawall reflections and incoming surf edges blend smoothly, and waterlines curve naturally along river and sea banks. (26.12.20–26.12.21)
- **Slopes, cliff edges and wooden bridge planks**: Dark wedges behind ramp walls, stair-like cliff stripes and dark dots on damaged wooden bridges are gone, while HD slopes gain matching stones and softer lighting from lamps and blasts. (26.12.20–26.12.21)
- **Mountains, vent smoke, birds and rail crossings**: Tall mountain summits stay visible near the lower screen edge, plants remain visible through vent smoke, birds fly above bridges and trees, bird calls stay in Pacific Northwest and unsignalled crossings stay quiet. (26.12.20–26.12.21)
- **Building clipping, clouds, lamps and shadows**: Tall narrow buildings draw without crashing, left-clipped art sorts per pixel, sky clouds move smoothly through zooms, bright lamps no longer bleach objects white and overlapping shadows do not double-darken. (26.12.17; 26.12.21)
- **Structure detail, Nod-owned lights and stack steam**: Zoomed structures keep full detail across state changes, Nod-owned GDI buildings keep their beacons, stray wall sparks and Firestorm dome rings are gone and power-plant steam and refinery flames leave their 3D stacks. (26.12.20–26.12.21)
- **Cloaked rims, order lines and hidden-object outlines**: Friendly cloaked rims stay visible on every terrain, order and laser lines track interpolated 3D unit centres, and **Show hidden objects** ignores units behind other units or bridge steel. (26.12.21)
- **Battlefield double-clicks and menu transitions**: Both clicks of a battlefield double-click register cleanly, menu screens keep the battlefield visible without black flashes, sub-pages clear on return and Campaign, Skirmish and lobby menus preserve your setup. (26.12.20–26.12.21)
- **Map briefings, movies, Nod accents and chat wrapping**: Map names and briefings stay clear of adjacent buttons, victory and defeat movies hide support power cards, Nod menu tiles drop green lines, the Operations map drops tour colours and chat wraps long words safely. (26.12.20–26.12.21)
- **High-ground vision, projectiles and cliff debris**: Elevation sight bonuses keep scaling up to ten cells, homing missiles losing targets explode in place, straight shots launch level and debris bounces accurately off north and west cliffs. (26.12.17)
- **Transports and reinforcements**: Passengers boarding on bridges survive unloading, vehicle transports search directly behind them first, delivered transports finish unloading and unplaced reinforcement members are cleaned up properly. (26.12.17)
- **Tunnels and captured enemy factories**: Maps with more than 128 tunnels route units through every tunnel, vehicles waiting outside a tunnel enter cleanly, and captured enemy factories keep their build cards on the sidebar. (26.12.17; 26.12.20)
- **House colours, triggers and placement checks**: Neutral and Special houses respect map colours, base-attacked house tags all fire, building-exists events count placed structures only and base reach re-checks when placing buildings. (26.12.17–26.12.20)
- **Garrison walls and terrain objects**: Non-square garrisoned buildings place firing points and sandbags along their actual front walls, zero-footprint terrain acts as passable ground cover, multi-cell terrain occupies all its cells and animated terrain loops properly. (26.12.20)
- **Consistent multiplayer visibility and skirmish resets**: Invisible objects behave identically on every machine in network games, and skirmish bridge, ally and takeover toggles reset cleanly between matches. (26.12.20)
- **Wild Tiberian Fiends and Classic rules parity**: Wild Definitive Tiberian Fiends roam their Tiberium fields properly, while Classic and CnCNet rules restore original Floater, crater, veinhole and Tiberium behaviour. (26.12.21)
- **Exit and map-generator crash fixes**: The game no longer crashes on exit when units or trees share cells with structures, and symmetric random maps no longer crash while seeding lakes. (26.12.17; 26.12.21)
- **Match and destruction crash fixes**: Destroying a house cleans up every remaining object, ownerless meteors no longer end network games, and rare crashes on bridge collapses, landing aircraft, lone factory sales and searchlights are fixed. (26.12.20)
- **Archive and map validation**: Damaged optional MIX archives are skipped safely, invalid `spawn.ini` handicap values are refused, maps validate size and malformed rows and unnamed packet maps list under their section name. (26.12.17; 26.12.20)
- **Trigger, route and rules safety**: Runaway recursive triggers and empty team scripts stop cleanly, route retries clear old match corridors and missing or out-of-range rules entries are handled safely. (26.12.20)

## Removed or replaced

- **Paid Orbital Mech Drop removed**: The paid Orbital Mech Drop power added in 26.12.20 is removed from the GDI Drop Pod Node under Definitive rules. The free Elite Orbital Capsule and infantry Drop Pods stay, while the old power remains defined for custom maps and older saves. (26.12.21a)
- **Harvest command bar button removed**: The dedicated **Harvest** button above the command bar when selecting harvesters is removed. The Harvest hotkey and clicking Tiberium fields still work as before. (26.12.21a)
- **Classic 1999 visual mode retired**: Classic 8-bit visual mode and `VisualMode` (`F11`) are retired, keeping HD artwork, 3D buildings and 3D vehicles always on. Legacy `HdArtwork`, `Building3D` and `Vehicle3D` options are removed and ignored, while Garrison art and Zoom detail remain toggleable. (26.12.20–26.12.21)
- **Settled Video picture switches fixed on**: Fifteen settled Video switches — including per-post lamp colours, full sun shading, varied weather, sky clouds, atmospheric effects, low contact shadows and sinking idle Nod laser turrets — are fixed on and removed from Options. (26.12.17)
- **Unused Video switches removed**: Three unused Video switches (`BlendGround`, `VoxelSupersample`, `WaterDepth`) are removed from Options and `SUN.INI`. (26.12.20)
- **Superseded Options and Online controls**: **Stretch movies** is replaced by **Movie filter** and **Movie shape**, **Test voice** is replaced by live slider previews, and **Discord Match** is replaced by **Invite a Friend**. Several minor toggles leave the Options screens while still working in `SUN.INI`. (26.12.17–26.12.20)

## Developer switches and test features

- **HTOL demo airfields and fighters**: Turning on Developer mode (`[Debug] Developer=yes` in `SUN.INI`) and **HTOL demo** under Options > Developer enables 10x5 GDI Airfields, Nod Airstrips, the Nod Fury, the GDI Firehawk X and fixed-wing dogfights. It is off by default and works only in Definitive skirmish matches. (26.12.20)
- **GDI Airfield pad flicker fix**: Under the developer HTOL demo switch, covered bay-pad floors on the 10x5 GDI Airfield no longer flicker. (26.12.21a)
- **Online · Epic test lobby**: Turning on Developer mode and **Epic online lobby** under Options > Developer adds **Online · Epic** in Multiplayer for relay-hosted games with region tags and friend presence. It is off by default, requires legal clearance and needs the Epic relay helper with launch credentials. (26.12.20)
- **Infantry collision physics**: Engine support for deterministic vehicle-vs-infantry crushing, fender glances, cyborg shoving, allied side-stepping and blast knockback is off by default and unset in shipped rules. Modders can enable `[General] InfantryPhysics=yes`, and skirmish players can toggle it in Developer options. (26.12.20)
- **Nose contact weapon rules keys**: Rules keys `TertiaryWhileMoving=yes` and `TertiaryChewsWalls=` support nose-mounted contact weapons that grind adjacent enemies while moving and shred listed enemy walls at 8x damage. Neither key is enabled on the Devil's Tongue or any unit in shipped rules. (26.12.20)
- **Developer dynamics and cliff-jump toggles**: Under Developer mode, skirmish and World Domination Tour players can turn off **Flight dynamics**, **Ground vehicle dynamics** and **Soldiers jump off cliffs** (dynamics stay locked on in multiplayer). (26.12.17; 26.12.20)
- **Developer visual sliders and diagnostics**: Enabling Developer mode also reveals shader strength sliders, an experimental zoom filter, a frame stats overlay and stuck infantry animation logging. (26.12.20)

## Known limits

- **Epic online features need launch credentials**: Epic Private Game, Epic Cloud backup, Restore Saves, Epic friend invites and Online · Epic require the optional Epic helpers plus five Epic Online Services credentials in the launch environment. Without those credentials they report a configuration error and cannot connect. (26.12.20)
- **Map Editor unit saving**: Manually placed infantry and vehicles in the Map Editor cannot be saved to map files yet. Only script changes made on the `F6` screen save into `Maps\Custom`. (26.12.20)
- **Colossal random map size**: The Colossal (480x480) map size is not offered in the interface because matches at that size stay too heavy. Seed files requesting Colossal generate Gigantic (350x350) instead. (26.12.20)
- **3D tunnel mouths and corner ramp walls**: Road, railway and dirt tunnel mouths render as 3D models only in Temperate and Snow, leaving other theatres with 2D tunnel mouths. Walls on uneven corner slopes remain flat pictures. (26.12.21)
- **Video memory thresholds**: Tokyo neon signs use at most 512 MB, and cards with 12 GB or less leave out the finest level of some secondary model textures. Full zoomed lighting steps down automatically when video memory is tight, and Zoom detail disables below 400 MB free. (26.12.17; 26.12.21–26.12.21a)
- **Saved games, rulesets and replays**: Replays play back only in the version that recorded them, and new lobbies run Definitive rules while Classic and CnCNet stay for older saves. Older saves keep their original rules, so Attack Buggy turrets and Drop Pod Node changes apply only to new matches. (26.12.20–26.12.21a)
- **Minor 3D model details**: Destroyed Firestorm Wall rubble still shows the old emitter disc, Pacific Northwest truss and Tokyo narrow bridge heads appear slightly darker than adjoining asphalt, and an Attack Buggy turret aimed straight backward briefly clips its whip antenna. (26.12.21a)
