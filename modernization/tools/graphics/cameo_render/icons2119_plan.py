"""icons2119_plan -- the selection icons wave 2100 lane icons-2119 makes, one row per icon.

Columns: batch | stem (the new art Cameo= value and Cameos/<STEM>.PNG) | how the reference is drawn | art image |
faction backdrop | rules types that show it | label. Types that share one art image share one icon, because the engine
reads Cameo= from the art section of the image (TechnoTypeClass::Read_INI). Built from icons2119_inventory.py:
every selectable type whose stem has neither a Cameos PNG nor a classic SHP. Batch order: tech structures first.
DESC (subject descriptions written from the reference sprites) lives in icons2119_prompts.py.
"""
TABLE = """
tech|CAHOSPICON|building|CAHOSP|bg_forgotten_ground|CAHOSP|Tech Hospital
tech|CTDAMICON|building|CTDAM|bg_forgotten_ground|CTDAM|Dam
tech|MECHBAYICON|building|CITY19|bg_forgotten_ground|CITY19,ABAN16|Tech Mech Bay
tech|CA0008ICON|building|CA0008|bg_forgotten_ground|CA0008|Mutant Hovel
tech|CAARMRICON|building|CAARMR|bg_forgotten_ground|CAARMR|Civilian Armory
tech|CAARAYICON|building|CAARAY|bg_forgotten_ground|CAARAY,CASENSOR|Civilian Array
tech|GAOLDCC3ICON|building|GAOLDCC3|bg_forgotten_ground|GAOLDCC3,CAOLDWF|Abandoned War Factory
special|GACNSTICON|building|GACNST|bg_forgotten_ground|GACNST|Construction Yard
special|NTPYRAICON|building|NTPYRA|bg_nod_ground|NTPYRA|NOD Pyramid
special|GAICBMICON|building|GAICBM|bg_forgotten_ground|GAICBM|Deployed ICBM
special|GAOLDCC1ICON|building|GAOLDCC1|bg_forgotten_ground|GAOLDCC1|Old Construction Yard
special|GAOLDCC2ICON|building|GAOLDCC2|bg_forgotten_ground|GAOLDCC2|Old Temple
special|GAOLDCC4ICON|building|GAOLDCC4|bg_forgotten_ground|GAOLDCC4|Old Refinery
special|GAOLDCC5ICON|building|GAOLDCC5|bg_forgotten_ground|GAOLDCC5|Old Advanced Power Plant
special|GAOLDCC6ICON|building|GAOLDCC6|bg_forgotten_ground|GAOLDCC6|Old Silos
special|GAKODKICON|building|GAKODK|bg_gdi_ground|GAKODK|GDI Kodiak
special|NAMNTKICON|building|NAMNTK|bg_nod_ground|NAMNTK|NOD Montauk
special|UFOICON|building|UFO|bg_forgotten_ground|UFO|Scrin Ship
special|CKODIAKICON|building|C_KODIAK|bg_forgotten_ground|C_KODIAK|Kodiak Crash
special|DEFDICON|building|DEFD|bg_forgotten_ground|DDEFD|Core Defender
special|OBL2ICON|building|OBL2|bg_forgotten_ground|AAOB|Obelisk of Darkness
special|COREICON|building|CORE|bg_forgotten_ground|CORE|Cabal Core
special|OBL1ICON|building|OBL1|bg_forgotten_ground|CROB|CABAL Obelisk
special|GADROPICON|building|GADROP|bg_gdi_ground|GADROP|Dropship Bay
civilian|CITY01ICON|building|CITY01|bg_forgotten_ground|CITY01|Connelly Court Apts.
civilian|CITY02ICON|building|CITY02|bg_forgotten_ground|CITY02|Lightner's Luxury Suites
civilian|CITY03ICON|building|CITY03|bg_forgotten_ground|CITY03|Office Building
civilian|CITY04ICON|building|CITY04|bg_forgotten_ground|CITY04|Westwood Stock Exchange
civilian|CITY05ICON|building|CITY05|bg_forgotten_ground|CITY05|Daily Sun Times
civilian|CITY06ICON|building|CITY06|bg_forgotten_ground|CITY06|YEO-CA Cola Corp.
civilian|CITY07ICON|building|CITY07|bg_forgotten_ground|CITY07|Urban Housing
civilian|CITY08ICON|building|CITY08|bg_forgotten_ground|CITY08|Yee's Discount Liquor
civilian|CITY09ICON|building|CITY09|bg_forgotten_ground|CITY09|Abandoned Warehouse
civilian|CITY10ICON|building|CITY10|bg_forgotten_ground|CITY10|Urban Storefront
civilian|CITY11ICON|building|CITY11|bg_forgotten_ground|CITY11|Ambrose Lounge
civilian|CITY12ICON|building|CITY12|bg_forgotten_ground|CITY12|Bostic Tower
civilian|CITY13ICON|building|CITY13|bg_forgotten_ground|CITY13|Hewitt Hair Salon
civilian|CITY14ICON|building|CITY14|bg_forgotten_ground|CITY14|Business Offices
civilian|CITY15ICON|building|CITY15|bg_forgotten_ground|CITY15|2nd National Bank
civilian|CITY16ICON|building|CITY16|bg_forgotten_ground|CITY16|Highrise Hotel
civilian|CITY17ICON|building|CITY17|bg_forgotten_ground|CITY17|The Projects
civilian|CITY18ICON|building|CITY18|bg_forgotten_ground|CITY18|Archer Asylum
civilian|ABAN01ICON|building|ABAN01|bg_forgotten_ground|ABAN01|WS Logging Company
civilian|ABAN02ICON|building|ABAN02|bg_forgotten_ground|ABAN02|Pannullo Hacienda
civilian|ABAN03ICON|building|ABAN03|bg_forgotten_ground|ABAN03|Abandoned Factory
civilian|ABAN04ICON|building|ABAN04|bg_forgotten_ground|ABAN04|City Hall
civilian|ABAN05ICON|building|ABAN05|bg_forgotten_ground|ABAN05|Hunting Lodge
civilian|ABAN06ICON|building|ABAN06|bg_forgotten_ground|ABAN06|Local Inn & Lodging
civilian|ABAN08ICON|building|ABAN08|bg_forgotten_ground|ABAN08|Abandoned Wharehouse
civilian|ABAN09ICON|building|ABAN09|bg_forgotten_ground|ABAN09|Tall's Residence
civilian|ABAN10ICON|building|ABAN10|bg_forgotten_ground|ABAN10|Denzil's Last Chance Motel
civilian|ABAN11ICON|building|ABAN11|bg_forgotten_ground|ABAN11|Miele Manor
civilian|ABAN12ICON|building|ABAN12|bg_forgotten_ground|ABAN12|Kettler's Place
civilian|ABAN13ICON|building|ABAN13|bg_forgotten_ground|ABAN13|Long's Home
civilian|ABAN14ICON|building|ABAN14|bg_forgotten_ground|ABAN14|Local Store
civilian|ABAN15ICON|building|ABAN15|bg_forgotten_ground|ABAN15|Adam's House
civilian|CITY20ICON|building|CITY20|bg_forgotten_ground|CITY20,ABAN17|Gas Pump
civilian|CITY21ICON|building|CITY21|bg_forgotten_ground|CITY21,ABAN18|Gas Station Sign
civilian|CITY22ICON|building|CITY22|bg_forgotten_ground|CITY22,ABAN07|Church
civilian|CTVEGAICON|building|CTVEGA|bg_forgotten_ground|CTVEGA|Vega's Pyramid
civilian|CA0001ICON|building|CA0001|bg_forgotten_ground|CA0001|Rade's Roadhouse
civilian|CA0002ICON|building|CA0002|bg_forgotten_ground|CA0002|Sandberg and Son's
civilian|CA0003ICON|building|CA0003|bg_forgotten_ground|CA0003|Temp Housing
civilian|CA0004ICON|building|CA0004|bg_forgotten_ground|CA0004|Waystation
civilian|CA0005ICON|building|CA0005|bg_forgotten_ground|CA0005|Ferbie's 4 Sale
civilian|CA0006ICON|building|CA0006|bg_forgotten_ground|CA0006|Deluxe Accomodations
civilian|CA0007ICON|building|CA0007|bg_forgotten_ground|CA0007|Field Generator
civilian|CA0009ICON|building|CA0009|bg_forgotten_ground|CA0009|Subterranean Dwelling
civilian|CA0010ICON|building|CA0010|bg_forgotten_ground|CA0010|Leary Traveller Inn
civilian|CA0011ICON|building|CA0011|bg_forgotten_ground|CA0011|Water Tank
civilian|CA0012ICON|building|CA0012|bg_forgotten_ground|CA0012|Greenhouse
civilian|CA0013ICON|building|CA0013|bg_forgotten_ground|CA0013|Water Purifier
civilian|CA0014ICON|building|CA0014|bg_forgotten_ground|CA0014|Observation Tower
civilian|CA0015ICON|building|CA0015|bg_forgotten_ground|CA0015|Port-A-Shack
civilian|CA0016ICON|building|CA0016|bg_forgotten_ground|CA0016|D's Dog House
civilian|CA0017ICON|building|CA0017|bg_forgotten_ground|CA0017|Energy Transformer
civilian|SOLARICON|building|CA0018|bg_forgotten_ground|CA0018,CA0019,CA0020,CA0021|Solar Panel
civilian|CAPYR01ICON|building|CAPYR01|bg_forgotten_ground|CAPYR01|Pyramid
civilian|CAPYR02ICON|building|CAPYR02|bg_forgotten_ground|CAPYR02|Pyramid
civilian|CAPYR03ICON|building|CAPYR03|bg_forgotten_ground|CAPYR03|Pyramid
vehicle|CARICON|voxel|CAR|bg_forgotten_ground|CAR|Automobile
vehicle|BUSICON|voxel|BUS|bg_forgotten_ground|BUS|School Bus
vehicle|WINIICON|voxel|WINI|bg_forgotten_ground|WINI|Recreational Vehicle
vehicle|PICKICON|voxel|PICK|bg_forgotten_ground|PICK|Pickup Truck
vehicle|HORVICON|voxel|HORV|bg_forgotten_ground|HORV|Harvester
vehicle|MONOENGICON|voxel|MONOENG|bg_forgotten_ground|LOCOMOTIVE|Locomotive
vehicle|MONOCARICON|voxel|MONOCAR|bg_forgotten_ground|TRAINCAR|Train Car
vehicle|JEEPICON|voxel|JEEP|bg_forgotten_ground|JEEP|JEEP
vehicle|TRUCKAICON|voxel|TRUCKA|bg_forgotten_ground|TRUCKA|Truck
vehicle|TRUCKBICON|voxel|TRUCKB|bg_forgotten_ground|TRUCKB|Truck (loaded)
vehicle|VISSMLICON|shp|VISSML|bg_forgotten_ground|VISC_SML|Baby Visceroid
vehicle|VISLRGICON|shp|VISLRG|bg_forgotten_ground|VISC_LRG|Adult Visceroid
vehicle|ICBMICON|voxel|ICBM|bg_gdi_ground|ICBM|Missile Launcher
vehicle|CARGOCARICON|voxel|CARGOCAR|bg_forgotten_ground|CARGOCAR|Cargo Car
vehicle|FLOATERICON|shp|FLOATER|bg_forgotten_ground|JFISH|Tiberium Floater
vehicle|FTNKICON|voxel|FTNK|bg_forgotten_ground|FLMTNK|Flame Tank
vehicle|DEFENDERICON|shp|DEFENDER|bg_forgotten_ground|DEFENDER|Core Defender
infantry|CIV1ICON|infantry|CIV1|bg_forgotten_ground|CIV1,CIV4|Civilian
infantry|CIV2ICON|infantry|CIV2|bg_forgotten_ground|CIV2,CIV5|Civilian
infantry|CIV3ICON|infantry|CIV3|bg_forgotten_ground|CIV3,CTECH,CIV6|Civilian
infantry|DOGGIEICON|infantry|DOGGIE|bg_forgotten_ground|DOGGIE|Tiberian Fiend
infantry|OXANNAICON|infantry|OXANNA|bg_nod_ground|OXANNA|Oxanna
infantry|TRATOSICON|infantry|TRATOS|bg_forgotten_ground|TRATOS|Tratos
"""

BATCHES = ['tech', 'special', 'civilian', 'vehicle', 'infantry']
ICONS = []
for _line in TABLE.strip().splitlines():
    _b, _stem, _kind, _image, _bd, _types, _label = _line.split('|')
    ICONS.append({'batch': _b, 'stem': _stem, 'kind': _kind, 'image': _image, 'backdrop': _bd,
                  'types': _types.split(','), 'label': _label,
                  'hsv': None if _bd == 'bg_forgotten_ground' else ('GDI' if 'gdi' in _bd else 'Nod')})
