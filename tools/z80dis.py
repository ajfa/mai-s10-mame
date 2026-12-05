"""Small Z80 disassembler: z80dis.py file [org_hex] [start_hex] [end_hex]"""
import sys

R = ['B', 'C', 'D', 'E', 'H', 'L', '(HL)', 'A']
RP = ['BC', 'DE', 'HL', 'SP']
RP2 = ['BC', 'DE', 'HL', 'AF']
CC = ['NZ', 'Z', 'NC', 'C', 'PO', 'PE', 'P', 'M']
ALU = ['ADD A,', 'ADC A,', 'SUB ', 'SBC A,', 'AND ', 'XOR ', 'OR ', 'CP ']
ROT = ['RLC', 'RRC', 'RL', 'RR', 'SLA', 'SRA', 'SLL', 'SRL']
IM = ['0', '0', '1', '2', '0', '0', '1', '2']
BLI = {(4, 0): 'LDI', (4, 1): 'CPI', (4, 2): 'INI', (4, 3): 'OUTI',
       (5, 0): 'LDD', (5, 1): 'CPD', (5, 2): 'IND', (5, 3): 'OUTD',
       (6, 0): 'LDIR', (6, 1): 'CPIR', (6, 2): 'INIR', (6, 3): 'OTIR',
       (7, 0): 'LDDR', (7, 1): 'CPDR', (7, 2): 'INDR', (7, 3): 'OTDR'}


