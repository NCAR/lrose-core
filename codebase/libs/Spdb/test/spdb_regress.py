#!/usr/bin/env python3
#
# spdb_regress.py - SPDB read regression on the test corpus
#
# Runs SpdbQuery from two LROSE installs (a reference, e.g. master, and a
# candidate) over every set in the corpus and every get mode: times,
# header, time lists (all, 3600 s, 900 s across midnight), latest, and
# for three sample days: interval (all, refs-only, data_type, data_type2,
# unique), exact, closest, before, after (with respect_zero), valid,
# latest with data_type, and the day's time list; plus epoch-day cases
# where a set has a 19700101 file. Request times and data types are taken
# from real chunks in the index files.
#
# Outputs go to OUT/ref and OUT/new, one file per case, and
# OUT/results.json. Differences are listed at the end; each one must be
# explained by an intended change or treated as a bug.
#
# Usage:
#   spdb_regress.py --ref ~/lrose/bin --new ~/lrose-spdb/bin \
#       [--corpus $SPDB_TEST_CORPUS] out_dir
#
# See README.md and docs/spdb/SpdbUpgradePlan.md section 8.

import os, sys, glob, struct, subprocess, time, hashlib, json, argparse
from concurrent.futures import ThreadPoolExecutor
ap = argparse.ArgumentParser()
ap.add_argument('--ref', required=True, help='bin dir of the reference install')
ap.add_argument('--new', required=True, help='bin dir of the candidate install')
ap.add_argument('--corpus', default=os.environ.get('SPDB_TEST_CORPUS', ''))
ap.add_argument('--jobs', type=int, default=8)
ap.add_argument('out')
opt = ap.parse_args()
if not opt.corpus:
    sys.exit('set --corpus or SPDB_TEST_CORPUS')
CORPUS = opt.corpus
BINS = {'ref': os.path.join(os.path.expanduser(opt.ref), 'SpdbQuery'),
        'new': os.path.join(os.path.expanduser(opt.new), 'SpdbQuery')}
OUT = opt.out
HDR = 64 + 320 + 5760
def tstr(t): return time.strftime('%Y %m %d %H %M %S', time.gmtime(t))
def refs(f):
    b = open(f, 'rb').read()
    n = struct.unpack('>80i', b[64:384])[3]
    r = []
    for i in range(n):
        o = HDR + i*24
        if o + 24 > len(b): break
        r.append(struct.unpack('>iiiiII', b[o:o+24]))
    return r
