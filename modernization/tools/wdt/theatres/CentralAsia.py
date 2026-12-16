# Central Asia: Kazakhstan, Uzbekistan, Turkmenistan, Kyrgyzstan, Tajikistan, Afghanistan, Mongolia.
# GDI holds the north-east (Mongolia and the Kazakh steppe), Nod the south-west (Caspian, Turan, Hindu Kush).
THEATRE = {
    'token': 'CentralAsia',
    'axis': (-1.0, 1.0),
    'capitals': (27, 23),       # GDI: Orkhon Valley, Nod: Hindu Kush
    'profiles': {
        'RULE_STRIKE_FORCE_NO_MCV': (14, 21, 24, 29),   # Pamir, Sistan, Mongol Altai, Gobi
        'RULE_ION_BLACKOUT': (8, 13, 15, 17),           # Betpak-Dala, Tian Shan, Kyzylkum, Kopet Dag
        'RULE_MUTATED_HAZARD': (5, 9, 18),              # Irtysh Plain, Aralkum, Karakum
        'RULE_LOWTECH_RECON': (0, 1, 2, 3, 20, 25, 28), # Pre-Caspian, Ustyurt, Mugodzhar, Turgay, Herat, Uvs Basin, Eastern Steppe
    },
    'islands': (),
    'links': ((24, 6),),        # Mongol Altai to Rudny Altai: the two ranges meet near Tavan Bogd
    'territories': [
        # 0-11: Kazakhstan's steppe, deserts and mountains
        ('Pre-Caspian', 'Temperate', [('KAZ', 'Atyrau'), ('KAZ', 'West Kazakhstan')]),
        ('Ustyurt', 'Desert', [('KAZ', 'Mangghystau'), ('UZB', 'Karakalpakstan')]),
        ('Mugodzhar', 'Temperate', [('KAZ', 'Aqt\u00f6be')]),
        ('Turgay', 'Temperate', [('KAZ', 'Qostanay')]),
        ('Ishim Steppe', 'Temperate', [('KAZ', 'Aqmola'), ('KAZ', 'Astana'), ('KAZ', 'North Kazakhstan')]),
        ('Irtysh Plain', 'Temperate', [('KAZ', 'Pavlodar'), ('KAZ', 'East Kazakhstan', {'lon': (None, 82.5)})]),
        ('Rudny Altai', 'Taiga', [('KAZ', 'East Kazakhstan', {'lon': (82.5, None)})]),
        ('Saryarka', 'Temperate', [('KAZ', 'Qaraghandy', {'lat': (48.0, None)})]),
        ('Betpak-Dala', 'Desert', [('KAZ', 'Qaraghandy', {'lat': (None, 48.0)})]),
        ('Aralkum', 'Desert', [('KAZ', 'Qyzylorda'), ('KAB', '*')]),
        ('Semirechye', 'Temperate', [('KAZ', 'Almaty'), ('KAZ', 'Almaty City')]),
        ('Turkestan', 'Temperate', [('KAZ', 'Zhambyl'), ('KAZ', 'South Kazakhstan')]),
        # 12-18: the Tian Shan, the Fergana valley, the Pamirs and the deserts of Turan
        ('Fergana Valley', 'Temperate', [('UZB', 'Namangan'), ('UZB', 'Andijon'), ('UZB', 'Ferghana'),
                                         ('KGZ', 'Osh'), ('KGZ', 'Jalal-Abad'), ('KGZ', 'Batken')]),
        ('Tian Shan', 'Tundra', [('KGZ', 'Bishkek'), ('KGZ', 'Chuy'), ('KGZ', 'Talas'),
                                 ('KGZ', 'Ysyk-K\u00f6l'), ('KGZ', 'Naryn')]),
        ('Pamir', 'Tundra', [('TJK', 'Gorno-Badakhshan'), ('AFG', 'Badakhshan')]),
        ('Kyzylkum', 'Desert', [('UZB', 'Navoi'), ('UZB', 'Bukhoro'), ('UZB', 'Khorezm')]),
        ('Sogdiana', 'Temperate', [('UZB', 'Samarkand'), ('UZB', 'Jizzakh'), ('UZB', 'Sirdaryo'), ('UZB', 'UZB-372'),
                                   ('UZB', 'UZB-4828'), ('UZB', 'Kashkadarya'), ('TJK', 'Leninabad')]),
        ('Kopet Dag', 'Desert', [('TKM', 'Ahal'), ('TKM', 'Balkan')]),
        ('Karakum', 'Desert', [('TKM', 'Tashauz'), ('TKM', 'Chardzhou'), ('TKM', 'Mary')]),
        # 19-23: Afghanistan and its northern foreland
        ('Bactria', 'Temperate', [('AFG', 'Kunduz'), ('AFG', 'Jawzjan'), ('AFG', 'Takhar'), ('AFG', 'Balkh'),
                                  ('AFG', 'Faryab'), ('AFG', 'Samangan'), ('AFG', 'Baghlan'), ('AFG', 'Sari Pul'),
                                  ('UZB', 'Surkhandarya'), ('TJK', 'Khatlon'), ('TJK', 'Tadzhikistan Territories'),
                                  ('TJK', 'Dushanbe')]),
        ('Herat', 'Desert', [('AFG', 'Hirat'), ('AFG', 'Badghis'), ('AFG', 'Ghor')]),
        ('Sistan', 'Desert', [('AFG', 'Farah'), ('AFG', 'Nimroz'), ('AFG', 'Hilmand')]),
        ('Kandahar', 'Desert', [('AFG', 'Kandahar'), ('AFG', 'Zabul'), ('AFG', 'Paktika'), ('AFG', 'Ghazni')]),
        ('Hindu Kush', 'Temperate', [('AFG', '*')]),
        # 24-29: Mongolia
        ('Mongol Altai', 'Tundra', [('MNG', 'Bayan-\u00d6lgiy'), ('MNG', 'Hovd'), ('MNG', 'Govi-Altay')]),
        ('Uvs Basin', 'Taiga', [('MNG', 'Uvs'), ('MNG', 'Dzavhan'), ('MNG', 'H\u00f6vsg\u00f6l')]),
        ('Khangai', 'Temperate', [('MNG', 'Arhangay'), ('MNG', 'Bayanhongor'), ('MNG', '\u00d6v\u00f6rhangay')]),
        ('Orkhon Valley', 'Temperate', [('MNG', 'Selenge'), ('MNG', 'Darhan-Uul'), ('MNG', 'Orhon'), ('MNG', 'Bulgan'),
                                        ('MNG', 'T\u00f6v'), ('MNG', 'Ulaanbaatar'), ('MNG', 'Gov\u012d-S\u00fcmber')]),
        ('Eastern Steppe', 'Temperate', [('MNG', 'Dornod'), ('MNG', 'S\u00fchbaatar'), ('MNG', 'Hentiy')]),
        ('Gobi', 'Desert', [('MNG', '\u00d6mn\u00f6govi'), ('MNG', 'Dornogovi'), ('MNG', 'Dundgovi')]),
    ],
}
