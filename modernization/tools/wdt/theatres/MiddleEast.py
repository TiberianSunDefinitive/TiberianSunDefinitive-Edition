# Middle East: the Arabian peninsula, the Levant beyond the original Europe map, Iraq, Iran, Cyprus and the Caucasus.
# The original Europe map's Dardanelles and Mesopotamia already hold Turkey and the strip of Syria, Iraq and Armenia
# beside it; this table takes the rest. GDI holds the north and east (the Caucasus, Iran, northern Iraq, the Syrian
# steppe), Nod holds Arabia and the Levant coast, with its capital at Najd in the middle of the peninsula (moved
# there from the Hejaz on the owner's word, 2026-12-15).
THEATRE = {
    'token': 'MiddleEast',
    'axis': (-0.3, 1.0),
    'capitals': (3, 20),        # Elburz (Tehran), Najd (Riyadh)
    'profiles': {
        'RULE_STRIKE_FORCE_NO_MCV': (9, 15, 19, 24),
        'RULE_ION_BLACKOUT': (0, 5, 17, 22),
        'RULE_MUTATED_HAZARD': (6, 11, 14),
        'RULE_LOWTECH_RECON': (8, 16, 25, 26, 27, 28, 29),
    },
    'islands': (16,),
    'links': ((7, 25),),        # Fars to the Trucial Coast across the Strait of Hormuz
    'notes': 'Saudi Arabia is cut along 22 N and 53 E (the edge of the Empty Quarter and the Emirates).',
    'territories': [
        ('Caucasus', 'Temperate', [('GEO', '*')]),
        ('Kura-Araxes', 'Temperate', [('ARM', '*'), ('AZE', '*')]),
        ('Azarbaijan', 'Temperate', [('IRN', 'Ardebil'), ('IRN', 'East Azarbaijan'), ('IRN', 'West Azarbaijan'), ('IRN', 'Zanjan'), ('IRN', 'Kordestan')]),
        ('Elburz', 'Temperate', [('IRN', 'Gilan'), ('IRN', 'Mazandaran'), ('IRN', 'Golestan'), ('IRN', 'Alborz'), ('IRN', 'Qazvin'), ('IRN', 'Tehran'), ('IRN', 'Semnan')]),
        ('Khorasan', 'Desert', [('IRN', 'Razavi Khorasan'), ('IRN', 'North Khorasan'), ('IRN', 'South Khorasan')]),
        ('Zagros', 'Temperate', [('IRN', 'Kermanshah'), ('IRN', 'Hamadan'), ('IRN', 'Lorestan'), ('IRN', 'Ilam'), ('IRN', 'Markazi'), ('IRN', 'Qom'), ('IRN', 'Khuzestan')]),
        ('Central Iran', 'Desert', [('IRN', 'Esfahan'), ('IRN', 'Yazd'), ('IRN', 'Chahar Mahall and Bakhtiari')]),
        ('Fars', 'Desert', [('IRN', 'Fars'), ('IRN', 'Bushehr'), ('IRN', 'Kohgiluyeh and Buyer Ahmad'), ('IRN', 'Hormozgan')]),
        ('Kerman', 'Desert', [('IRN', 'Kerman')]),
        ('Sistan-Makran', 'Desert', [('IRN', 'Sistan and Baluchestan')]),
        ('Upper Tigris', 'Temperate', [('IRQ', 'Ninawa'), ('IRQ', 'Arbil'), ('IRQ', 'As-Sulaymaniyah'), ('IRQ', "At-Ta'mim"), ('IRQ', 'Sala ad-Din'), ('IRQ', 'Diyala')]),
        ('Babylonia', 'Desert', [('IRQ', 'Baghdad'), ('IRQ', 'Wasit'), ('IRQ', 'Babil'), ('IRQ', "Karbala'"), ('IRQ', 'Al-Qādisiyyah'), ('IRQ', 'An-Najaf'), ('IRQ', 'Al-Muthannia')]),
        ('Marshlands', 'Temperate', [('IRQ', 'Maysan'), ('IRQ', 'Dhi-Qar'), ('IRQ', 'Al-Basrah'), ('KWT', '*')]),
        ('Levant', 'Temperate', [('LBN', '*'), ('ISR', '*'), ('PSX', '*'), ('SYR', 'Damascus'), ('SYR', 'Rif Dimashq'), ('SYR', 'Quneitra'), ('SYR', 'UNDOF'), ('SYR', 'Dar`a'), ('SYR', "As Suwayda'"),
                                       ('JOR', 'Irbid'), ('JOR', 'Ajlun'), ('JOR', 'Jarash'), ('JOR', 'Balqa'), ('JOR', 'Madaba'), ('JOR', 'Karak'), ('JOR', 'Tafilah'), ('JOR', 'Amman'), ('JOR', 'Mafraq'), ('JOR', 'Zarqa')]),
        ('Syrian Steppe', 'Desert', [('SYR', '*')]),
        ('Hamad', 'Desert', [('IRQ', 'Al-Anbar')]),
        ('Cyprus', 'Temperate', [('CYP', '*'), ('CYN', '*'), ('CNM', '*'), ('ESB', '*'), ('WSB', '*')]),
        ('Hejaz', 'Desert', [('SAU', 'Al Madinah'), ('SAU', 'Makkah')]),
        ('Midian', 'Desert', [('SAU', 'Tabuk'), ('SAU', 'Al Jawf'), ('JOR', 'Ma`an'), ('JOR', 'Aqaba')]),
        ('Nafud', 'Desert', [('SAU', 'Al Hudud ash Shamaliyah'), ('SAU', "Ha'il")]),
        ('Najd', 'Desert', [('SAU', 'Al Quassim'), ('SAU', 'Ar Riyad', {'lat': (22.0, None)})]),
        ('Asir', 'Temperate', [('SAU', '`Asir'), ('SAU', 'Al Bahah'), ('SAU', 'Jizan')]),
        ('Wadi Dawasir', 'Desert', [('SAU', 'Najran'), ('SAU', 'Ar Riyad', {'lat': (None, 22.0)})]),
        ('Hasa', 'Desert', [('SAU', 'Ash Sharqiyah', {'lat': (22.0, None), 'lon': (None, 53.0)})]),
        ('Empty Quarter', 'Desert', [('SAU', 'Ash Sharqiyah', {'lat': (None, 22.0)})]),
        ('Trucial Coast', 'Desert', [('ARE', '*'), ('QAT', '*'), ('BHR', '*'), ('OMN', 'Musandam'), ('SAU', 'Ash Sharqiyah', {'lat': (22.0, None), 'lon': (53.0, None)})]),
        ('Hajar', 'Desert', [('OMN', 'Al Buraymi'), ('OMN', 'Al Batnah North'), ('OMN', 'Al Batnah South'), ('OMN', 'Muscat'), ('OMN', 'Al Dhahira'), ('OMN', 'Ash Sharqiyah North'), ('OMN', 'Ad Dakhliyah'), ('OMN', 'Al Wusta'), ('OMN', 'Ash Sharqiyah South')]),
        ('Dhofar', 'Desert', [('OMN', 'Dhofar'), ('YEM', 'Al Mahrah')]),
        ('Yemen Highlands', 'Temperate', [('YEM', '*')]),
        ('Hadramawt', 'Desert', [('YEM', 'Hadramawt'), ('YEM', 'Shabwah')]),
    ],
}
