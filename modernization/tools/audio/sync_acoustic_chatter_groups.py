"""Synchronize purified and new Renegade acoustic (AVS) Chatter voice sets.

Updates 7 contaminated `Ren_*` sections in `game-src/EXPAND99/CHATTER.INI` and
`game-src/EXPAND97/Chatter/<Set>/`, appends 6 new `Ren_*` voice sets (123..128),
treats new clips through `renegade_treat.treat` + `build_chatter.check_output`,
and safely prunes retired WAVs from only the 7 updated directories without ever
touching `[VoiceSets]` 1..105, `[Conversations]`, `[Profiles]`, `[User_*]`, or
any file referenced by `assignments.json`.

Run with the OmniVoice venv python (numpy, scipy, soundfile):
  C:/Westwood/SUN-dev/work/Reference/OmniVoice/.venv/Scripts/python.exe -I sync_acoustic_chatter_groups.py
"""
import argparse
from collections import OrderedDict
import csv
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
MOD = os.path.normpath(os.path.join(HERE, '..', '..'))
DEV_ROOT = os.path.normpath(os.path.join(MOD, '..'))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, 'assign'))

import build_chatter as bc
import renegade_treat as rt
from apply_assignments import IniText

REF_RENEGADE = os.path.join(DEV_ROOT, 'work', 'Reference', 'Voices', 'Renegade')
ACOUSTIC_DIR = os.path.join(MOD, 'audio_library', 'renegade', 'acoustic_profiles')
ACOUSTIC_CSV = os.path.join(ACOUSTIC_DIR, 'clip_acoustic_profiles.csv')
UNRESOLVED_CSV = os.path.join(ACOUSTIC_DIR, 'unidentified_resolutions.csv')
CLUSTERS_JSON = os.path.join(ACOUSTIC_DIR, 'voice_clusters.json')
CHATTER_INI = os.path.join(DEV_ROOT, 'game-src', 'EXPAND99', 'CHATTER.INI')
CHATTER_DIR = os.path.join(DEV_ROOT, 'game-src', 'EXPAND97', 'Chatter')
ASSIGNMENTS_JSON = os.path.join(HERE, 'assign', 'assignments.json')

REQUIRED_CORE_EVENTS = ('Select', 'Move', 'Attack')
MIN_CORE_CLIPS = 2

