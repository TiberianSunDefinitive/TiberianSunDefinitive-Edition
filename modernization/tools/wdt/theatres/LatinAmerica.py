# Latin America: Mexico beyond the original map, Central America, the Caribbean and South America.
# 30 territories. GDI ground is the north (Mexico, the Caribbean, Colombia, Venezuela, the Guiana shield and the
# northern Amazon), Nod ground is the south (the Andes, Brazil's centre and south, the Southern Cone).
THEATRE = {
    'token': 'LatinAmerica',
    'axis': (0.0, 1.0),
    'capitals': (1, 28),        # GDI: Anahuac (Mexico's central plateau), Nod: Pampas (Buenos Aires)
    'profiles': {
        'RULE_STRIKE_FORCE_NO_MCV': (4, 6, 7, 25),
        'RULE_ION_BLACKOUT': (10, 13, 16, 29),
        'RULE_MUTATED_HAZARD': (17, 24, 26),
        'RULE_LOWTECH_RECON': (3, 5, 11, 14, 20, 22, 23),
    },
    'islands': (5, 6),
    'sea_km': 1000,             # the Galapagos lie about 930 km off Ecuador; the Antilles are chains of islands
    'territories': [
        # 0-1: what is left of Mexico: the Pacific side with the southern states, and the plateau with the Gulf side
        ('Pacific Slope', 'Temperate', [
            ('MEX', 'Sinaloa'), ('MEX', 'Durango'), ('MEX', 'Zacatecas'), ('MEX', 'Nayarit'), ('MEX', 'Jalisco'),
            ('MEX', 'Colima'), ('MEX', 'Michoac\u00e1n'), ('MEX', 'Aguascalientes'), ('MEX', 'Guanajuato'),
            ('MEX', 'Guerrero'), ('MEX', 'Oaxaca'), ('MEX', 'Chiapas')]),
        ('Anahuac', 'Temperate', [
            ('MEX', 'Tamaulipas'), ('MEX', 'Nuevo Le\u00f3n'), ('MEX', 'San Luis Potos\u00ed'), ('MEX', 'Quer\u00e9taro'),
            ('MEX', 'Hidalgo'), ('MEX', 'Veracruz'), ('MEX', 'Puebla'), ('MEX', 'Tlaxcala'), ('MEX', 'M\u00e9xico'),
            ('MEX', 'Distrito Federal'), ('MEX', 'Morelos'), ('MEX', 'Tabasco'), ('MEX', 'Campeche'),
            ('MEX', 'Yucat\u00e1n'), ('MEX', 'Quintana Roo')],
         {'reticle': (19.4, -97.4)}),
        # 2-4: Central America
        ('Maya Highlands', 'Temperate', [('GTM', '*'), ('BLZ', '*'), ('SLV', '*')]),
        ('Mosquito Coast', 'Temperate', [('HND', '*'), ('NIC', '*')]),
        ('Isthmus', 'Temperate', [('CRI', '*'), ('PAN', '*')]),
        # 5-6: the Antilles
        ('Greater Antilles', 'Temperate', [('CUB', '*'), ('JAM', '*'), ('CYM', '*'), ('BHS', '*'), ('TCA', '*'), ('USG', '*')]),
        ('Caribbean Arc', 'Temperate', [
            ('DOM', '*'), ('HTI', '*'), ('PRI', '*'), ('VIR', '*'), ('VGB', '*'), ('AIA', '*'), ('ATG', '*'),
            ('BLM', '*'), ('MAF', '*'), ('SXM', '*'), ('KNA', '*'), ('MSR', '*'), ('DMA', '*'), ('LCA', '*'),
            ('VCT', '*'), ('BRB', '*'), ('GRD', '*'), ('TTO', '*'), ('ABW', '*'), ('CUW', '*'), ('NLD', '*'),
            ('FRA', 'Guadeloupe'), ('FRA', 'Martinique')]),
        # 7-10: Colombia, Venezuela and the Guiana shield
        ('Llanos', 'Temperate', [
            ('COL', 'Meta'), ('COL', 'Vichada'), ('COL', 'Guain\u00eda'), ('COL', 'Guaviare'), ('COL', 'Caquet\u00e1'),
            ('COL', 'Vaup\u00e9s'), ('COL', 'Amazonas'), ('COL', 'Arauca'), ('COL', 'Casanare'), ('COL', 'Putumayo')]),
        ('Colombian Andes', 'Temperate', [('COL', '*')]),
        ('Venezuela', 'Temperate', [('VEN', '*')]),
        ('Guiana Highlands', 'Temperate', [
            ('VEN', 'Bol\u00edvar'), ('VEN', 'Amazonas'), ('VEN', 'Delta Amacuro'), ('GUY', '*'), ('SUR', '*'),
            ('FRA', 'Guyane fran\u00e7aise'), ('BRA', 'Roraima')]),
        # 11-15: the Andes north of the Altiplano, Peru, Bolivia
        ('Ecuador', 'Temperate', [('ECU', '*')]),
        ('Peruvian Andes', 'Temperate', [('PER', '*')]),
        ('Peruvian Amazon', 'Temperate', [
            ('PER', 'Loreto'), ('PER', 'Ucayali'), ('PER', 'Madre de Dios'), ('PER', 'San Mart\u00edn'), ('PER', 'Amazonas')]),
        ('Altiplano', 'Tundra', [
            ('BOL', 'La Paz'), ('BOL', 'Oruro'), ('BOL', 'Potos\u00ed'), ('BOL', 'Cochabamba'), ('BOL', 'Chuquisaca'),
            ('BOL', 'Tarija')]),
        ('Oriente', 'Temperate', [('BOL', '*')]),
        # 16-23: Brazil, with Uruguay and Paraguay
        ('Solimoes', 'Temperate', [('BRA', 'Amazonas'), ('BRA', 'Acre')]),
        ('Para', 'Temperate', [('BRA', 'Par\u00e1'), ('BRA', 'Amap\u00e1')]),
        ('Mato Grosso', 'Temperate', [('BRA', 'Mato Grosso'), ('BRA', 'Rond\u00f4nia')]),
        ('Cerrado', 'Temperate', [
            ('BRA', 'Goi\u00e1s'), ('BRA', 'Distrito Federal'), ('BRA', 'Tocantins'), ('BRA', 'Bahia')]),
        ('Nordeste', 'Temperate', [
            ('BRA', 'Maranh\u00e3o'), ('BRA', 'Piau\u00ed'), ('BRA', 'Cear\u00e1'), ('BRA', 'Rio Grande do Norte'),
            ('BRA', 'Para\u00edba'), ('BRA', 'Pernambuco'), ('BRA', 'Alagoas'), ('BRA', 'Sergipe')]),
        ('Southeast', 'Temperate', [
            ('BRA', 'Minas Gerais'), ('BRA', 'Esp\u00edrito Santo'), ('BRA', 'Rio de Janeiro'), ('BRA', 'S\u00e3o Paulo')]),
        ('South Brazil', 'Temperate', [
            ('BRA', 'Paran\u00e1'), ('BRA', 'Santa Catarina'), ('BRA', 'Rio Grande do Sul'), ('URY', '*'), ('BRI', '*')]),
        ('Pantanal', 'Temperate', [('BRA', 'Mato Grosso do Sul'), ('PRY', '*')]),
        # 24-29: Chile and Argentina
        ('Atacama', 'Desert', [
            ('CHL', 'Arica y Parinacota'), ('CHL', 'Tarapac\u00e1'), ('CHL', 'Antofagasta'), ('CHL', 'Atacama'),
            ('CHL', 'Coquimbo')]),
        ('Southern Andes', 'Taiga', [('CHL', '*'), ('CHL', 'Valpara\u00edso', {'lon': (-100.0, None)}), ('SPI', '*')]),
        ('Gran Chaco', 'Desert', [
            ('ARG', 'Jujuy'), ('ARG', 'Salta'), ('ARG', 'Formosa'), ('ARG', 'Chaco'), ('ARG', 'Santiago del Estero'),
            ('ARG', 'Tucum\u00e1n'), ('ARG', 'Catamarca')]),
        ('Cuyo', 'Desert', [('ARG', 'La Rioja'), ('ARG', 'San Juan'), ('ARG', 'Mendoza'), ('ARG', 'San Luis')]),
        ('Pampas', 'Temperate', [
            ('ARG', 'Buenos Aires'), ('ARG', 'Ciudad de Buenos Aires'), ('ARG', 'La Pampa'), ('ARG', 'C\u00f3rdoba'),
            ('ARG', 'Santa Fe'), ('ARG', 'Entre R\u00edos'), ('ARG', 'Corrientes'), ('ARG', 'Misiones')]),
        ('Patagonia', 'Desert', [
            ('ARG', 'Neuqu\u00e9n'), ('ARG', 'R\u00edo Negro'), ('ARG', 'Chubut'), ('ARG', 'Santa Cruz'),
            ('ARG', 'Tierra del Fuego'), ('FLK', '*')]),
    ],
}
