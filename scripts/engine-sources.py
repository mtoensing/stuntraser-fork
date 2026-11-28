#!/usr/bin/env python3
"""Generate the minimal pipelining change without modifying the submodule."""
from pathlib import Path
root=Path(__file__).resolve().parents[1]
out=root/'build/generated';out.mkdir(parents=True,exist_ok=True)
def write(name, text):
    p=out/name
    if not p.exists() or p.read_text()!=text:p.write_text(text)
e=root/'upstream/nativeshvc/src/engine'
s=(e/'picture.c').read_text()
assert 'static rr_frame frames[2];' in s and 'cur ^= 1;' in s
s=s.replace('static rr_frame frames[2];','static rr_frame frames[3];')
s=s.replace('cur ^= 1;','cur = (cur + 1) % 3;')
write('picture.c',s)
s=(e/'loop.c').read_text()
start=s.index('static void render_thread(void *arg)')
end=s.index('/* ---- the game thread',start)
part=s[start:end]
request='''        hs_want = 1;
        host_cond_broadcast(game_wake);
'''
assert part.count(request)==1
part=part.replace(request,'',1)
prime='''    /* Prime once. After taking a packet, request the next one while this
       packet is rendered. Three packet arenas keep the queued, rendering
       and next-to-fill storage separate; at most one packet is queued. */
    host_mutex_lock(hs_lock);
    hs_want = 1;
    host_cond_broadcast(game_wake);
    host_mutex_unlock(hs_lock);
'''
part=part.replace('    for (;;) {\n',prime+'    for (;;) {\n',1)
part=part.replace('        p = hs_packet;\n','        p = hs_packet;\n'+request,1)
s=s[:start]+part+s[end:]
write('loop.c',s)
# Cull distant scenery after transforming it to camera space. Parked tyres
# belong to a nearby car and must survive the extra-scenery cutoff.
p=root/'native/stuntracefx/src/fx/fx_far.c'
s=p.read_text()
anchor='    nparked = 0;'
pos=s.index(anchor,s.index('void fx_far_pass(void)'))
s=s[:pos]+'''    const char *limit = getenv("STUNTRASER_DRAW_DISTANCE");
    /* -1 means uncapped. Unlisted courses keep the standard cutoff. */
    static const int measured_distance[0x17] = {
        [0x00] = -1, [0x01] = -1, [0x02] = -1, [0x03] = -1,
        [0x05] = -1, [0x06] = -1, [0x07] = -1, [0x08] = -1,
        [0x09] = -1, [0x0B] = -1, [0x0F] = -1, [0x14] = -1, [0x15] = -1,
    };
    int course_distance = g.course < sizeof measured_distance / sizeof measured_distance[0]
                        ? measured_distance[g.course] : 0;
    long distance = limit ? strtol(limit, NULL, 10) : course_distance ? course_distance : 8192;
    int full = getenv("STUNTRASER_FULL_DISTANCE") != NULL || (!limit && course_distance == -1);

'''+s[pos:]
anchor='        if (v[2] + radius < 0)'
assert s.count(anchor)==1
s=s.replace(anchor,'''        if (!full && !fx_ram[FX_FAR_BANK + rec + FX_FAR_PARKED] &&
            (distance <= 0 || v[2] - radius > distance))
            continue;
'''+anchor)
write('fx_far.c',s)