# Ordered VoiceSet definitions: mode='merge' retains existing event clips minus
# `remove` plus `add`; mode='rebuild' replaces the section event map cleanly.
UPDATE_SETS = OrderedDict([
    ('Ren_GDI_CommandoHavoc', {
        'mode': 'merge',
        'cls': 'infantry',
        'speaker': 'GBMG',
        'side': 'GDI',
        'remove': {
            'm00rado_dsgn0053i1gbmg', 'm00rado_dsgn0054i1gbmg', 'm00rado_dsgn0056i1gbmg',
            'm00rado_dsgn0058i1gbmg', 'm00rado_dsgn0059i1gbmg', 'm00rado_dsgn0062i1gbmg',
            'm00rado_dsgn0063i1gbmg', 'm00rado_dsgn0069i1gbmg', 'm00rado_dsgn0070i1gbmg',
            'm00rado_dsgn0071i1gbmg', 'm00rado_dsgn0072i1gbmg',
        },
        'add': OrderedDict([
            ('Move', ['m05dsgn_dsgn0097i1gbmg', 'm11dsgn_dsgn0024i1gbmg', 'mtudsgn_dsgn0364r1gbmg', 'm01dsgn_dsgn0284r1gbmg']),
            ('Escort', ['l04b_08_hav05', 'm02dsgn_dsgn0081r1gbmg', 'm01gols_dsgn0149r1gbmg']),
            ('Attack', ['m00gbmg_sfcx0001i1gbmg', 'm05dsgn_dsgn0062r1gbmg', 'mxxdsgn_dsgn026i1gbmg', 'mxxdsgn_dsgn027i1gbmg', 'm01gbmg_dsgn0166i1gbmg']),
            ('EnemySpotted', ['m00ggdi_gcon0031i3gbmg', 'm00ggdi_hesx0042r3gbmg', 'm00ggdi_hesx0044r1gbmg']),
            ('FriendlyFire', ['m03dsgn_dsgn0026r1gbmg', 'm04dsgn_dsgn0074r1gbmg', 'mtudsgn_dsgn0115r1gbmg']),
        ]),
    }),
    ('Ren_Civ_MilitiaWomen', {
        'mode': 'merge',
        'cls': 'civilian',
        'speaker': 'GCF1,GCC3,GCXN,CCSF,GCC5,CCFM',
        'side': 'Civ',
        'remove': {'000101_b', '000508_b'},
        'add': OrderedDict([
            ('SelectAlert', ['m00gcxn_poai0001i1gcxn', 'm00gcxn_pose0001i1gcxn']),
            ('Attack', ['m01nomg_dsgn0093a1gcxn']),
            ('UnderFire', ['m00gcxn_poco0001i1gcxn', 'm00gcxn_tfea0001i1gcxn']),
            ('FriendlyFire', ['m00gcxn_tdfa0001i1gcxn']),
        ]),
    }),
    ('Ren_Civ_ConvoyDriver', {
        'mode': 'merge',
        'cls': 'civilian',
        'speaker': 'GCP1,GCP2,GCP3,GCC6,CCSM,GCXP',
        'side': 'Civ',
        'remove': {
            'm00gcxn_poai0001i1gcxn', 'm00gcxn_poco0001i1gcxn', 'm00gcxn_tfea0001i1gcxn',
            'm00gcxn_tdfa0001i1gcxn', 'm01nomg_dsgn0093a1gcxn',
            'gotit1', '000201_a',
        },
        'add': OrderedDict([
            ('Move', ['m01gcc1_dsgn0038r1gcp1', 'm01gcc4_dsgn0030i1gcc4']),
            ('Attack', ['m00gcp3_pose0001i1gcp3', 'm00gcp2_sfsx0001i1gcp2', 'm00gcc4_sfcx0001i1gcc4']),
        ]),
    }),
    ('Ren_Nod_Commander', {
        'mode': 'rebuild',
        'cls': 'infantry',
        'speaker': 'RAVE,NBRS,NOCP',
        'side': 'Nod',
        'events': OrderedDict([
            ('Select', ['m04dsgn_dsgn0069a1nocp', 'm00asqr_kill0031i1nbrs', 'm00gnod_hesx0034r2nbrs']),
            ('SelectAlert', ['m00gnod_secx0036i2nbrs', 'm00gnod_hesx0037r2nbrs']),
            ('Move', ['m00gnod_hesx0034r2nbrs', 'm00gsrs_kisq0017i1nbrs', 'm00vnst_aqob0029i1nbrs']),
            ('Attack', ['l06b_11_rav03', 'm00gsrs_kiov0017i1nbrs', 'm00gnod_secx0035a2nbrs', 'm00gnod_hesx0037r2nbrs']),
            ('EnemySpotted', ['m00gnod_secx0036i2nbrs', 'm00gnod_hesx0039r2nbrs', 'm00gnod_secx0040a2nbrs']),
            ('UnderFire', ['m00bntu_kill0031i1nbrs', 'm00gnod_hesx0032r2nbrs', 'm00gnod_kill0044r2nbrs']),
            ('NeedBackup', ['m00gnod_secx0036i2nbrs', 'm00gnod_secx0041i2nbrs', 'm00gnod_secx0045a2nbrs']),
            ('Kill', ['m00vgor_kill0029i1nbrs', 'm00avis_kill0044i1nbrs', 'm00avis_kick0045i1nbrs', 'm00bgwf_kill0031i1nbrs', 'm00gnod_kill0032r2nbrs', 'm00gsrs_kitb0017i1nbrs']),
            ('IdleAlert', ['m04dsgn_dsgn0062i1nocp', 'm00gnod_gcon0036i2nbrs', 'm00gnod_kill0034r2nbrs']),
            ('AlertOver', ['m00gnod_kill0039r2nbrs', 'm00gnod_gcon0045a2nbrs']),
        ]),
    }),
    ('Ren_Nod_ArmorCrew', {
        'mode': 'rebuild',
        'cls': 'vehicle',
        'speaker': 'NCTK,NCXT',
        'side': 'Nod',
        'events': OrderedDict([
            ('Select', ['m01nctk_dsgn0120i1nctk', 'm01nctk_dsgn0122i1nctk', 'm06dsgn_dsgn0009a1nctk', 'm00vnst_aqob0043i1nctk']),
            ('SelectCombat', ['m01nctk_dsgn0125i1nctk', 'm01nctk_dsgn0127i1nctk', 'm01nctk_dsgn0175i1nctk']),
            ('Produced', ['m00vnst_aqob0043i1nctk', 'm01nctk_dsgn0120i1nctk', '010102_b']),
            ('Move', ['m00dfax_001in_nctk', 'm00dfax_004in_nctk', 'm00dfax_006in_nctk', 'm11dsgn_dsgn0064a1nctk', 'mxxdsgn_dsgn0070i1nomg']),
            ('Attack', ['000402_b', 'm00dfax_003in_nctk', 'm00itos_004in_nctk', 'm00gnod_secx0044r2nomg', 'm00gnod_hesx0005a2ners']),
            ('EnemySpotted', ['m00itos_008in_nctk', 'm00stoi_009in_nctk', 'm11dsgn_dsgn0066i1nctk']),
            ('UnderFire', ['m00tfea_009in_nctk', 'm00vnst_kill0046i1nctk', 'mxxdsgn_dsgn0034i1nomg']),
            ('FriendlyFire', ['m00tdfa_001in_nctk', 'm00tdfa_003in_nctk', 'm00tdfa_010in_nctk']),
            ('Kill', ['m00bntu_kill0048i1nctk']),
            ('KillStructure', ['m00bntu_kill0048i1nctk', 'm04dsgn_dsgn0049r1nctk']),
            ('AlertOver', ['m00stoi_001in_nctk', '020504_b', '010304_b', '010102_b']),
        ]),
    }),
    ('Ren_GDI_StrikeOfficer', {
        'mode': 'merge',
        'cls': 'infantry',
        'speaker': 'GCLS,GOLS,GERS',
        'side': 'GDI',
        'remove': {'mx1dsgn_dsgn0022i1dsgn'},
        'add': OrderedDict([
            ('Select', ['mtudsgn_dsgn0055i1gcls', 'mtudsgn_dsgn0094i1gcls', 'mtudsgn_dsgn0367a1gcls']),
            ('Move', ['mtudsgn_dsgn0084i1gcls', 'mtudsgn_dsgn0093i1gcls', 'mtudsgn_dsgn0053i1gcls', 'm00ggdi_gcon0032r3gers']),
            ('Attack', ['m02dsgn_dsgn0047i1gers', 'm02dsgn_dsgn0051i1gers', 'm02dsgn_dsgn0152i1gers', 'm00ggdi_secx0023i3gers', 'm00ggdi_secx0004r2gers']),
            ('EnemySpotted', ['m02dsgn_dsgn0055i1gers', 'm00ggdi_secx0032r2gers', 'm00ggdi_secx0001i1gers', 'm00ggdi_secx0016i3gers']),
            ('UnderFire', ['m00vgor_kill0005i1gers', 'm01gemg_dsgn0172i1gemg']),
            ('Kill', ['m02dsgn_dsgn0033i1gers', 'm00ggdi_kill0031i3gers', 'm00ggdi_kill0035a3gers']),
            ('IdleAlert', ['m00ggdi_gcon0003i3gers', 'm00ggdi_gcon0024r3gers']),
            ('CombatOver', ['mtudsgn_dsgn0342a1gcls']),
        ]),
    }),
    ('Ren_GDI_TransportPilot', {
        'mode': 'merge',
        'cls': 'vehicle',
        'speaker': 'VGCH,RNS2',
        'side': 'GDI',
        'preserve': {'m01vgch_dsgn0084i1vgch', 'm03dsgn_dsgn0076i1vgch'},
        'remove': set(),
        'add': OrderedDict([
            ('Select', ['mx0_gdieaglebase_151', 'mx0_eagle_85', 'mx0_trooper1_102']),
            ('Move', ['mx0_eagle_92', 'mx0_gdieaglebase_134', 'm01eval_dsgn0006i1eval']),
            ('Attack', ['mx0_orca6_139', 'mx0_orca6_alt01', 'mx0_eagle_104', 'mx0_eagle_96', 'mx0_gdieaglebase_152', 'mx0_gdieaglebase_143', 'mx0_trooper2_65']),
        ]),
    }),
])