def dis(mem, org, pc):
    start = pc

    def b():
        nonlocal pc
        v = mem[pc - org] if 0 <= pc - org < len(mem) else 0
        pc += 1
        return v

    def w():
        lo = b()
        return lo | (b() << 8)

    def sb(v):
        return v - 256 if v > 127 else v

    op = b()
    idx = None
    if op in (0xDD, 0xFD):
        idx = 'IX' if op == 0xDD else 'IY'
        op = b()
        if op in (0xDD, 0xFD, 0xED):
            pc -= 1
            return 'NOP*', pc - start

    def r(i, d=None):
        if idx is None:
            return R[i]
        if i == 6:
            return '(%s%+d)' % (idx, d)
        if i == 4:
            return idx + 'H'
        if i == 5:
            return idx + 'L'
        return R[i]

    def rp(i):
        return idx if (idx and i == 2) else RP[i]

    def rp2(i):
        return idx if (idx and i == 2) else RP2[i]

    if op == 0xCB:
        if idx:
            d = sb(b())
            op2 = b()
            tgt = '(%s%+d)' % (idx, d)
        else:
            op2 = b()
            tgt = R[op2 & 7]
        x, y = op2 >> 6, (op2 >> 3) & 7
        if x == 0:
            s = '%s %s' % (ROT[y], tgt)
        else:
            s = '%s %d,%s' % (['', 'BIT', 'RES', 'SET'][x], y, tgt)
        return s, pc - start

    if op == 0xED:
        op2 = b()
        x, y, z, p, q = op2 >> 6, (op2 >> 3) & 7, op2 & 7, (op2 >> 4) & 3, (op2 >> 3) & 1
        s = 'DB ED,%02X' % op2
        if x == 1:
            if z == 0:
                s = 'IN %s,(C)' % R[y] if y != 6 else 'IN (C)'
            elif z == 1:
                s = 'OUT (C),%s' % (R[y] if y != 6 else '0')
            elif z == 2:
                s = ('SBC HL,' if q == 0 else 'ADC HL,') + RP[p]
            elif z == 3:
                nn = w()
                s = 'LD (%04XH),%s' % (nn, RP[p]) if q == 0 else 'LD %s,(%04XH)' % (RP[p], nn)
            elif z == 4:
                s = 'NEG'
            elif z == 5:
                s = 'RETI' if y == 1 else 'RETN'
            elif z == 6:
                s = 'IM ' + IM[y]
            else:
                s = ['LD I,A', 'LD R,A', 'LD A,I', 'LD A,R', 'RRD', 'RLD', 'NOP', 'NOP'][y]
        elif x == 2 and (y, z) in BLI:
            s = BLI[(y, z)]
        return s, pc - start

    x, y, z, p, q = op >> 6, (op >> 3) & 7, op & 7, (op >> 4) & 3, (op >> 3) & 1

    def mem_r(i):
        if idx and i == 6:
            return r(6, sb(b()))
        return r(i)

    if x == 0:
        if z == 0:
            if y == 0: s = 'NOP'
            elif y == 1: s = "EX AF,AF'"
            else:
                d = sb(b())
                t = (pc + d) & 0xFFFF
                s = ['', '', 'DJNZ ', 'JR ', 'JR NZ,', 'JR Z,', 'JR NC,', 'JR C,'][y] + '%04XH' % t
        elif z == 1:
            s = 'LD %s,%04XH' % (rp(p), w()) if q == 0 else 'ADD %s,%s' % (rp(2), rp(p))
        elif z == 2:
            if q == 0:
                s = ['LD (BC),A', 'LD (DE),A', 'LD (%04XH),' + rp(2), 'LD (%04XH),A'][p]
            else:
                s = ['LD A,(BC)', 'LD A,(DE)', 'LD ' + rp(2) + ',(%04XH)', 'LD A,(%04XH)'][p]
            if '%' in s:
                s = s % w()
        elif z == 3:
            s = ('INC ' if q == 0 else 'DEC ') + rp(p)
        elif z in (4, 5):
            s = ('INC ' if z == 4 else 'DEC ') + mem_r(y)
        elif z == 6:
            t = mem_r(y)
            s = 'LD %s,%02XH' % (t, b())
        else:
            s = ['RLCA', 'RRCA', 'RLA', 'RRA', 'DAA', 'CPL', 'SCF', 'CCF'][y]
    elif x == 1:
        if op == 0x76:
            s = 'HALT'
        elif idx and (y == 6 or z == 6):
            d = sb(b())
            a = r(y, d) if y == 6 else R[y]
            c = r(z, d) if z == 6 else R[z]
            s = 'LD %s,%s' % (a, c)
        else:
            s = 'LD %s,%s' % (r(y), r(z))
    elif x == 2:
        s = ALU[y] + mem_r(z)
    else:
        if z == 0: s = 'RET ' + CC[y]
        elif z == 1:
            if q == 0: s = 'POP ' + rp2(p)
            else: s = ['RET', 'EXX', 'JP (%s)' % rp(2), 'LD SP,%s' % rp(2)][p]
        elif z == 2: s = 'JP %s,%04XH' % (CC[y], w())
        elif z == 3:
            if y == 0: s = 'JP %04XH' % w()
            elif y == 2: s = 'OUT (%02XH),A' % b()
            elif y == 3: s = 'IN A,(%02XH)' % b()
            elif y == 4: s = 'EX (SP),%s' % rp(2)
            elif y == 5: s = 'EX DE,HL'
            elif y == 6: s = 'DI'
            else: s = 'EI'
        elif z == 4: s = 'CALL %s,%04XH' % (CC[y], w())
        elif z == 5:
            if q == 0: s = 'PUSH ' + rp2(p)
            else: s = 'CALL %04XH' % w()
        elif z == 6: s = ALU[y] + '%02XH' % b()
        else: s = 'RST %02XH' % (y * 8)
    return s, pc - start


def main():
    data = open(sys.argv[1], 'rb').read()
    org = int(sys.argv[2], 16) if len(sys.argv) > 2 else 0
    pc = int(sys.argv[3], 16) if len(sys.argv) > 3 else org
    end = int(sys.argv[4], 16) if len(sys.argv) > 4 else org + len(data)
    while pc < end:
        s, n = dis(data, org, pc)
        raw = ' '.join('%02X' % data[pc - org + i] for i in range(n) if pc - org + i < len(data))
        print('%04X  %-12s %s' % (pc, raw, s))
        pc += n


if __name__ == '__main__':
    main()
