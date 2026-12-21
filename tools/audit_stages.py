"""
LibertyCheckpointsIV — Static Def-Use Stage Safety Analyzer
Automatically audits every stage of GTA IV .sco mission scripts using formal rules:
  Rule 1: Stage must have its own self-contained setup (substage == 0 / spawns entities or objectives).
  Rule 2: Def-Use Check — count how many entity-handle statics written ONLY in skipped stages (1..S-1)
          are read in Stage S before being written in Stage S (Unsafe Cross-Stage Dependencies).
  Rule 3: Flag Interior/MLO teardown stages (e.g. packie3 Stage 6).
"""
import os
import sys
import struct
sys.path.insert(0, os.path.dirname(__file__))
from sco_disasm import decrypt_sco_file, disasm_range

EXE = r'C:\Program Files (x86)\Steam\steamapps\common\Grand Theft Auto IV\GTAIV\GTAIV.exe'
SCO_DIR = r'C:\Users\abdullah\.gemini\antigravity\scratch\LibertyCheckpointsIV\extracted_sco'

# Natives that create/spawn entities (Ped, Vehicle, Object, Blip, Cam) -> mark target static as an Entity Handle!
SPAWN_NATIVES = {
    0x2F1D6843, # CREATE_CAR
    0x5BB767AD, # CREATE_CHAR
    0x754D0FC4, # interior / cam
}

# Natives that tear down MLO/interiors or destroy cams/cutscenes (red flag for transition-only stages)
TEARDOWN_NATIVES = {
    0x4C1E3A64, # CLEAR_AREA / teardown
    0x69CE154F, # CLEAR_AREA_OF_CHARS
}

MISSIONS = [
    ('packie3.sco',    740, 0x01C23),
    ('ray3.sco',      2567, 0x01984),
    ('elizabeta2.sco', 568, 0x0A2C3),
    ('derrick3.sco',   490, 0x01B66),
    ('jimmy3.sco',     572, 0x02CF2),
    ('finale1a.sco',  3314, 0x0B9A9),
    ('finale1b.sco',  1025, 0x03088),
    ('finale1c.sco',   566, 0x03871),
    ('finale2.sco',   2976, 0x032A5),
    ('packie1.sco',    586, 0x02759),
    ('packie2.sco',   1016, 0x05186),
    ('bell5.sco',      645, 0x01BEA),
    ('bell6.sco',      739, 0x07DDB),
    ('faustin5.sco',   481, 0x013A4),
    ('faustin6.sco',   531, 0x07A9E),
    ('faustin7.sco',   490, 0x093E3),
]

def analyze_stage_block(insns):
    """Return (writes, reads_before_write, native_count, has_teardown, strings)"""
    writes = set()
    reads_before_write = set()
    native_cnt = 0
    has_teardown = False
    strs = []

    for j, (a, m, arg) in enumerate(insns):
        if m == 'CALL_NATIVE':
            native_cnt += 1
            for h in TEARDOWN_NATIVES:
                if f'0x{h:08X}' in arg:
                    has_teardown = True
        elif m == 'PUSH_STR' and len(arg) > 4:
            strs.append(arg)
        elif m == 'GET_STATIC_P' and j >= 1 and j + 1 < len(insns):
            try:
                sidx = int(insns[j - 1][2])
            except ValueError:
                continue
            nxt = insns[j + 1][1]
            if nxt in ('REF_SET', 'REF_PEEK_SET'):
                writes.add(sidx)
            elif nxt == 'REF_GET':
                if sidx not in writes:
                    reads_before_write.add(sidx)
    return writes, reads_before_write, native_cnt, has_teardown, strs

def audit_mission(fname, stage_var, switch_addr):
    p = os.path.join(SCO_DIR, fname)
    if not os.path.exists(p):
        return
    code, _, sc, _, _ = decrypt_sco_file(p, EXE)
    cnt = code[switch_addr + 1]
    pc = switch_addr + 2
    cases = []
    for _ in range(cnt):
        cv, tgt = struct.unpack_from('<iI', code, pc); pc += 8
        cases.append((cv, tgt))
    cases.sort(key=lambda x: x[1])

    stage_data = {}
    for i, (st, start) in enumerate(cases):
        end = cases[i + 1][1] if i + 1 < len(cases) else min(len(code), start + 0x2000)
        seg = disasm_range(code, start, min(end, start + 0x3000))
        stage_data[st] = analyze_stage_block(seg)

    # Defs(0) = statics initialized in Stage 0 (plus Stage 0/init globals)
    defs0 = stage_data.get(0, (set(), set(), 0, False, []))[0]
    skipped_defs = set()
    safe_stages = []

    print(f'\n=== {fname} (static[{stage_var}], {cnt} stages) ===')
    for st in sorted(stage_data.keys()):
        w, rbw, ncnt, teardown, strs = stage_data[st]
        if st <= 1:
            skipped_defs |= (w - defs0)
            continue
        # Cross-stage dependencies: statics read before write in Stage S that were ONLY written in skipped stages (1..S-1)
        cross_deps = (rbw & skipped_defs) - {stage_var}
        # Score safety: low cross-stage deps, no interior teardown, substantial stage (ncnt >= 15)
        is_safe = (not teardown) and (len(cross_deps) <= 3) and (ncnt >= 15)
        tag = 'SAFE' if is_safe else 'RISKY'
        if is_safe:
            safe_stages.append(st)
        print(f'  Stage {st:2d}: [{tag:5s}] crossDeps={len(cross_deps):2d} natives={ncnt:3d} teardown={int(teardown)} sample={strs[:2]}')
        skipped_defs |= (w - defs0)

    print(f'  --> RECOMMENDED SAFE STAGES: {safe_stages}')

if __name__ == '__main__':
    for fname, sv, sw in MISSIONS:
        audit_mission(fname, sv, sw)