NEW_SETS = OrderedDict([
    ('Ren_GDI_RadioOperator', {
        'cls': 'infantry',
        'comment': '; AVS_011/002 multiplayer tactical radio quick-chat operator (RADO)',
        'speaker': 'RADO',
        'side': 'GDI',
        'events': OrderedDict([
            ('Select', ['m00rado_dsgn0056i1gbmg', 'm00rado_dsgn0057i1gbmg', 'm00rado_dsgn0064i1gbmg', 'm00rado_dsgn0075i1gbmg']),
            ('Move', ['m00rado_dsgn0051i1gbmg', 'm00rado_dsgn0052i1gbmg', 'm00rado_dsgn0058i1gbmg', 'm00rado_dsgn0062i1gbmg', 'm00rado_dsgn0068i1gbmg']),
            ('GroupMove', ['m00rado_dsgn0061i1gbmg', 'm00rado_dsgn0064i1gbmg', 'm00rado_dsgn0068i1gbmg']),
            ('Escort', ['m00rado_dsgn0063i1gbmg', 'm00rado_dsgn0076i1gbmg', 'm00rado_dsgn0078i1gbmg', 'm00rado_dsgn0079i1gbmg']),
            ('Attack', ['m00rado_dsgn0053i1gbmg', 'm00rado_dsgn0069i1gbmg', 'm00rado_dsgn0070i1gbmg', 'm00rado_dsgn0071i1gbmg', 'm00rado_dsgn0072i1gbmg', 'm00rado_dsgn0073i1gbmg', 'm00rado_dsgn0074i1gbmg']),
            ('EnemySpotted', ['m00rado_dsgn0059i1gbmg']),
            ('UnderFire', ['m00rado_dsgn0066i1gbmg', 'm00rado_dsgn0067i1gbmg']),
            ('NeedBackup', ['m00rado_dsgn0050i1gbmg', 'm00rado_dsgn0060i1gbmg', 'm00rado_dsgn0065i1gbmg', 'm00rado_dsgn0077i1gbmg']),
            ('FriendlyFire', ['m00rado_dsgn0054i1gbmg', 'm00rado_dsgn0055i1gbmg']),
        ]),
    }),
    ('Ren_Nod_SecurityRadio', {
        'cls': 'infantry',
        'comment': '; AVS_036 monotone baritone Nod Scorpion/Tower/Barracks tactical radio (137 Hz)',
        'speaker': 'NSMG,NORS',
        'side': 'Nod',
        'events': OrderedDict([
            ('Select', ['m06dsgn_dsgn196i1nors', 'm06dsgn_dsgn197i1nors', 'm06dsgn_dsgn199i1nors', 'm06dsgn_dsgn218i1nors', 'm06dsgn_dsgn219i1nors', 'm06dsgn_dsgn0097i1nsmg', 'm06dsgn_dsgn0100i1nsmg', 'm06dsgn_dsgn0107i1nsmg', 'm06dsgn_dsgn0108i1nsmg', 'm06dsgn_dsgn0110i1nsmg']),
            ('SelectAlert', ['m06dsgn_dsgn190i1nors', 'm06dsgn_dsgn193i1nors', 'm06dsgn_dsgn194i1nors', 'm06dsgn_dsgn203i1nors', 'm06dsgn_dsgn0096i1nsmg', 'm06dsgn_dsgn0105i1nsmg']),
            ('Move', ['m06dsgn_dsgn188i1nors', 'm06dsgn_dsgn0103i1nsmg', 'm06dsgn_dsgn0117i1nsmg']),
            ('GroupMove', ['m06dsgn_dsgn188i1nors', 'm06dsgn_dsgn0103i1nsmg', 'm06dsgn_dsgn0117i1nsmg', 'm06dsgn_dsgn0104i1nsmg']),
            ('Attack', ['m06dsgn_dsgn0119i1nsmg', 'm10dsgn_dsgn0113i1nsmg']),
            ('EnemySpotted', ['m06dsgn_dsgn0105i1nsmg', 'm06dsgn_dsgn0096i1nsmg', 'm06dsgn_dsgn0117i1nsmg', 'm06dsgn_dsgn0071i1nsmg', 'm06dsgn_dsgn0116i1nsmg', 'm06dsgn_dsgn0120i1nsmg', 'm06dsgn_dsgn191i1nors']),
            ('NeedBackup', ['m06dsgn_dsgn0104i1nsmg', 'm06dsgn_dsgn189i1nors', 'm06dsgn_dsgn0098i1nsmg', 'm06dsgn_dsgn0113i1nsmg', 'm06dsgn_dsgn0125i1nsmg']),
            ('Idle', ['m06dsgn_dsgn200i1nors', 'm06dsgn_dsgn202i1nors', 'm06dsgn_dsgn217i1nors', 'm06dsgn_dsgn0111i1nsmg', 'm06dsgn_dsgn0112i1nsmg', 'm06dsgn_dsgn0114i1nsmg', 'm06dsgn_dsgn0115i1nsmg']),
            ('IdleAlert', ['m06dsgn_dsgn195i1nors', 'm06dsgn_dsgn0109i1nsmg', 'm06dsgn_dsgn0118i1nsmg', 'm06dsgn_dsgn0123i1nsmg']),
        ]),
    }),
    ('Ren_GDI_EagleCommand', {
        'cls': 'infantry',
        'comment': '; AVS_005 GDI Eagle Base tactical radio command (189 Hz)',
        'speaker': 'EVAL,MX0_GDIEAGLEBASE',
        'side': 'GDI',
        'events': OrderedDict([
            ('Select', ['m00_fail0005eval', 'm03dsgn_dsgn0059i1eval', 'm10dsgn_dsgn0045a1eval', 'm10dsgn_dsgn0065a1eval', 'm02dsgn_dsgn0013i1eval']),
            ('Produced', ['m01eval_dsgn0006i1eval', 'm01vggb_dsgn0048r1eval', 'm02dsgn_dsgn0098i1eval']),
            ('Move', ['m01eval_dsgn0023i1eval', 'm01eval_dsgn0065i1eval', 'm07dsgn_dsgn0051r1eval', 'm10dsgn_dsgn0084i1eval']),
            ('Attack', ['m01eval_dsgn0111a1eval', 'm02dsgn_dsgn0025i1eval', 'mx0_gdieaglebase_143']),
            ('EnemySpotted', ['m10dsgn_dsgn0040i1eval', 'm10dsgn_dsgn0061i1eval', 'm10dsgn_dsgn0076i1eval', 'm10dsgn_dsgn0038i1eval']),
            ('NeedBackup', ['m01vggb_dsgn0048r1eval', 'm02dsgn_dsgn0098i1eval', 'm01eval_dsgn0046i1eval', 'm01eval_dsgn0086i1eval', 'm01eval_dsgn0187i1eval']),
            ('FriendlyFire', ['m00ffire_005in_eval', 'm00ffire_006in_eval', 'm01eval_dsgn0061i1eval']),
            ('KillStructure', ['m10dsgn_dsgn0005i1eval', 'm02dsgn_dsgn0007i1eval', 'm02dsgn_dsgn0114i1eval', 'm02dsgn_dsgn0160i1eval']),
            ('CombatOver', ['m10dsgn_dsgn0084i1eval', 'm01eval_dsgn0020a1eval', 'm03dsgn_dsgn0059i1eval']),
        ]),
    }),
    ('Ren_Mutant_CyberAcolyte', {
        'cls': 'infantry',
        'comment': '; AVS_020 ACTOR_GRP_11 ultra-low 78 Hz cybernetic mutant voice',
        'speaker': 'MOAC,MSTM',
        'side': 'Mutant',
        'events': OrderedDict([
            ('Select', ['m00mstm_ctor0001i1mstm', 'm00mstm_stor0001i1mstm', 'm00moac_stor0001i1moac', 'm00stoi_001in_moac']),
            ('SelectAlert', ['m00mstm_ctoa0001i1mstm', 'm00mstm_ctos0001i1mstm', 'm00mstm_hftd0001i1mstm', 'm00mstm_sftd0001i1mstm']),
            ('Move', ['m00gcbb_kill0014i1moac', 'm00kill_002in_moac', 'm00stoc_004in_moac']),
            ('Attack', ['m00decx_001in_moac', 'm00decx_002in_moac', 'm00decx_003in_moac']),
            ('EnemySpotted', ['m00stoc_009in_mstm', 'm00itos_002in_moac', 'm00itos_004in_moac']),
            ('FriendlyFire', ['m00dfax_001in_moac', 'm00dfax_003in_moac', 'm00tdfa_002in_moac', 'm00tdfa_003in_moac', 'm00ffire_001in_moac', 'm00ffire_002in_moac', 'm00ffire_003in_moac']),
            ('Kill', ['m00avis_kiov0002i1moac', 'm00gsrs_kiam0002i1moac', 'm00gsrs_kisq0002i1moac', 'm00vct2_kill0014i1moac', 'm00gcxp_kill0015i1mstm', 'm00gsrs_kiov0003i1mstm', 'm00gsrs_kisq0003i1mstm', 'm00vgor_kill0015i1mstm']),
            ('KillStructure', ['m00bntu_kill0016i1moac', 'm00bntu_kill0017i1mstm']),
            ('KillStreak', ['m00avis_kick0030i1moac', 'm00avis_kick0031i1mstm']),
            ('KillBurn', ['m00avis_kifi0003i1moac']),
            ('KillChem', ['m00gsrs_kitb0002i1moac', 'm00gsrs_kibv0002i1moac']),
        ]),
    }),
    ('Ren_Tactical_EVA', {
        'cls': 'vehicle',
        'comment': '; AVS_001/003/032 tactical onboard computer voice (202 Hz)',
        'speaker': 'EVAG,EVAN,00-N',
        'side': None,
        'events': OrderedDict([
            ('Select', ['00-n002e', '00-n004e', '00-n022e', 'm00evag_dsgn0005i1evag_snd_alternate']),
            ('SelectAlert', ['00-c164e', '00-n060e']),
            ('Move', ['00-n026e', '00-c074e', 'm00evag_dsgn0017i1evag_snd_alternate']),
            ('Attack', ['nuklnch1', 'radfatl1', '00-c162e']),
            ('EnemySpotted', ['transsee', '00-n032e']),
            ('FriendlyFire', ['00-n064e', '00-n066e']),
            ('Kill', ['estrucx', '00-n006e', '00-n030e', '00-n034e']),
            ('KillStructure', ['estrucx', '00-n006e', '00-n030e', '00-n034e']),
            ('IdleDamaged', ['01-i000e', '01-i004e', '01-i006e', '01-i016e', '01-i026e']),
        ]),
    }),
    ('Ren_Nod_BlackHandCommand', {
        'cls': 'infantry',
        'comment': '; AVS_014 ACTOR_GRP_02 142 Hz baritone Black Hand officer',
        'speaker': 'NBMG,CCNC',
        'side': 'Nod',
        'events': OrderedDict([
            ('Select', ['m00nbmg_poai0001i1nbmg', 'm00nbmg_pose0001i1nbmg', 'm00nbmg_hfax0001i1nbmg', 'm00pwvr_aqob0033i1nbmg']),
            ('Move', ['m00nbmg_dfax0001i1nbmg', 'm00asqr_kill0032i1nbmg', 'm00nbmg_heax0001i1nbmg']),
            ('Attack', ['m00nbmg_atos0001i1nbmg', 'm00nbmg_rtos0001i1nbmg', 'm03dsgn_dsgn0105i1nbmg']),
            ('EnemySpotted', ['m00nbmg_hesx0001i1nbmg', 'm00gnod_secx0031i3nbmg']),
            ('UnderFire', ['m00gnod_gcon0043i3nbmg', 'm00nbmg_poco0001i1nbmg', 'm00gnod_secx0045a3nbmg']),
            ('Kill', ['m00bgwf_kill0032i1nbmg', 'm00bntu_kill0032i1nbmg', 'm00ccfm_kisq0018i1nbmg', 'm00gsrs_kiov0018i1nbmg', 'm00vgor_kill0030i1nbmg', 'm00gnod_kill0034r3nbmg']),
            ('Idle', ['m00nbmg_stor0001i1nbmg', 'm00gnod_gcon0036i3nbmg', 'm00gnod_gcon0041i3nbmg', 'm00gnod_gcon0043i1nbmg']),
            ('AlertOver', ['m00nbmg_ctoa0001i1nbmg', 'm00nbmg_stoa0001i1nbmg']),
        ]),
    }),
])

