# Sub-Saharan Africa: West, Central, East and Southern Africa, Madagascar and the Indian Ocean islands.
# Notes (sizes, choices): docs/_triage/progress-wdtworld-3300-tables/Africa.md
THEATRE = {
    'token': 'Africa',
    'axis': (0.0, 1.0),          # GDI north (Sahel, Gulf of Guinea, Horn), Nod south (the Cape and the last Nod mission of the first war)
    'capitals': (4, 26),         # GDI: Chad Basin, Nod: Cape of Good Hope
    'profiles': {
        'RULE_STRIKE_FORCE_NO_MCV': (12, 16, 17, 24),
        'RULE_ION_BLACKOUT': (6, 11, 13, 21),
        'RULE_MUTATED_HAZARD': (2, 7, 10),
        'RULE_LOWTECH_RECON': (0, 15, 19, 20, 27, 28, 29),
    },
    'islands': (29,),
    'links': (),
    'sea_km': 950,
    'territories': [
        # 0
        ('Upper Guinea', 'Temperate', [('SEN', '*'), ('GMB', '*'), ('GNB', '*'), ('CPV', '*'), ('GIN', '*'),
                                       ('SLE', '*'), ('LBR', '*')]),
        # 1
        ('Black Volta', 'Temperate', [('CIV', '*'), ('BFA', '*')]),
        # 2
        ('Bight of Benin', 'Temperate', [('GHA', '*'), ('TGO', '*'), ('BEN', '*'), ('NGA', '*')]),
        # 3
        ('Niger-Benue', 'Temperate', [('NGA', 'Sokoto'), ('NGA', 'Katsina'), ('NGA', 'Zamfara'), ('NGA', 'Jigawa'),
                                      ('NGA', 'Kebbi'), ('NGA', 'Kano'), ('NGA', 'Kaduna'), ('NGA', 'Bauchi'),
                                      ('NGA', 'Niger'), ('NGA', 'Plateau'), ('NGA', 'Kwara'),
                                      ('NGA', 'Federal Capital Territory'), ('NGA', 'Nassarawa'), ('NGA', 'Kogi'),
                                      ('NGA', 'Benue')]),
        # 4
        ('Chad Basin', 'Desert', [('NGA', 'Borno'), ('NGA', 'Yobe'), ('NGA', 'Adamawa'), ('NGA', 'Gombe'),
                                  ('NGA', 'Taraba'), ('CMR', 'Extrême-Nord'), ('CMR', 'Nord'),
                                  ('CMR', 'Adamaoua')],
         {'reticle': (10.0, 13.2)}),
        # 5
        ('Gulf of Guinea', 'Temperate', [('CMR', '*'), ('GNQ', '*'), ('GAB', '*'), ('STP', '*')]),
        # 6
        ('Oubangui', 'Temperate', [('CAF', '*')]),
        # 7
        ('Cuvette Centrale', 'Temperate', [('COD', 'Équateur'), ('COG', 'Likouala'), ('COG', 'Sangha'),
                                           ('COG', 'Cuvette'), ('COG', 'Cuvette-Ouest')]),
        # 8
        ('Kongo', 'Temperate', [('COD', 'Bandundu'), ('COD', 'Kinshasa City'), ('COD', 'Bas-Congo'),
                                ('COG', '*'), ('AGO', 'Cabinda')]),
        # 9
        ('Kasai', 'Temperate', [('COD', 'Kasaï-Oriental'), ('COD', 'Kasaï-Occidental'), ('AGO', 'Lunda Norte'),
                                ('AGO', 'Lunda Sul')]),
        # 10
        ('Katanga', 'Temperate', [('COD', 'Katanga'), ('ZMB', 'Copperbelt'), ('ZMB', 'Luapula')]),
        # 11
        ('Ituri Forest', 'Temperate', [('COD', 'Orientale'), ('COD', 'Maniema')]),
        # 12
        ('Albertine Rift', 'Temperate', [('COD', 'Nord-Kivu'), ('COD', 'Sud-Kivu'), ('RWA', '*'), ('BDI', '*'),
                                         ('UGA', '*')]),
        # 13
        ('Sudd', 'Temperate', [('SDS', '*')]),
        # 14
        ('Ethiopian Highlands', 'Temperate', [('ETH', 'Tigray'), ('ETH', 'Amhara'), ('ETH', 'Benshangul-Gumaz'),
                                              ('ETH', 'Gambela Peoples'), ('ETH', 'Addis Ababa'),
                                              ('ETH', 'Southern Nations, Nationalities and Peoples'),
                                              ('ETH', 'Oromiya')]),
        # 15
        ('Bab el Mandeb', 'Desert', [('ETH', 'Afar'), ('ERI', '*'), ('DJI', '*'), ('SOL', '*'), ('SOM', 'Bari'),
                                     ('SOM', 'Nugaal')]),
        # 16
        ('Ogaden', 'Desert', [('ETH', 'Somali'), ('ETH', 'Dire Dawa'), ('ETH', 'Harari People'),
                              ('SOM', 'Mudug'), ('SOM', 'Galguduud'), ('SOM', 'Hiiraan'), ('SOM', 'Bakool'),
                              ('SOM', 'Gedo')]),
        # 17
        ('Juba-Shebelle', 'Desert', [('SOM', '*'), ('KEN', 'North-Eastern')]),
        # 18
        ('Lake Victoria', 'Temperate', [('KEN', '*'), ('TZA', 'Mara'), ('TZA', 'Kagera'), ('TZA', 'Mwanza'),
                                        ('TZA', 'Arusha'), ('TZA', 'Simiyu'), ('TZA', 'Geita'),
                                        ('TZA', 'Kilimanjaro'), ('TZA', 'Shinyanga'), ('TZA', 'Manyara'),
                                        ('TZA', 'Kigoma'), ('TZA', 'Tabora'), ('TZA', 'Singida'),
                                        ('TZA', 'Dodoma')]),
        # 19
        ('Swahili Coast', 'Temperate', [('KEN', 'Coast'), ('TZA', '*')]),
        # 20
        ('Angolan Plateau', 'Temperate', [('AGO', '*')]),
        # 21
        ('Barotseland', 'Temperate', [('AGO', 'Moxico'), ('AGO', 'Cuando Cubango'), ('ZMB', 'Western'),
                                      ('ZMB', 'North-Western'), ('NAM', 'Caprivi'), ('NAM', 'Kavango')]),
        # 22
        ('Zambezi Valley', 'Temperate', [('ZMB', '*'), ('ZWE', '*'), ('MOZ', 'Tete')]),
        # 23
        ('Lake Nyasa', 'Temperate', [('MWI', '*'), ('MOZ', 'Cabo Delgado'), ('MOZ', 'Niassa'),
                                     ('MOZ', 'Nampula'), ('MOZ', 'Zambezia'), ('TZA', 'Katavi'),
                                     ('TZA', 'Rukwa'), ('TZA', 'Mbeya'), ('TZA', 'Njombe'), ('TZA', 'Ruvuma')]),
        # 24
        ('Lowveld', 'Temperate', [('MOZ', '*'), ('SWZ', '*'), ('ZAF', 'Limpopo'), ('ZAF', 'Mpumalanga')]),
        # 25
        ('Highveld', 'Temperate', [('ZAF', 'Gauteng'), ('ZAF', 'North West'), ('ZAF', 'Free State'),
                                   ('ZAF', 'KwaZulu-Natal'), ('ZAF', 'Eastern Cape'), ('LSO', '*')]),
        # 26
        ('Cape of Good Hope', 'Temperate', [('ZAF', 'Western Cape', {'lat': (-40.0, None)}), ('ZAF', 'Northern Cape')],
         {'reticle': (-33.2, 20.3)}),
        # 27
        ('Namib', 'Desert', [('NAM', '*')]),
        # 28
        ('Kalahari', 'Desert', [('BWA', '*')]),
        # 29
        ('Madagascar', 'Temperate', [('MDG', '*'), ('COM', '*'), ('FRA', 'Mayotte'), ('FRA', 'La Réunion'),
                                     ('MUS', '*')]),
    ],
}
