# SPDX-License-Identifier: GPL-2.0-or-later
# Ported from V41, Copyright (c) 1989-2002 Warren Furlow; (c) Christoph Giesselink.
"""Reference model of V41 R9O module page placement.

Ported from V41 R9O HP41File.cpp HP41::LoadMOD (three passes: validate and
count grouped pages; place grouped pages first-fit from page 8 in each
bank; place single pages, POSITION_ANY first-fit from page 8, fixed pages at
their number). Modules are placed in list order and each page marks its
(bank, page) used immediately, as V41 loads each image. Not modelled: W&W
RAMBOX/HEPAX RAM overlay pages (V41 lets ROM load over RAMBOX RAM) and
MOD validation errors. Used by tools/compare_v41_placement.py; see
doc/native/v41-module-configuration.md.
"""
import struct
ANY,LOWER,UPPER,EVEN,ODD,ORDERED=0x1f,0x2f,0x3f,0x4f,0x5f,0x6f
def pages(path):
    d=open(path,'rb').read()
    fmt=d[:5].rstrip(b'\0').decode('latin-1')
    n=d[696]; size=5188 if fmt=='MOD1' else 8260
    out=[]
    for i in range(n):
        m=d[729+i*size:729+i*size+36]
        out.append(dict(page=m[29],group=m[30],bank=m[31],bankgroup=m[32],ram=m[33]))
    return out
def place(mods, used=None):
    """mods: list of page lists in load order. used: set of (bank,page) occupied (mainframe).
    Returns list per module of list of (bank,page) or None when V41 would fail."""
    used=set(used or ())
    result=[]
    for pl in mods:
        res=[None]*len(pl)
        G={k:[0]*8 for k in (LOWER,UPPER,ODD,EVEN,ORDERED)}
        isused=lambda p,b:(b,p) in used
        for i,pg in enumerate(pl):                          # pass 1
            if pg['group']: G.setdefault(pg['page'],[0]*8); G[pg['page']][pg['group']-1]-=1
        for i,pg in enumerate(pl):                          # pass 2
            if not pg['group']: continue
            g=pg['group']-1; P=pg['page']; b=pg['bank']
            L,U,O,E,R=G[LOWER][g],G[UPPER][g],G[ODD][g],G[EVEN][g],G[ORDERED][g]
            if P==LOWER and U>0: page=U-1
            elif P==LOWER and L>0: page=L
            elif P==UPPER and L>0: page=L+1
            elif P==UPPER and U>0: page=U
            elif P==ODD and E>0: page=E+1
            elif P==ODD and O>0: page=O
            elif P==EVEN and O>0: page=O-1
            elif P==EVEN and E>0: page=E
            elif P==ORDERED and R>0: G[ORDERED][g]+=1; page=G[ORDERED][g]
            else:
                if L and U:
                    page=8
                    while page<=0xe and (isused(page,b) or isused(page+1,b)): page+=1
                elif L or U:
                    page=8
                    while page<=0xf and isused(page,b): page+=1
                elif E and O:
                    page=8
                    while page<=0xe and (isused(page,b) or isused(page+1,b)): page+=2
                elif E:
                    page=8
                    while page<=0xe and isused(page,b): page+=2
                elif O:
                    page=8
                    while page<=0xe and isused(page+1,b): page+=2
                elif R:
                    count=-R; page=8
                    while page<=0x10-count:
                        free=0
                        for p2 in range(page,0x10):
                            if not isused(p2,b): free+=1
                            else: break
                        if count<=free: break
                        page+=1
                else:
                    page=8
                    while page<=0xf and isused(page,b): page+=1
                if P==LOWER: G[LOWER][g]=page
                elif P==UPPER: page+=1; G[UPPER][g]=page
                elif P==EVEN: G[EVEN][g]=page
                elif P==ODD: page+=1; G[ODD][g]=page
                elif P==ORDERED: G[ORDERED][g]=page
            res[i]=(b,page)
            if page>0xf or ((b,page) in used and not pg['ram']): res=None; break
            used.add((b,page))
        if res is None: result.append(None); continue
        for i,pg in enumerate(pl):                          # pass 3
            if pg['group']: continue
            b=pg['bank']
            if pg['page']==ANY:
                page=8
                while page<=0xf and isused(page,b): page+=1
            else: page=pg['page']
            res[i]=(b,page)
            if page>0xf or ((b,page) in used and not pg['ram']): res=None; break
            used.add((b,page))
        if res is None: result.append(None); continue
        result.append(sorted(res))
    return result