METADATA_KEYS = {'SPEAKER', 'SIDE', 'LEVEL'}


def load_source_index():
    """Map lowercase clip stem (both full and stripped `_snd`) -> source WAV path."""
    if not os.path.isfile(ACOUSTIC_CSV):
        raise FileNotFoundError(ACOUSTIC_CSV)
    # Also read unresolved CSV and clusters JSON as declared inputs for validation.
    for req in (UNRESOLVED_CSV, CLUSTERS_JSON):
        if not os.path.isfile(req):
            raise FileNotFoundError(req)
    with open(CLUSTERS_JSON, encoding='utf-8') as f:
        clusters = json.load(f)
    if not clusters.get('clusters'):
        raise RuntimeError('voice_clusters.json has no clusters')

    by_stem = {}
    with open(ACOUSTIC_CSV, encoding='utf-8', newline='') as f:
        for row in csv.DictReader(f):
            rel = row['rel_path'].replace('/', os.sep)
            src = os.path.normpath(os.path.join(REF_RENEGADE, rel))
            full_stem = os.path.splitext(row['original_file'])[0].lower()
            by_stem[full_stem] = src
            if full_stem.endswith('_snd'):
                by_stem.setdefault(full_stem[:-4], src)
    return by_stem


def split_csv_vals(raw):
    return [x.strip() for x in raw.split(',') if x.strip()]


