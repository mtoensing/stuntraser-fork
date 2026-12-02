#!/usr/bin/env python3
"""Compile upstream shaders to GLES 3.2, preserving explicit bindings."""
import importlib.machinery, json, pathlib, subprocess, tempfile, sys, re
sys.dont_write_bytecode = True
root=pathlib.Path(__file__).resolve().parents[1]
n=root/'upstream/nativeshvc'; e=n/'src/engine/shaders'; r=n/'src/render/shaders'
out=root/'build/shaders'; out.mkdir(parents=True,exist_ok=True)
programs='fill tiles blocks mode7 sprites image list lines field plane tint overlay placed tiles_solid sprites_solid sprites_p2 sprites_solid_p2 list_mesh show mips mips_layer'.split()
def convert(src,stage,dest,mesh=False):
    # Affine pixel varyings are reconstructed below without an extension.
    src=src.replace('noperspective ', '')
    with tempfile.TemporaryDirectory() as td:
        p=pathlib.Path(td)/('shader.'+stage); p.write_text(src)
        spv=pathlib.Path(td)/'s.spv'
        subprocess.run(['glslangValidator','-V','-DFRAG' if stage=='frag' else '-DVERT','-I'+str(e),'-o',str(spv),str(p)],check=True,stdout=subprocess.DEVNULL)
        cmd=['spirv-cross',str(spv),'--es','--version','310','--no-420pack-extension']
        if stage=='vert': cmd += ['--fixup-clipspace']
        result=subprocess.check_output(cmd,text=True)
        result=result.replace('noperspective ', '')
        # H700 r20p0 exposes zero vertex-stage SSBOs. A 2D R32UI texture
        # carries the same read-only words and is available to both stages.
        result=re.sub(r'layout\(binding = 1, std430\) readonly buffer W\s*\{.*?\} (\w+);',
                      'layout(binding = 1) uniform highp usampler2D stun_words;',result,flags=re.S)
        for prefix in ('nshvc_data.w[','data.w['):
            while prefix in result:
                start=result.rfind(prefix); i=start+len(prefix); end=i; depth=1
                while depth:
                    if result[end]=='[': depth+=1
                    if result[end]==']': depth-=1
                    end+=1
                idx=result[i:end-1]
                expr='texelFetch(stun_words, ivec2(int('+idx+') & 1023, int('+idx+') >> 10), 0).r'
                result=result[:start]+expr+result[end:]

        # Reconstruct affine pixel coordinates using perspective varyings.
        # q_i = p_i * clip_w_i; q_fragment * gl_FragCoord.w = sum(lambda_i*p_i).
        for name in ('v_p','nshvc_p'):
            if stage == 'frag':
                pattern=r'(layout\(location = \d+\) in highp vec2 )'+name+r';'
                result=re.sub(pattern,lambda m:m.group(1)+name+'_raw;\n#define '+name+' ('+name+'_raw * gl_FragCoord.w)',result)
            elif re.search(r'out highp vec2 '+name+r';',result) or re.search(r'out vec2 '+name+r';',result):
                at=result.rfind('}')
                result=result[:at]+f'    {name} *= gl_Position.w;\n'+result[at:]
        # Mali's proprietary driver lacks clip-distance extensions. Interpolate
        # the homogeneous plane distances and reject fragments outside them.
        # Positive clip w preserves each distance's sign under interpolation.
        if stage == 'vert':
            if 'gl_ClipDistance' in result:
                result=result.replace('out float gl_ClipDistance[3];','layout(location = 15) out highp vec3 stun_clip;').replace('gl_ClipDistance','stun_clip')
        elif mesh:
            result=re.sub(r'(?m)^(layout\()',r'layout(location = 15) in highp vec3 stun_clip;\n\1',result,count=1)
            result=result.replace('void main()\n{','void main()\n{\n    if (any(lessThan(stun_clip, vec3(0.0)))) discard;')
        # Link inter-stage varyings by name on ES 3.1. Custom game fragments
        # and engine fragments use different names for the same locations.
        direction = 'out' if stage == 'vert' else 'in'
        declaration = rf'layout\(location = (\d+)\) ({direction} (?:[a-z]+p )?\w+ )(\w+);'
        for binding, qualifier, name in re.findall(declaration, result):
            result = re.sub(
                rf'layout\(location = {binding}\) {qualifier}{name};',
                f'{qualifier}stun_varying_{binding};', result)
            result = re.sub(rf'\b{name}\b', f'stun_varying_{binding}', result)
        dest.write_text(result)
for k,name in enumerate(programs):
    for stage in ('vert','frag'):
        p=(e if k<18 else r)/(name+'.'+stage)
        if not p.exists(): p=e/(name.split('_')[0]+'.'+stage)
        convert(p.read_text(),stage,out/f'{k}.{stage}',mesh=(k==17))
mod=importlib.machinery.SourceFileLoader('upstream_shaders',str(n/'tools/nshvc-shaders')).load_module()
for p in (root/'native/stuntracefx/shaders').glob('*.shade'):
    convert(mod.PRE+p.read_text()+mod.POST,'frag',out/(p.stem+'.gles'))
    convert(mod.PRE+p.read_text()+mod.POST,'frag',out/(p.stem+'.mesh.gles'),mesh=True)
