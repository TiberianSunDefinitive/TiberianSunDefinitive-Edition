#!/usr/bin/env python3
"""Lists the provinces (atoms) of a new World Domination Tour theatre's domain, for the author of its table.

Usage: py -X utf8 -I theatre_atoms.py <Token> [--csv [path]] [--country ADM0]

One line per province of the theatre (world.json), sorted by country then north to south: the country code, the
province name exactly as a selector takes it (the adm1 code where a name occurs twice in a country), its land area
in km2, its centre (lat, lon), and the share an original theatre (North America, Europe, East Asia) already covers.
A province fully covered by an original theatre is listed with 100% and takes nothing when named. With --csv the
same as CSV (to the path given, or to stdout). The first run of a theatre builds a cache (a minute or so).
"""
import argparse
import collections
import csv
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import theatre_lib as tl   # noqa: E402


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('token')
    ap.add_argument('--csv', nargs='?', const='-', default=None)
    ap.add_argument('--country', help='only this country code')
    a = ap.parse_args()
    world = tl.load_world()
    entry = tl.theatre_entry(world, a.token)
    if entry['source'] != 'provinces':
        raise SystemExit('%s is an original theatre: it is not built from provinces' % a.token)
    dom = tl.domain(a.token)
    rows = [d for d in dom['atoms'] if not a.country or d['adm0'] == a.country]
    dup = collections.Counter((d['adm0'], d['name']) for d in dom['atoms'])
    fields = ['country', 'country_name', 'province', 'adm1_code', 'selector', 'land_km2', 'free_km2', 'lat', 'lon', 'covered_by_original']
    out = []
    for d in rows:
        sel = d['name'] if dup[(d['adm0'], d['name'])] == 1 and d['name'] else d['code']
        out.append(dict(country=d['adm0'], country_name=d['adm0name'], province=d['name'], adm1_code=d['code'],
                        selector="('%s', %r)" % (d['adm0'], sel), land_km2=round(d['land_km2']), free_km2=round(d['rest_km2']),
                        lat=round(d['lat'], 2), lon=round(d['lon'], 2), covered_by_original='%.0f%%' % (100 * d['covered'])))
    if a.csv is not None:
        f = sys.stdout if a.csv == '-' else open(a.csv, 'w', newline='', encoding='utf-8')
        w = csv.DictWriter(f, fieldnames=fields)
        w.writeheader()
        for r in out:
            w.writerow(r)
        if f is not sys.stdout:
            f.close()
            print('wrote', a.csv, len(out), 'provinces')
        return
    print('%s (%s): %d provinces, %d countries; land %.0f km2, of it free of the original theatres %.0f km2' % (
        entry['token'], entry['name'], len(rows), len({d['adm0'] for d in rows}),
        sum(d['land_km2'] for d in rows), sum(d['rest_km2'] for d in rows)))
    if tl.wraps(dom):
        print('This theatre lies on both sides of the antimeridian: for the axis its longitudes count on past 180 '
              '(counted from %.0f); cuts use plain longitudes (a lon range with lo > hi runs across 180).' % dom['cut'])
    cur = None
    for r, d in zip(out, rows):
        if d['adm0'] != cur:
            cur = d['adm0']
            sub = [x for x in rows if x['adm0'] == cur]
            print('\n%s  %s: %d provinces, %.0f km2 free' % (cur, d['adm0name'], len(sub), sum(x['rest_km2'] for x in sub)))
        print('  %-44s %9s km2  %6.2f %7.2f  %s' % (r['selector'], format(r['free_km2'], ','), r['lat'], r['lon'],
                                                   'original covers ' + r['covered_by_original'] if d['covered'] >= 0.005 else ''))


if __name__ == '__main__':
    main()
