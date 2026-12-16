# Russia: the Russian Federation beyond the original Europe and East Asia maps.
# Ground: GDI holds European Russia, the Urals and the west Siberian lowland; Nod holds the Yenisei east to the Pacific.
THEATRE = {
    'token': 'Russia',
    'axis': (1.0, 0.0),             # longitude counted on past 180: GDI west, Nod east
    'capitals': (3, 24),            # (GDI: Muscovy, Nod: Lena Valley)
    'profiles': {
        'RULE_STRIKE_FORCE_NO_MCV': (1, 10, 17, 20),   # Pechora, Yamal, Tunguska, Laptev Coast
        'RULE_ION_BLACKOUT': (7, 13, 28, 29),          # Don and Caucasus, Altai, Chukotka, Kamchatka
        'RULE_MUTATED_HAZARD': (0, 9, 15),             # White Sea Coast, Southern Urals, Taymyr
        'RULE_LOWTECH_RECON': (11, 16, 21, 23, 25, 26, 27),  # Middle Ob, Lower Yenisei, Okhotsk, Vilyuy Plateau,
                                                       # Transbaikal, Sakhalin, Kolyma
    },
    'islands': (26,),               # Sakhalin
    'sea_km': 600,
    'territories': [
        # --- European Russia and the Urals ---
        ('White Sea Coast', 'Taiga', [('RUS', 'Murmansk'), ('RUS', 'Karelia'), ("RUS", "Arkhangel'sk"),
                                      ('RUS', 'Leningrad'), ('RUS', 'City of St. Petersburg')]),                # 0
        ('Pechora', 'Tundra', [('RUS', 'Nenets'), ('RUS', 'Komi')]),                                           # 1
        ('Valdai', 'Taiga', [('RUS', 'Novgorod'), ('RUS', 'Pskov'), ('RUS', "Tver'"), ('RUS', 'Smolensk'),
                             ('RUS', 'Vologda')]),                                                              # 2
        ('Muscovy', 'Temperate', [('RUS', 'Moskva'), ('RUS', 'Moskovskaya'), ('RUS', 'Kaluga'), ('RUS', 'Tula'),
                                  ('RUS', "Ryazan'"), ('RUS', 'Vladimir'), ('RUS', 'Ivanovo'),
                                  ('RUS', "Yaroslavl'"), ('RUS', 'Kostroma')]),                                 # 3
        ('Black Earth', 'Temperate', [('RUS', 'Bryansk'), ('RUS', 'Orel'), ('RUS', 'Kursk'), ('RUS', 'Belgorod'),
                                      ('RUS', 'Lipetsk'), ('RUS', 'Voronezh'), ('RUS', 'Tambov'),
                                      ('RUS', 'Penza'), ('RUS', 'Mordovia')]),                                  # 4
        ('Middle Volga', 'Temperate', [('RUS', 'Nizhegorod'), ('RUS', 'Chuvash'), ('RUS', 'Mariy-El'),
                                       ('RUS', 'Tatarstan'), ("RUS", "Ul'yanovsk"), ('RUS', 'Samara'),
                                       ('RUS', 'Kirov'), ('RUS', 'Udmurt')]),                                   # 5
        ('Lower Volga', 'Desert', [('RUS', 'Saratov'), ('RUS', 'Volgograd'), ("RUS", "Astrakhan'"),
                                   ('RUS', 'Kalmyk')]),                                                         # 6
        ('Don and Caucasus', 'Temperate', [('RUS', 'Rostov'), ('RUS', 'Krasnodar'), ('RUS', 'Adygey'),
                                           ("RUS", "Stavropol'"), ('RUS', 'Karachay-Cherkess'),
                                           ('RUS', 'Kabardin-Balkar'), ('RUS', 'Chechnya'),
                                           ('RUS', 'North Ossetia'), ('RUS', 'Ingush'), ('RUS', 'Dagestan')]),  # 7
        ('Middle Urals', 'Taiga', [("RUS", "Perm'"), ('RUS', 'Sverdlovsk')]),                                  # 8
        ('Southern Urals', 'Temperate', [('RUS', 'Bashkortostan'), ('RUS', 'Orenburg'), ('RUS', 'Chelyabinsk'),
                                         ('RUS', 'Kurgan')]),                                                   # 9
        # --- West Siberia ---
        ('Yamal', 'Tundra', [('RUS', 'Yamal-Nenets')]),                                                         # 10
        ('Middle Ob', 'Taiga', [('RUS', 'Khanty-Mansiy'), ("RUS", "Tyumen'")]),                                # 11
        ('West Siberian Plain', 'Taiga', [('RUS', 'Omsk'), ('RUS', 'Novosibirsk'), ('RUS', 'Tomsk')]),        # 12
        ('Altai', 'Taiga', [('RUS', 'Altay'), ('RUS', 'Gorno-Altay'), ('RUS', 'Kemerovo')]),                    # 13
        ('Upper Yenisei', 'Taiga', [('RUS', 'Khakass'), ('RUS', 'Tuva'),
                                    ('RUS', 'Krasnoyarsk', {'lat': (None, 58.0)})]),                            # 14
        # --- Central and Eastern Siberia ---
        ('Taymyr', 'Tundra', [('RUS', 'Krasnoyarsk', {'lat': (69.0, None)})]),                                  # 15
        ('Lower Yenisei', 'Taiga', [('RUS', 'Krasnoyarsk', {'lat': (58.0, 69.0), 'lon': (None, 95.0)})]),      # 16
        ('Tunguska', 'Taiga', [('RUS', 'Krasnoyarsk', {'lat': (58.0, 69.0), 'lon': (95.0, None)})]),           # 17
        ('Angara', 'Taiga', [('RUS', 'Irkutsk')]),                                                              # 18
        ('Amur Basin', 'Temperate', [('RUS', 'Amur'), ('RUS', 'Yevrey')]),                                      # 19
        ('Laptev Coast', 'Tundra', [('RUS', 'Sakha (Yakutia)', {'lat': (68.0, None)})]),                       # 20
        ('Okhotsk', 'Taiga', [('RUS', 'Khabarovsk', {'lat': (51.0, None)})]),                                   # 21
        ('Ussuri', 'Temperate', [("RUS", "Primor'ye"), ('RUS', 'Khabarovsk', {'lat': (None, 51.0)})]),        # 22
        ('Vilyuy Plateau', 'Taiga', [('RUS', 'Sakha (Yakutia)', {'lat': (None, 68.0), 'lon': (None, 123.0)})]),  # 23
        ('Lena Valley', 'Taiga', [('RUS', 'Sakha (Yakutia)', {'lat': (None, 68.0), 'lon': (123.0, 138.0)})]),  # 24
        ('Transbaikal', 'Temperate', [('RUS', 'Buryat'), ('RUS', 'Chita')]),                                    # 25
        ('Sakhalin', 'Taiga', [('RUS', 'Sakhalin')]),                                                           # 26
        ('Kolyma', 'Tundra', [('RUS', 'Sakha (Yakutia)', {'lat': (None, 68.0), 'lon': (138.0, None)}),
                              ('RUS', 'Maga Buryatdan')]),                                                      # 27
        ('Chukotka', 'Tundra', [('RUS', 'Chukchi Autonomous Okrug')]),                                          # 28
        ('Kamchatka', 'Taiga', [('RUS', 'Kamchatka')]),                                                         # 29
    ],
}