cases = []
for man in open(os.path.join(CORPUS, 'MANIFEST')):
    if man.startswith('#'): continue
    f = man.split('\t'); name = f[0]; d = os.path.join(CORPUS, name)
    files = sorted(x for x in glob.glob(d + '/*.indx') if os.path.basename(x)[:8].isdigit())
    real = [x for x in files if not os.path.basename(x).startswith('1970') and refs(x)]
    empty = [os.path.basename(x) for x in files if not refs(x)]
    if empty: print('EMPTY day files', name, empty)
    big = int(f[8]) > 20000 or int(f[10]) > 100000
    win = 600 if int(f[10]) > 100000 else (7200 if big else 86400)
    picks = sorted(set([real[0], real[len(real)//2], real[-1]]))
    ca = []
    ca.append(('times', ['-mode', 'times']))
    ca.append(('header_mid', ['-mode', 'header', '-time', None]))  # filled below
    t_first = refs(real[0])[0][0]
    t_last = max(r[0] for r in refs(real[-1]))
    ca.append(('timelist_all', ['-mode', 'timelist', '-start', tstr(t_first - 1), '-end', tstr(t_last + 1)]))
    ca.append(('timelist_3600', ['-mode', 'timelist', '-start', tstr(t_first - 1), '-end', tstr(t_last + 1), '-min_interval', '3600']))
    ca.append(('latest', ['-mode', 'latest']))
    hdr_t = None
    for k, p in enumerate(picks):
        rr = refs(p)
        if not rr: continue
        mid = rr[len(rr)//2]; t = mid[0]; dt = mid[2]; dt2 = mid[3]
        hdr_t = hdr_t or t
        day0 = (t // 86400) * 86400
        s, e = (day0, day0 + 86399) if win == 86400 else (t - win//2, t + win//2)
        tag = 'd%d' % k
        ca += [
          (tag+'_interval', ['-mode', 'interval', '-start', tstr(s), '-end', tstr(e)]),
          (tag+'_interval_refs', ['-mode', 'interval', '-start', tstr(s), '-end', tstr(e), '-refs_only']),
          (tag+'_interval_dt', ['-mode', 'interval', '-start', tstr(s), '-end', tstr(e), '-data_type', str(dt)]),
          (tag+'_interval_uniq', ['-mode', 'interval', '-start', tstr(s), '-end', tstr(e), '-unique', 'latest']),
          (tag+'_exact', ['-mode', 'exact', '-time', tstr(t)]),
          (tag+'_exact_dt', ['-mode', 'exact', '-time', tstr(t), '-data_type', str(dt)]),
          (tag+'_closest', ['-mode', 'closest', '-time', tstr(t + 37), '-margin', '3600']),
          (tag+'_before', ['-mode', 'before', '-time', tstr(t + 37), '-margin', '3600']),
          (tag+'_after', ['-mode', 'after', '-time', tstr(t - 37), '-margin', '3600']),
          (tag+'_after_dt_rz', ['-mode', 'after', '-time', tstr(t - 37), '-margin', '3600', '-data_type', str(dt), '-respect_zero']),
          (tag+'_before_dt', ['-mode', 'before', '-time', tstr(t + 37), '-margin', '86400', '-data_type', str(dt)]),
          (tag+'_valid', ['-mode', 'valid', '-time', tstr(t)]),
          (tag+'_latest_dt', ['-mode', 'latest', '-data_type', str(dt)]),
          (tag+'_timelist_day', ['-mode', 'timelist', '-start', tstr(day0), '-end', tstr(day0 + 86399)]),
        ]
        if dt2:
            ca.append((tag+'_interval_dt2', ['-mode', 'interval', '-start', tstr(s), '-end', tstr(e), '-data_type2', str(dt2)]))
    # midnight crossing if consecutive real days exist
    days = [os.path.basename(x)[:8] for x in real]
    for a, b2 in zip(days, days[1:]):
        ta = time.mktime(time.strptime(a, '%Y%m%d')) - time.timezone
        tb = time.mktime(time.strptime(b2, '%Y%m%d')) - time.timezone
        if tb - ta == 86400:
            ca.append(('midnight_interval', ['-mode', 'interval', '-start', tstr(tb - win//2), '-end', tstr(tb + win//2)]))
            ca.append(('midnight_timelist_900', ['-mode', 'timelist', '-start', tstr(tb - 7200), '-end', tstr(tb + 7200), '-min_interval', '900']))
            break
    if any(os.path.basename(x).startswith('1970') for x in files):
        ca.append(('epoch_interval', ['-mode', 'interval', '-start', '1970 01 01 00 00 00', '-end', '1970 01 01 23 59 59']))
        ca.append(('epoch_exact', ['-mode', 'exact', '-time', '1970 01 01 00 00 00']))
    for cn, args in ca:
        args = [tstr(hdr_t) if a is None else a for a in args]
        cases.append((name, cn, ['-url', d] + args))
def run(job):
    name, cn, args = job
    res = {}
    for k, b in BINS.items():
        od = os.path.join(OUT, k, name); os.makedirs(od, exist_ok=True)
        path = os.path.join(od, cn + '.txt')
        t0 = time.time()
        try:
            p = subprocess.run([b] + args, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=600)
            out, err, rc = p.stdout, p.stderr, p.returncode
        except subprocess.TimeoutExpired:
            out, err, rc = b'', b'TIMEOUT', -99
        open(path, 'wb').write(out)
        open(path + '.err', 'wb').write(err)
        res[k] = dict(rc=rc, md5=hashlib.md5(out).hexdigest(), n=len(out), secs=round(time.time()-t0, 2))
    return dict(set=name, case=cn, args=args, **res)
with ThreadPoolExecutor(opt.jobs) as ex:
    results = list(ex.map(run, cases))
json.dump(results, open(os.path.join(OUT, 'results.json'), 'w'), indent=1)
same = sum(1 for r in results if r['ref']['md5'] == r['new']['md5'] and r['ref']['rc'] == r['new']['rc'])
print('cases', len(results), 'identical', same, 'different', len(results) - same)
for r in results:
    if not (r['ref']['md5'] == r['new']['md5'] and r['ref']['rc'] == r['new']['rc']):
        print('DIFF', r['set'], r['case'], 'rc', r['ref']['rc'], r['new']['rc'], 'bytes', r['ref']['n'], r['new']['n'])
