"""
GTA IV SCO (scr\x0e / scr\x0d) Decryptor & Exact Bytecode Disassembler
"""
import os
import struct
import sys
from pyrpfiv.crypto import extract_aes_key, decrypt_toc

# Verified GTA IV 1.2.0.59 RAGE SCO VM Opcodes
# (Small int push: 0x50..0xFF -> val = op - 0x60, i.e. -16 .. +159)
OPCODES = {
    0x00: ('NOP', ''),
    0x01: ('IADD', ''),
    0x02: ('ISUB', ''),
    0x03: ('IMUL', ''),
    0x04: ('IDIV', ''),
    0x05: ('IMOD', ''),
    0x06: ('INOT', ''),
    0x07: ('INEG', ''),
    0x08: ('IEQ', ''),
    0x09: ('INE', ''),
    0x0A: ('IGT', ''),
    0x0B: ('IGE', ''),
    0x0C: ('ILT', ''),
    0x0D: ('ILE', ''),
    0x0E: ('FADD', ''),
    0x0F: ('FSUB', ''),
    0x10: ('FMUL', ''),
    0x11: ('FDIV', ''),
    0x12: ('FMOD', ''),
    0x13: ('FNEG', ''),
    0x14: ('FEQ', ''),
    0x15: ('FNE', ''),
    0x16: ('FGT', ''),
    0x17: ('FGE', ''),
    0x18: ('FLT', ''),
    0x19: ('FLE', ''),
    0x1A: ('VADD', ''),
    0x1B: ('VSUB', ''),
    0x1C: ('VMUL', ''),
    0x1D: ('VDIV', ''),
    0x1E: ('VNEG', ''),
    0x1F: ('IAND', ''),
    0x20: ('IOR', ''),
    0x21: ('IXOR', ''),
    0x22: ('JUMP', 'u32'),
    0x23: ('JUMPF', 'u32'),
    0x24: ('JUMPT', 'u32'),
    0x25: ('ITOF', ''),
    0x26: ('FTOI', ''),
    0x27: ('FTOV', ''),
    0x28: ('PUSH_U16', 'u16'),
    0x29: ('PUSH_I32', 'i32'),
    0x2A: ('PUSH_F32', 'f32'),
    0x2B: ('DUP', ''),
    0x2C: ('POP', ''),
    0x2D: ('CALL_NATIVE', 'native'),
    0x2E: ('CALL', 'u32'),
    0x2F: ('FN_BEGIN', 'fn'),
    0x30: ('FN_END', 'fnend'),
    0x31: ('REF_GET', ''),
    0x32: ('REF_SET', ''),
    0x33: ('REF_PEEK_SET', ''),
    0x34: ('ARRAY_TO_STACK', ''),
    0x35: ('STACK_TO_ARRAY', ''),
    0x36: ('GET_LOCAL_P', ''),
    0x37: ('GET_GLOBAL_P', ''),
    0x38: ('PROTECT_GET', ''),
    0x39: ('PROTECT_SET', ''),
    0x3A: ('STR_CPY', 'u8'),
    0x3B: ('ITOS', 'u8'),
    0x3C: ('STR_CAT', 'u8'),
    0x3D: ('STR_CAT_INT', 'u8'),
    0x3E: ('MEM_CPY', ''),
    0x3F: ('GET_STATIC_P', ''),
    0x40: ('GET_GLOBAL_VAR_P', ''),
    0x41: ('GET_FRAME_P', ''),
    0x42: ('SWITCH', 'switch'),
    0x43: ('PUSH_STR', 'str'),
    0x44: ('PUSH_NULL_STR', ''),
    0x45: ('STR_CPY2', 'u8'),
    0x46: ('ITOS2', 'u8'),
    0x47: ('STR_CAT2', 'u8'),
    0x48: ('STR_CAT_INT2', 'u8'),
    0x49: ('EXIT', ''),
}