def dedup_preserve(items):
    seen = set()
    out = []
    for x in items:
        k = x.lower()
        if k not in seen:
            seen.add(k)
            out.append(x)
    return out


def collect_protected_refs(ini):
    """Collect (set_lower, stem_lower) pairs used by `[Conv_*]` or `assignments.json`."""
    protected = set()
    for i, line in enumerate(ini.lines):
        m = re.match(r'^\s*\[(Conv_[^\]]+)\]\s*$', line, re.I)
        if not m:
            continue
        sec = m.group(1)
        kv = ini.keys(sec)
        for k, v in kv.items():
            if ':' in v and k.upper() not in ('SPEAKERS',):
                s_name, clip = v.split(':', 1)
                protected.add((s_name.strip().lower(), clip.strip().lower()))

    if os.path.isfile(ASSIGNMENTS_JSON):
        with open(ASSIGNMENTS_JSON, encoding='utf-8') as f:
            raw = json.load(f)
        def walk(obj):
            if isinstance(obj, str) and obj.startswith('chatter:'):
                rel = obj[8:]
                if '/' in rel:
                    s_name, fname = rel.split('/', 1)
                    protected.add((s_name.lower(), os.path.splitext(fname)[0].lower()))
            elif isinstance(obj, list):
                for x in obj:
                    walk(x)
            elif isinstance(obj, dict):
                for v in obj.values():
                    walk(v)
        walk(raw)
    return protected


