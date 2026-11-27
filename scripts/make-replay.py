#!/usr/bin/env python3
"""Translate an upstream deterministic controller play to NativeSHVC input."""
import pathlib,sys
# Original SNES button names -> default host keyboard bindings.
keys={'B':'5a','Y':'41','SELECT':'10','START':'0d','UP':'26','DOWN':'28','LEFT':'25','RIGHT':'27','A':'58','X':'53','L':'51','R':'57'}
lines=[s.split('#')[0].strip() for s in pathlib.Path(sys.argv[1]).read_text().splitlines()]
def expand(lines):
    out=[];i=0
    while i<len(lines):
        l=lines[i];i+=1
        if l.startswith('repeat '):
            body=[]
            while lines[i]!='end':body.append(lines[i]);i+=1
            i+=1;out+=expand(body)*int(l.split()[1])
        elif l:out.append(l)
    return out
frame=0
for l in expand(lines):
    p=l.split()
    if p[0]=='wait':frame+=int(p[1])
    elif p[0] in ('hold','press'):
        print(frame,' '.join('key='+keys[b] for b in p[1].upper().split('+')))
        frame+=int(p[2]) if p[0]=='hold' else 1
        print(frame)
    elif p[0]!='shot':raise SystemExit('Unsupported instruction: '+l)