def decrypt_sco_file(sco_path, exe_path):
    key = extract_aes_key(exe_path)
    raw = open(sco_path, 'rb').read()
    magic, code_sz, static_cnt, global_cnt, flags, sig = struct.unpack_from('<IIIIII', raw, 0)
    code_enc = raw[24:24+code_sz]
    if raw[:4] == b'scr\x0e':
        n = (len(code_enc) // 16) * 16
        code = decrypt_toc(code_enc[:n], key) + code_enc[n:]
    else:
        code = code_enc
    statics_enc = raw[24+code_sz : 24+code_sz + static_cnt*4]
    if raw[:4] == b'scr\x0e':
        ns = (len(statics_enc) // 16) * 16
        statics = decrypt_toc(statics_enc[:ns], key) + statics_enc[ns:]
    else:
        statics = statics_enc
    return code, statics, static_cnt, global_cnt, flags

def disasm_range(code, start=0, end=None):
    if end is None:
        end = len(code)
    pc = start
    out = []
    while pc < end:
        op = code[pc]
        addr = pc
        pc += 1
        if op >= 0x50:
            val = op - 0x60
            out.append((addr, 'PUSH_S', str(val)))
            continue
        if op not in OPCODES:
            out.append((addr, f'UNK_0x{op:02X}', ''))
            continue
        mnem, spec = OPCODES[op]
        if spec == '':
            out.append((addr, mnem, ''))
        elif spec == 'u8':
            v = code[pc]; pc += 1
            out.append((addr, mnem, str(v)))
        elif spec == 'u16':
            v = struct.unpack_from('<H', code, pc)[0]; pc += 2
            out.append((addr, mnem, str(v)))
        elif spec == 'i32':
            v = struct.unpack_from('<i', code, pc)[0]; pc += 4
            out.append((addr, mnem, str(v)))
        elif spec == 'u32':
            v = struct.unpack_from('<I', code, pc)[0]; pc += 4
            out.append((addr, mnem, f'0x{v:05X}'))
        elif spec == 'f32':
            v = struct.unpack_from('<f', code, pc)[0]; pc += 4
            out.append((addr, mnem, f'{v:.3f}'))
        elif spec == 'native':
            ac = code[pc]; rc = code[pc+1]
            nh = struct.unpack_from('<I', code, pc+2)[0]
            pc += 6
            out.append((addr, mnem, f'args={ac} ret={rc} hash=0x{nh:08X}'))
        elif spec == 'fn':
            ac = code[pc]
            fs = struct.unpack_from('<H', code, pc+1)[0]
            pc += 3
            out.append((addr, mnem, f'args={ac} frame={fs}'))
        elif spec == 'fnend':
            ac = code[pc]; rc = code[pc+1]; pc += 2
            out.append((addr, mnem, f'args={ac} ret={rc}'))
        elif spec == 'switch':
            cnt = code[pc]; pc += 1
            cases = []
            for _ in range(cnt):
                cv, tgt = struct.unpack_from('<iI', code, pc); pc += 8
                cases.append(f'{cv}->0x{tgt:05X}')
            out.append((addr, mnem, f'({cnt}) ' + ', '.join(cases[:8]) + (' ...' if cnt > 8 else '')))
        elif spec == 'str':
            # GTA IV PUSH_STR is u8 len followed by len bytes!
            slen = code[pc]; pc += 1
            s = code[pc:pc+slen].rstrip(b'\x00').decode('latin1', errors='replace')
            pc += slen
            out.append((addr, mnem, repr(s)))
    return out

if __name__ == '__main__':
    exe = r'C:\Program Files (x86)\Steam\steamapps\common\Grand Theft Auto IV\GTAIV\GTAIV.exe'
    sco = sys.argv[1]
    code, statics, sc, gc, fl = decrypt_sco_file(sco, exe)
    insns = disasm_range(code)
    print(f'Disassembled {len(insns)} instructions from {os.path.basename(sco)}')
    # Show all SWITCH instructions and FN_BEGINs
    switches = [x for x in insns if x[1] == 'SWITCH']
    print(f'Found {len(switches)} SWITCH instructions:')
    for a, m, arg in switches[:25]:
        print(f'  0x{a:05X}: {m} {arg}')
