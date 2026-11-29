import sys,os
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
sys.argv=sys.argv[:1]
import mapdump as M
for name in M.MAPS:
    data,src=M.F.get(name); ini=M.parse_ini(data.decode('latin1'))
    houses=[v for k,v in ini.get('HOUSES',{}).items() if k!='__name__']
    player=ini.get('BASIC',{}).get('PLAYER','')
    pal=[x.strip().upper() for x in ini.get(player.upper(),{}).get('ALLIES','').split(',')]
    trig=ini.get('TRIGGERS',{});evs=ini.get('EVENTS',{});acts=ini.get('ACTIONS',{})
    for tid,tv in trig.items():
        if tid=='__name__':continue
        for e in M.parse_events(evs,tid):
            if e[0] in (9,10,11,15,16,17):
                hi=int(e[2]) if e[0] not in (15,16) else None
                hn=houses[hi] if hi is not None and 0<=hi<len(houses) else '?'
                side=ini.get(hn.upper(),{}).get('SIDE','?') if hn!='?' else '?'
                allied = hn.upper() in pal
                a=[M.act_name(x[0]).replace('TACTION_','') for x in M.parse_actions(acts,tid) if x[0]!='?']
                if (side=='Civilian' or allied or hn.upper() in ('NEUTRAL','SPECIAL')) and ('LOSE' in a or 'WIN' in a or e[0] in (10,11)):
                    print(name,tid,M.split(tv)[2],M.ev_name(e[0]),'house=',hn,side,'allied' if allied else '', a[:6])
