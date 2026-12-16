# North Africa: the Sahara and the Sahel, from the Atlantic to the Red Sea.
# Free land about 11.2 M km2 (the original Europe map already holds the Mediterranean strip), so the mean
# territory is about 374,000 km2. Provinces are used whole: none is over three times the mean, so no cuts.
# Sides: GDI west (the Atlantic and the western Sahara), Nod east (Libya, the Nile, Chad), as the game's
# Nod has its seat in Cairo. GDI's capital is the Atlas, the western gate; Nod's is Lower Egypt (Cairo).
THEATRE = {
    'token': 'NorthAfrica',
    'axis': (1.0, 0.0),
    'capitals': (0, 23),
    'profiles': {
        'RULE_STRIKE_FORCE_NO_MCV': (8, 12, 14, 26),
        'RULE_ION_BLACKOUT': (2, 5, 11, 25),
        'RULE_MUTATED_HAZARD': (17, 21, 22),
        'RULE_LOWTECH_RECON': (4, 7, 9, 13, 27, 28, 29),
    },
    'islands': (),
    'sea_km': 500,              # Madeira lies about 450 km from the Canaries
    'territories': [
        # 0-4: the Atlantic side
        ('Atlas Mountains', 'Temperate', [('MAR', '*')]),
        ('Atlantic Sahara', 'Desert', [
            ('MAR', 'Guelmim - Es-Semara'), ('MAR', 'Laâyoune - Boujdour - Sakia El Hamra'),
            ('MAR', 'Oued el Dahab'), ('SAH', 'Western Sahara'), ('MRT', 'Dakhlet Nouadhibou'),
            ('ESP', 'Santa Cruz de Tenerife'), ('ESP', 'Las Palmas'), ('PRT', 'Madeira')]),
        ('Tiris', 'Desert', [('MRT', 'Tiris Zemmour')]),
        ('Adrar Atar', 'Desert', [('MRT', 'Adrar'), ('MRT', 'Inchiri')]),
        ('Mauritanian Sahel', 'Desert', [('MRT', '*')]),
        # 5-7: Mali
        ('Taoudenni', 'Desert', [('MLI', 'Timbuktu')]),
        ('Ifoghas', 'Desert', [('MLI', 'Kidal'), ('MLI', 'Gao')]),
        ('Mande', 'Temperate', [('MLI', '*')]),
        # 8-10: Niger
        ('Air and Tenere', 'Desert', [('NER', 'Agadez')]),
        ('Niger Valley', 'Temperate', [('NER', 'Tahoua'), ('NER', 'Tillabéri'), ('NER', 'Niamey'), ('NER', 'Dosso')]),
        ('Damagaram', 'Temperate', [('NER', 'Zinder'), ('NER', 'Maradi'), ('NER', 'Diffa')]),
        # 11-13: Chad
        ('Tibesti', 'Desert', [('TCD', 'Tibesti'), ('TCD', 'Borkou')]),
        ('Wadai', 'Desert', [('TCD', 'Ennedi'), ('TCD', 'Wadi Fira'), ('TCD', 'Ouaddaï'), ('TCD', 'Sila'), ('TCD', 'Salamat')]),
        ('Chari Basin', 'Temperate', [('TCD', '*')]),
        # 14-17: Algeria
        ('Tindouf Hamada', 'Desert', [('DZA', 'Tindouf'), ('DZA', 'Béchar')]),
        ('Touat', 'Desert', [('DZA', 'Adrar')]),
        ('Grand Erg Oriental', 'Desert', [('DZA', 'Ouargla'), ('DZA', 'Ghardaïa'), ('DZA', 'Illizi'), ('LBY', 'Ghadamis')]),
        ('Ahaggar', 'Desert', [('DZA', 'Tamanghasset')]),
        # 18-21: Libya
        ('Cyrenaica', 'Temperate', [
            ('LBY', 'Al Jabal al Akhdar'), ('LBY', 'Al Marj'), ('LBY', 'Al Qubbah'), ('LBY', 'Benghazi'),
            ('LBY', 'Al Butnan'), ('LBY', 'Ajdabiya')]),
        ('Gulf of Sirte', 'Desert', [
            ('LBY', 'Surt'), ('LBY', 'Al Jufrah'), ('LBY', 'Misratah'), ('LBY', 'Mizdah'), ('LBY', "Ash Shati'")]),
        ('Fezzan', 'Desert', [('LBY', 'Sabha'), ('LBY', 'Wadi al Hayaa'), ('LBY', 'Ghat'), ('LBY', 'Murzuq')]),
        ('Kufra', 'Desert', [('LBY', 'Al Kufrah')]),
        # 22-24: Egypt
        ('Western Desert', 'Desert', [('EGY', 'Matruh'), ('EGY', 'Al Wadi at Jadid')]),
        ('Lower Egypt', 'Temperate', [
            ('EGY', 'Dumyat'), ('EGY', 'Kafr ash Shaykh'), ('EGY', 'Bur Sa`id'), ('EGY', 'Ad Daqahliyah'),
            ('EGY', 'Al Iskandariyah'), ('EGY', 'Al Gharbiyah'), ('EGY', 'Al Buhayrah'), ('EGY', 'Ash Sharqiyah'),
            ('EGY', 'Al Isma`iliyah'), ('EGY', 'Al Minufiyah'), ('EGY', "Shamal Sina'"), ('EGY', 'Al Qalyubiyah'),
            ('EGY', 'Al Qahirah'), ('EGY', 'As Suways'), ('EGY', 'Al Fayyum'), ('EGY', 'Bani Suwayf'),
            ('EGY', 'Al Jizah'), ('EGY', "Janub Sina'")]),
        ('Upper Egypt', 'Desert', [
            ('EGY', 'Al Minya'), ('EGY', 'Asyut'), ('EGY', 'Suhaj'), ('EGY', 'Luxor'), ('EGY', 'Qina'),
            ('EGY', 'Aswan'), ('EGY', 'Al Bahr al Ahmar'), ('BRT', 'Bir Tawil')]),
        # 25-29: Sudan
        ('Nubia', 'Desert', [('SDN', 'Northern'), ('SDN', 'River Nile')]),
        ('Red Sea Hills', 'Desert', [('SDN', 'Red Sea'), ('SDN', 'Kassala')]),
        ('Gezira', 'Temperate', [
            ('SDN', 'Khartoum'), ('SDN', 'Gezira'), ('SDN', 'Sennar'), ('SDN', 'White Nile'),
            ('SDN', 'Blue Nile'), ('SDN', 'Gedarif')]),
        ('Kordofan', 'Temperate', [('SDN', 'North Kordufan'), ('SDN', 'South Kordufan')]),
        ('Darfur', 'Desert', [
            ('SDN', 'North Darfur'), ('SDN', 'Western Darfur'), ('SDN', 'Central Darfur'),
            ('SDN', 'Eastern Darfur'), ('SDN', 'Southern Darfur')]),
    ],
}
