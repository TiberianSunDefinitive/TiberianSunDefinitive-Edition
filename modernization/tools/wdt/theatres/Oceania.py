# Oceania: Australia, New Zealand, New Guinea's east, Melanesia, Polynesia, Micronesia, Hawaii.
# Australia (7.7 M km2) is cut into 19 along real divides (Kimberley, Pilbara, the deserts, Cape York, the Great
# Dividing Range); the islands are one territory per group big enough to click. Micronesia's specks total under
# 4,000 km2, so they are carried by the Bismarck Archipelago territory (the nearest big islands).
# Axis: GDI ground is the east (the Pacific, New Guinea, the east coast), Nod ground the Australian west and centre.
THEATRE = {
    'token': 'Oceania',
    'axis': (-1.0, 0.0),
    'capitals': (26, 1),            # GDI: North Island, Nod: Pilbara
    'profiles': {
        'RULE_STRIKE_FORCE_NO_MCV': (0, 3, 21, 23),
        'RULE_ION_BLACKOUT': (8, 11, 24, 29),
        'RULE_MUTATED_HAZARD': (4, 9, 22),
        'RULE_LOWTECH_RECON': (6, 7, 18, 19, 20, 25, 28),
    },
    'islands': (18, 21, 22, 23, 24, 25, 26, 27, 28, 29),
    'sea_km': 3200,
    'territories': [
        # 0-5 Western Australia
        ('Kimberley', 'Desert', [('AUS', 'Western Australia', {'lat': (-20.0, None)})]),
        ('Pilbara', 'Desert', [('AUS', 'Western Australia', {'lat': (-24.0, -20.0), 'lon': (None, 121.0)})]),
        ('Murchison', 'Desert', [('AUS', 'Western Australia', {'lat': (-30.0, -24.0), 'lon': (None, 121.0)})]),
        ('Gibson Desert', 'Desert', [('AUS', 'Western Australia', {'lat': (-30.0, -20.0), 'lon': (121.0, None)})]),
        ('Nullarbor', 'Desert', [('AUS', 'Western Australia', {'lat': (None, -30.0), 'lon': (121.0, None)})]),
        ('Wheatbelt', 'Temperate', [('AUS', 'Western Australia', {'lat': (None, -30.0), 'lon': (None, 121.0)})]),
        # 6-8 Northern Territory
        ('Arnhem Land', 'Temperate', [('AUS', 'Northern Territory', {'lat': (-17.0, None)})]),
        ('Barkly Tableland', 'Desert', [('AUS', 'Northern Territory', {'lat': (-21.0, -17.0)})]),
        ('Red Centre', 'Desert', [('AUS', 'Northern Territory', {'lat': (None, -21.0)})]),
        # 9-10 South Australia
        ('Lake Eyre', 'Desert', [('AUS', 'South Australia', {'lat': (-30.0, None)})]),
        ('Spencer Gulf', 'Temperate', [('AUS', 'South Australia', {'lat': (None, -30.0)})]),
        # 11-14 Queensland
        ('Cape York', 'Temperate', [('AUS', 'Queensland', {'lat': (-17.0, None)})], {'reticle': (-14.0, 143.6)}),
        ('Channel Country', 'Desert', [('AUS', 'Queensland', {'lat': (None, -17.0), 'lon': (None, 143.0)})]),
        ('Capricornia', 'Temperate', [('AUS', 'Queensland', {'lat': (-26.0, -17.0), 'lon': (143.0, None)})],
         {'reticle': (-22.0, 145.2)}),
        ('Darling Downs', 'Temperate', [('AUS', 'Queensland', {'lat': (None, -26.0), 'lon': (143.0, None)})]),
        # 15-17 New South Wales, the capital territories, Victoria; 18 Tasmania
        ('Northern Tablelands', 'Temperate', [('AUS', 'New South Wales', {'lat': (-32.5, None)})]),
        ('Riverina', 'Temperate', [('AUS', 'New South Wales', {'lat': (None, -32.5)}),
                                  ('AUS', 'Australian Capital Territory'), ('AUS', 'Jervis Bay Territory')]),
        ('Victoria', 'Temperate', [('AUS', 'Victoria')]),
        ('Tasmania', 'Temperate', [('AUS', 'Tasmania')]),
        # 19-21 New Guinea (east)
        ('Sepik Basin', 'Temperate', [('PNG', 'Sandaun'), ('PNG', 'East Sepik'), ('PNG', 'Madang')], {'reticle': (-5.2, 145.8)}),
        ('New Guinea Highlands', 'Temperate', [('PNG', 'Enga'), ('PNG', 'Western Highlands'),
                                               ('PNG', 'Southern Highlands'), ('PNG', 'Chimbu'),
                                               ('PNG', 'Eastern Highlands'), ('PNG', 'Morobe')],
         {'reticle': (-6.5, 146.2)}),
        ('Papuan Gulf', 'Temperate', [('PNG', 'Western'), ('PNG', 'Gulf'), ('PNG', 'Central'),
                                      ('PNG', 'National Capital District'), ('PNG', 'Northern'),
                                      ('PNG', 'Milne Bay')], {'reticle': (-9.0, 147.5)}),
        # 22-25 Melanesia
        ('Bismarck Archipelago', 'Temperate', [('PNG', 'Manus'), ('PNG', 'New Ireland'),
                                               ('PNG', 'East New Britain'), ('PNG', 'West New Britain'),
                                               ('GUM', '*'), ('MNP', '*'), ('FSM', '*'), ('PLW', '*'),
                                               ('MHL', '*'), ('NRU', '*'),
                                               ('KIR', 'Kiribati', {'lon': (100.0, 180.0)})]),
        ('Solomon Islands', 'Temperate', [('SLB', '*'), ('PNG', 'North Solomons')]),
        ('Vanuatu-Caledonia', 'Temperate', [('VUT', '*'), ('NCL', '*'), ('NFK', '*')]),
        ('Fiji', 'Temperate', [('FJI', '*'), ('TUV', '*')]),
        # 26-27 New Zealand
        ('North Island', 'Temperate', [('NZL', 'Northland'), ('NZL', 'Auckland'), ('NZL', 'Waikato'),
                                       ('NZL', 'Bay of Plenty'), ('NZL', 'Gisborne District'),
                                       ('NZL', 'Taranaki'), ("NZL", "Hawke's Bay"),
                                       ('NZL', 'Manawatu-Wanganui'), ('NZL', 'Wellington'),
                                       ('NZL', 'Three Kings Islands'), ('NZL', 'Kermadec Islands')]),
        ('South Island', 'Temperate', [('NZL', '*')]),
        # 28-29 Polynesia and Hawaii
        ('Polynesia', 'Temperate', [('WSM', '*'), ('TON', '*'), ('NIU', '*'), ('ASM', '*'), ('WLF', '*'),
                                    ('COK', '*'), ('PYF', '*'), ('NZL', 'Tokelau'), ('KIR', 'Kiribati', {'lon': (-180.0, -100.0)}),
                                    ('KIR', 'KIR+99?')]),
        ('Hawaii', 'Temperate', [('USA', 'Hawaii')]),
    ],
}
