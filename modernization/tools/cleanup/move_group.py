"""Logged renames for the project cleanup. Nothing is deleted; every move is a same-volume rename.

    py -I move_group.py move <stage> <list.csv> [--dry]   list.csv rows: from,to   (absolute paths)
    py -I move_group.py undo <stage>                      replay the log backwards for one stage (renames back)

The log is <DIST>/_backup/move-log.csv with the columns from,to,time,stage. A row is written (and flushed) BEFORE
its rename is made. If the rename fails (a locked file, a sharing violation) the item is retried a few times with a
wait, then left where it is, and a second row with the stage `<stage>:not-moved` is written for it; the undo ignores
every row whose `to` does not exist or whose `from` exists. A move is refused when the destination exists, when the
source is missing, when the two are on different volumes, or when the game or a build tool is running.
"""
import csv
import os
import subprocess
import sys
import time

DIST = os.environ.get('SUN_DIST_DIR', 'C:/Westwood/SUN-dist')
LOG = os.path.join(DIST, '_backup', 'move-log.csv')
BUSY = ('game.exe', 'game_bench.exe', 'msbuild.exe', 'cl.exe', 'link.exe', 'cmake.exe', 'ninja.exe', 'mspdbsrv.exe')


def running():
    out = subprocess.run(['tasklist', '/fo', 'csv', '/nh'], capture_output=True, text=True).stdout.lower()
    return [b for b in BUSY if '"%s"' % b in out]


def volume(path):
    p = os.path.abspath(path)
    while not os.path.exists(p):
        p = os.path.dirname(p)
    return os.stat(p).st_dev


def log_row(f, src, dst, stage):
    f.write(','.join('"%s"' % x.replace('"', '""') for x in (src, dst, time.strftime('%Y-%m-%dT%H:%M:%S'), stage)) + '\n')
    f.flush()
    os.fsync(f.fileno())


def move(stage, rows, dry=False):
    busy = running()
    if busy:
        print('STOP: running:', busy)
        return 1
    os.makedirs(os.path.dirname(LOG), exist_ok=True)
    new = not os.path.exists(LOG)
    done = skipped = failed = 0
    with open(LOG, 'a', encoding='utf-8', newline='') as f:
        if new:
            f.write('from,to,time,stage\n')
        for src, dst in rows:
            src = os.path.normpath(src)
            dst = os.path.normpath(dst)
            if not os.path.lexists(src):
                print('skip (source missing):', src)
                skipped += 1
                continue
            if os.path.lexists(dst):
                print('skip (destination exists):', dst)
                skipped += 1
                continue
            if volume(src) != volume(os.path.dirname(dst)):
                print('skip (other volume, not forced):', src)
                skipped += 1
                continue
            if dry:
                print('would move', src, '->', dst)
                continue
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            log_row(f, src, dst, stage)
            ok = False
            for attempt in range(4):
                try:
                    os.rename(src, dst)
                    ok = True
                    break
                except OSError as e:
                    err = e
                    time.sleep(3)
            if ok:
                done += 1
            else:
                failed += 1
                log_row(f, src, dst, stage + ':not-moved')
                print('NOT MOVED (locked?):', src, err)
    print('stage %s: moved %d, skipped %d, not moved %d' % (stage, done, skipped, failed))
    return 1 if failed else 0


def undo(stage):
    rows = [r for r in csv.DictReader(open(LOG, encoding='utf-8')) if r['stage'] == stage]
    n = 0
    for r in reversed(rows):
        if os.path.lexists(r['to']) and not os.path.lexists(r['from']):
            os.makedirs(os.path.dirname(r['from']), exist_ok=True)
            os.rename(r['to'], r['from'])
            n += 1
    print('undone %d moves of stage %s' % (n, stage))
    return 0


def main(a):
    if len(a) >= 4 and a[1] == 'move':
        rows = [(r[0], r[1]) for r in csv.reader(open(a[3], encoding='utf-8')) if r and not r[0].startswith('#')]
        return move(a[2], rows, '--dry' in a)
    if len(a) >= 3 and a[1] == 'undo':
        return undo(a[2])
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv))
