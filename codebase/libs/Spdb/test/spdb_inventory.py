#!/usr/bin/env python3
#
# spdb_inventory.py - summarise legacy SPDB directories (.indx/.data)
#
# Reads each directory's index headers and the refs of up to 5 sample
# days. Prints one tab-separated line per directory: dir, prod_id, label,
# days, first day, last day, MB, chunks/day (mean, max), chunk bytes
# (mean, max), number of data_type and data_type2 values, lead time
# storage, chunks with stored compression, chunks with tags, chunks
# sampled. Used to build the corpus MANIFEST.
#
# Usage: spdb_inventory.py dir_list
#   dir_list: lines of "count dir" (as from: find ... -name '*.indx'
#             -printf '%h\n' | sort | uniq -c)
import sys, os, struct, glob, collections
HDR = 64 + 80*4 + 1440*4       # label, 80 si32, minute_posn
REF, AUX = 24, 48
def hdr(path):
    with open(path, 'rb') as f:
        b = f.read(HDR)
    if len(b) < HDR: return None
    label = b[:64].split(b'\0')[0].decode('latin1', 'replace')
    v = struct.unpack('>80i', b[64:64+320])
    return dict(label=label, prod_id=v[2], n_chunks=v[3], frag=v[4], data=v[5],
                lead=v[14])
def refs(path, n, maxn=20000):
    n = min(n, maxn)
    with open(path, 'rb') as f:
        f.seek(HDR); rb = f.read(n*REF); ab = f.read(n*AUX)
    out = []
    for i in range(len(rb)//REF):
        vt, et, dt, dt2, off, ln = struct.unpack('>iiiiII', rb[i*REF:(i+1)*REF])
        comp, tag = 0, b''
        if len(ab) >= (i+1)*AUX:
            a = ab[i*AUX:(i+1)*AUX]
            comp = struct.unpack('>I', a[4:8])[0]; tag = a[24:48].split(b'\0')[0]
        out.append((vt, et, dt, dt2, ln, comp, tag))
    return out
for line in open(sys.argv[1]):
    line = line.strip()
    if not line: continue
    cnt, d = line.split(None, 1)
    files = sorted(glob.glob(os.path.join(d, '*.indx')))
    files = [f for f in files if os.path.basename(f)[:8].isdigit()]
    if not files: continue
    days = [os.path.basename(f)[:8] for f in files]
    size = sum(os.path.getsize(f) + (os.path.getsize(f[:-5]+'.data') if os.path.exists(f[:-5]+'.data') else 0) for f in files)
    h = hdr(files[-1])
    if h is None: continue
    # sample up to 5 days spread over the range
    idx = sorted(set([0, len(files)//4, len(files)//2, 3*len(files)//4, len(files)-1]))
    nch, dts, dt2s, comps, tags, lens, oo = [], set(), set(), 0, 0, [], 0
    tot = 0
    for i in idx:
        hh = hdr(files[i])
        if not hh: continue
        rr = refs(files[i], hh['n_chunks'])
        nch.append(hh['n_chunks'])
        prev = None
        for r in rr:
            dts.add(r[2]); dt2s.add(r[3]); lens.append(r[4]); tot += 1
            if r[5]: comps += 1
            if r[6]: tags += 1
    mean = sum(nch)/len(nch) if nch else 0
    print('\t'.join(str(x) for x in [
        d, h['prod_id'], h['label'], len(files), days[0], days[-1],
        '%.1f' % (size/1e6), '%.0f' % mean, max(nch) if nch else 0,
        '%.0f' % (sum(lens)/len(lens)) if lens else 0, max(lens) if lens else 0,
        len(dts), len(dt2s), h['lead'], comps, tags, tot]))