def valid_existing_wav(path, limit_s, skip_dur_check=False):
    h = bc.read_wav_header(path)
    if not (h and h['tag'] == 1 and h['ch'] == 1 and h['bits'] == 16 and h['rate'] == bc.SR and h['data_bytes']):
        return False, 'bad wav header %s' % h
    if skip_dur_check:
        return True, None
    dur = (h['data_bytes'] // 2) / bc.SR
    if dur < bc.MIN_DUR_S or dur > limit_s:
        return False, 'duration %.2fs outside [%.1fs, %.1fs]' % (dur, bc.MIN_DUR_S, limit_s)
    return True, None


def ensure_clip(set_name, stem, cls, is_idle, src_index, preserve_set, force=False, dry_run=False):
    """Ensure `Chatter/<set_name>/<stem>.wav` exists, passes quality checks, and is PCM 22050 Hz mono."""
    dst = os.path.join(CHATTER_DIR, set_name, stem + '.wav')
    limit_s = bc.LIMIT_IDLE_S if is_idle else bc.LIMIT_RESPONSE_S
    skip_dur = stem.lower() in preserve_set

    if not force and os.path.isfile(dst):
        ok, err = valid_existing_wav(dst, limit_s, skip_dur_check=skip_dur)
        if ok:
            return True, 'kept'
        if skip_dur:
            return False, 'preserved file invalid: %s' % err

    if skip_dur:
        return False, 'missing preserved file %s' % dst

    src = src_index.get(stem.lower())
    if not src or not os.path.isfile(src):
        return False, 'missing source wav for %s' % stem

    if dry_run:
        return True, 'would-treat'

    tmp = dst + '.tmp.wav'
    try:
        rec = rt.treat(src, set_name, stem, cls, is_idle, tmp)
        ok, bad, m = bc.check_output(tmp, rec, limit_s, rec['target'], rec['ceil'])
        if bad:
            if os.path.isfile(tmp):
                os.remove(tmp)
            return False, '; '.join(bad)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        os.replace(tmp, dst)
        return True, 'treated (%.2fs, %.1f LUFS)' % (m['duration'], m['lufs_after'])
    finally:
        if os.path.isfile(tmp):
            os.remove(tmp)


def build_merged_events(ini, set_name, spec):
    """Return OrderedDict of event_key -> list[stem] for `set_name` before quality gating."""
    if spec['mode'] == 'rebuild':
        return OrderedDict((k, list(v)) for k, v in spec['events'].items())

    remove = {x.lower() for x in spec.get('remove', set())}
    existing = ini.keys(set_name)
    out = OrderedDict()
    for k, v in existing.items():
        if k.upper() in METADATA_KEYS:
            continue
        out[k] = [s for s in split_csv_vals(v) if s.lower() not in remove]
    for k, adds in spec.get('add', {}).items():
        out.setdefault(k, [])
        out[k] = dedup_preserve(out[k] + list(adds))
    return out


def upsert_voiceset_section(ini, set_name, speaker, side, event_map, comment=None, before=None):
    """Write or update one `[Ren_*]` section in-place, preserving surrounding INI structure."""
    block = ['[%s]' % set_name]
    if comment:
        block.append(comment)
    block.append('Speaker=%s' % speaker)
    if side is not None:
        block.append('Side=%s' % side)
    block.append('Level=1.0')
    for k, stems in event_map.items():
        if stems:
            block.append('%s=%s' % (k, ','.join(stems)))

    s, e = ini._section_range(set_name)
    if s is None:
        full_block = block + ['']
        if before:
            b_idx, _ = ini._section_range(before)
            if b_idx is not None:
                ini.lines[b_idx:b_idx] = full_block
                return True
        if ini.lines and ini.lines[-1].strip():
            ini.lines.append('')
        ini.lines += full_block
        return True

    # Preserve existing blank trailing separator lines at section tail.
    end_nonblank = e
    while end_nonblank > s + 1 and not ini.lines[end_nonblank - 1].strip():
        end_nonblank -= 1
    old_body = ini.lines[s:end_nonblank]
    if old_body == block:
        return False
    ini.lines[s:end_nonblank] = block
    return True


def sync(force=False, dry_run=False):
    src_index = load_source_index()
    ini = IniText(CHATTER_INI)
    protected = collect_protected_refs(ini)
    report = {'updated': [], 'added': [], 'dropped': [], 'pruned': [], 'ini_changed': False}

    # Check `[VoiceSets]` 1..122 continuity and append 123..128 if missing.
    vs_map = ini.keys('VoiceSets')
    existing_vs = [vs_map[str(i)] for i in range(1, len(vs_map) + 1) if str(i) in vs_map]
    target_vs = list(existing_vs)
    for new_name in NEW_SETS:
        if new_name not in target_vs:
            target_vs.append(new_name)
    if target_vs != existing_vs:
        ini.replace_list_section('VoiceSets', target_vs)
        report['ini_changed'] = True

    all_targets = list(UPDATE_SETS.items()) + list(NEW_SETS.items())
    for set_name, spec in all_targets:
        cls = spec['cls']
        preserve_set = {x.lower() for x in spec.get('preserve', set())}
        if set_name in UPDATE_SETS:
            raw_events = build_merged_events(ini, set_name, spec)
        else:
            raw_events = OrderedDict((k, list(v)) for k, v in spec['events'].items())

        # Treat and quality-gate each clip per event's limit class.
        clean_events = OrderedDict()
        clip_cache = {}  # (stem_lower, is_idle) -> (ok, note)
        active_stems = set(preserve_set)
        treated_count = 0
        kept_count = 0

        for ev, stems in raw_events.items():
            is_idle = ev in bc.IDLE_EVENTS
            passed = []
            for stem in dedup_preserve(stems):
                ck = (stem.lower(), is_idle)
                if ck not in clip_cache:
                    clip_cache[ck] = ensure_clip(
                        set_name, stem, cls, is_idle, src_index, preserve_set, force=force, dry_run=dry_run
                    )
                ok, note = clip_cache[ck]
                if ok:
                    passed.append(stem)
                    active_stems.add(stem.lower())
                    if note.startswith('treated'):
                        treated_count += 1
                    elif note == 'kept':
                        kept_count += 1
                else:
                    report['dropped'].append((set_name, ev, stem, note))
            if passed:
                clean_events[ev] = passed

        # Enforce hard requirement: >= 2 valid clips for Select, Move, Attack.
        for req_ev in REQUIRED_CORE_EVENTS:
            n = len(clean_events.get(req_ev, []))
            if n < MIN_CORE_CLIPS:
                raise RuntimeError(
                    'Quality gate failed: %s event %s has %d valid clips (< %d)' % (set_name, req_ev, n, MIN_CORE_CLIPS)
                )

        section_changed = upsert_voiceset_section(
            ini,
            set_name,
            speaker=spec['speaker'],
            side=spec['side'],
            event_map=clean_events,
            comment=spec.get('comment'),
            before='Profiles' if set_name in NEW_SETS else None,
        )
        if section_changed:
            report['ini_changed'] = True

        # Only prune retired WAVs inside the 7 updated Ren_* directories.
        if set_name in UPDATE_SETS:
            folder = os.path.join(CHATTER_DIR, set_name)
            if os.path.isdir(folder):
                for fname in sorted(os.listdir(folder)):
                    if not fname.lower().endswith('.wav'):
                        continue
                    stem_lower = os.path.splitext(fname)[0].lower()
                    if stem_lower in active_stems:
                        continue
                    if (set_name.lower(), stem_lower) in protected:
                        raise RuntimeError('Refusing to prune protected ref %s/%s' % (set_name, fname))
                    fp = os.path.join(folder, fname)
                    if not dry_run:
                        os.remove(fp)
                    report['pruned'].append('%s/%s' % (set_name, fname))
            report['updated'].append((set_name, kept_count, treated_count, section_changed))
        else:
            report['added'].append((set_name, kept_count, treated_count, section_changed))

    if report['ini_changed'] and not dry_run:
        # Assert ASCII/latin-1 roundtrip and save via IniText.
        ('\n'.join(ini.lines)).encode('latin-1')
        ini.save()

    return report


def main():
    ap = argparse.ArgumentParser(description='Sync purified & new Renegade AVS Chatter voice sets.')
    ap.add_argument('--force', action='store_true', help='Re-treat clips even if valid PCM WAVs already exist')
    ap.add_argument('--dry-run', action='store_true', help='Report planned actions without writing INI or WAVs')
    args = ap.parse_args()

    rep = sync(force=args.force, dry_run=args.dry_run)
    print('Updated existing sets (%d):' % len(rep['updated']))
    for name, kept, treated, chg in rep['updated']:
        print('  %-26s kept=%d treated=%d ini_changed=%s' % (name, kept, treated, chg))
    print('New sets (%d):' % len(rep['added']))
    for name, kept, treated, chg in rep['added']:
        print('  %-26s kept=%d treated=%d ini_changed=%s' % (name, kept, treated, chg))
    print('Quality-dropped candidate entries (%d):' % len(rep['dropped']))
    for name, ev, stem, reason in rep['dropped']:
        print('  %-26s %-13s %-34s -> %s' % (name, ev, stem, reason))
    print('Pruned retired WAVs (%d):' % len(rep['pruned']))
    for p in rep['pruned']:
        print('  ' + p)
    print('CHATTER.INI changed:', rep['ini_changed'])


if __name__ == '__main__':
    main()
