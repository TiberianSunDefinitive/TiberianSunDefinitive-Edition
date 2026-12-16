# South Asia: the Indian subcontinent (west, GDI ground) and South-East Asia with the islands (east, Nod ground).
# Written by hand from theatre_atoms.py for wave 3300. Cuts are along parallels and meridians that follow a real divide
# only where they are used (Thailand's north / north-east / centre / far south).
THEATRE = {
    'token': 'SouthAsia',
    'axis': (1.0, 0.0),            # GDI west (the subcontinent), Nod east (Indochina and the islands)
    'capitals': (9, 20),           # GDI: Central Highlands (Madhya Pradesh), Nod: Cambodia (Angkor, deep inland)
    'profiles': {
        'RULE_STRIKE_FORCE_NO_MCV': (0, 8, 17, 29),     # Karakoram, Assam, Shan Highlands, Western New Guinea
        'RULE_ION_BLACKOUT': (4, 6, 19, 26),            # Thar, Central Himalaya, Mekong Valley, Western Borneo
        'RULE_MUTATED_HAZARD': (1, 7, 25),              # Baluchistan, Bengal and Bihar, Java and Sundas
        'RULE_LOWTECH_RECON': (12, 13, 14, 16, 22, 24, 28),
    },
    'islands': (23, 24, 25, 26, 27, 28, 29),
    'sea_km': 600,
    'territories': [
        # 0
        ('Karakoram', 'Tundra', [
            ('PAK', 'Northern Areas'), ('PAK', 'Azad Kashmir'), ('PAK', 'K.P.'), ('PAK', 'F.A.T.A.'),
            ('PAK', 'F.C.T.'), ('KAS', '*'), ('IND', 'Ladakh'), ('IND', 'Jammu and Kashmir'),
            ('IND', 'Himachal Pradesh')]),
        # 1
        ('Baluchistan', 'Desert', [('PAK', 'Baluchistan')]),
        # 2
        ('Punjab', 'Temperate', [
            ('PAK', 'Punjab'), ('IND', 'Punjab'), ('IND', 'Haryana'), ('IND', 'Delhi'), ('IND', 'Chandigarh')]),
        # 3
        ('Sindh and Gujarat', 'Desert', [
            ('PAK', 'Sind'), ('IND', 'Gujarat'), ('IND', 'Dadra and Nagar Haveli and Daman and Diu')]),
        # 4
        ('Thar', 'Desert', [('IND', 'Rajasthan')]),
        # 5
        ('Ganges Plain', 'Temperate', [('IND', 'Uttar Pradesh'), ('IND', 'Uttarakhand')]),
        # 6
        ('Central Himalaya', 'Tundra', [('NPL', '*'), ('BTN', '*'), ('IND', 'Sikkim')]),
        # 7
        ('Bengal and Bihar', 'Temperate', [
            ('IND', 'West Bengal'), ('IND', 'Bihar'), ('IND', 'Jharkhand'), ('BGD', '*')]),
        # 8
        ('Assam', 'Temperate', [
            ('IND', 'Assam'), ('IND', 'Arunachal Pradesh'), ('IND', 'Nagaland'), ('IND', 'Meghalaya'),
            ('IND', 'Manipur'), ('IND', 'Tripura'), ('IND', 'Mizoram')]),
        # 9  GDI capital
        ('Central Highlands', 'Temperate', [('IND', 'Madhya Pradesh')]),
        # 10
        ('Kalinga', 'Temperate', [('IND', 'Odisha'), ('IND', 'Chhattisgarh')]),
        # 11
        ('Deccan', 'Temperate', [('IND', 'Maharashtra')]),
        # 12
        ('Andhra', 'Temperate', [('IND', 'Telangana'), ('IND', 'Andhra Pradesh')]),
        # 13
        ('Western Ghats', 'Temperate', [
            ('IND', 'Karnataka'), ('IND', 'Goa'), ('IND', 'Kerala'), ('IND', 'Lakshadweep')]),
        # 14
        ('Palk Strait', 'Temperate', [
            ('IND', 'Tamil Nadu'), ('IND', 'Puducherry'), ('LKA', '*'), ('MDV', '*')]),
        # 15
        ('Upper Burma', 'Temperate', [
            ('MMR', 'Kachin'), ('MMR', 'Sagaing'), ('MMR', 'Mandalay'), ('MMR', 'Magway'), ('MMR', 'Chin')]),
        # 16
        ('Lower Burma', 'Temperate', [
            ('MMR', 'Rakhine'), ('MMR', 'Bago'), ('MMR', 'Ayeyarwady'), ('MMR', 'Yangon'), ('MMR', 'Mon'),
            ('MMR', 'Kayin'), ('MMR', 'Tanintharyi')], {'reticle': (17.2, 96.0)}),
        # 17
        ('Shan Highlands', 'Temperate', [
            ('MMR', 'Shan'), ('MMR', 'Kayah'), ('THA', '*', {'lat': (17.0, None), 'lon': (None, 101.2)})]),
        # 18
        ('Siam', 'Temperate', [
            ('THA', '*', {'lat': (10.5, 17.0), 'lon': (None, 101.2)}),
            ('THA', '*', {'lat': (10.5, 14.2), 'lon': (101.2, None)})]),
        # 19
        ('Mekong Valley', 'Temperate', [
            ('LAO', '*'), ('THA', '*', {'lat': (14.2, None), 'lon': (101.2, None)})]),
        # 20  Nod capital
        ('Cambodia', 'Temperate', [('KHM', '*')]),
        # 21
        ('Vietnam', 'Temperate', [('VNM', '*')]),
        # 22
        ('Malay Peninsula', 'Temperate', [
            ('THA', '*', {'lat': (None, 10.5)}),
            ('MYS', 'Perlis'), ('MYS', 'Kedah'), ('MYS', 'Kelantan'), ('MYS', 'Pulau Pinang'),
            ('MYS', 'Terengganu'), ('MYS', 'Perak'), ('MYS', 'Pahang'), ('MYS', 'Selangor'),
            ('MYS', 'Kuala Lumpur'), ('MYS', 'Putrajaya'), ('MYS', 'Negeri Sembilan'), ('MYS', 'Melaka'),
            ('MYS', 'Johor'), ('SGP', '*')]),
        # 23
        ('Northern Sumatra', 'Temperate', [
            ('IDN', 'Aceh'), ('IDN', 'Sumatera Utara'), ('IDN', 'Riau'), ('IDN', 'Sumatera Barat'),
            ('IDN', 'Kepulauan Riau'), ('IND', 'Andaman and Nicobar')]),
        # 24
        ('Southern Sumatra', 'Temperate', [
            ('IDN', 'Jambi'), ('IDN', 'Sumatera Selatan'), ('IDN', 'Bengkulu'), ('IDN', 'Lampung'),
            ('IDN', 'Bangka-Belitung')]),
        # 25
        ('Java and Sundas', 'Temperate', [
            ('IDN', 'Jakarta Raya'), ('IDN', 'Banten'), ('IDN', 'Jawa Barat'), ('IDN', 'Jawa Tengah'),
            ('IDN', 'Jawa Timur'), ('IDN', 'Yogyakarta'), ('IDN', 'Bali'), ('IDN', 'Nusa Tenggara Barat'),
            ('IDN', 'Nusa Tenggara Timur'), ('TLS', '*')]),
        # 26
        ('Western Borneo', 'Temperate', [
            ('IDN', 'Kalimantan Barat'), ('IDN', 'Kalimantan Tengah'), ('MYS', 'Sarawak'), ('BRN', '*')]),
        # 27
        ('Eastern Borneo', 'Temperate', [
            ('IDN', 'Kalimantan Timur'), ('IDN', 'Kalimantan Selatan'), ('MYS', 'Sabah'), ('MYS', 'Labuan')]),
        # 28
        ('Celebes Sea', 'Temperate', [
            ('IDN', 'Sulawesi Utara'), ('IDN', 'Gorontalo'), ('IDN', 'Sulawesi Tengah'),
            ('IDN', 'Sulawesi Barat'), ('IDN', 'Sulawesi Selatan'), ('IDN', 'Sulawesi Tenggara'),
            ('IDN', 'Maluku'), ('IDN', 'Maluku Utara'), ('PHL', '*')]),
        # 29
        ('Western New Guinea', 'Temperate', [('IDN', 'Papua'), ('IDN', 'Papua Barat')]),
    ],
}
