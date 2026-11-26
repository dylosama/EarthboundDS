#!/usr/bin/env python3
"""Minimal 65816 disassembler for poking at a HiROM image during development.
usage: dis65816.py rom.sfc ADDR [count] [m x]   (ADDR like c08272; m/x = 0 for 16-bit)"""
import sys
T = """BRK i8|ORA dx_|COP i8|ORA sr|TSB d|ORA d|ASL d|ORA dl|PHP|ORA im|ASL A|PHD|TSB a|ORA a|ASL a|ORA al
BPL r|ORA d_y|ORA d_|ORA sry|TRB d|ORA dx|ASL dx|ORA dly|CLC|ORA ay|INC A|TCS|TRB a|ORA ax|ASL ax|ORA alx
JSR a|AND dx_|JSL al|AND sr|BIT d|AND d|ROL d|AND dl|PLP|AND im|ROL A|PLD|BIT a|AND a|ROL a|AND al
BMI r|AND d_y|AND d_|AND sry|BIT dx|AND dx|ROL dx|AND dly|SEC|AND ay|DEC A|TSC|BIT ax|AND ax|ROL ax|AND alx
RTI|EOR dx_|WDM i8|EOR sr|MVP mv|EOR d|LSR d|EOR dl|PHA|EOR im|LSR A|PHK|JMP a|EOR a|LSR a|EOR al
BVC r|EOR d_y|EOR d_|EOR sry|MVN mv|EOR dx|LSR dx|EOR dly|CLI|EOR ay|PHY|TCD|JML al|EOR ax|LSR ax|EOR alx
RTS|ADC dx_|PER rl|ADC sr|STZ d|ADC d|ROR d|ADC dl|PLA|ADC im|ROR A|RTL|JMP a_|ADC a|ROR a|ADC al
BVS r|ADC d_y|ADC d_|ADC sry|STZ dx|ADC dx|ROR dx|ADC dly|SEI|ADC ay|PLY|TDC|JMP ax_|ADC ax|ROR ax|ADC alx
BRA r|STA dx_|BRL rl|STA sr|STY d|STA d|STX d|STA dl|DEY|BIT im|TXA|PHB|STY a|STA a|STX a|STA al
BCC r|STA d_y|STA d_|STA sry|STY dx|STA dx|STX dy|STA dly|TYA|STA ay|TXS|TXY|STZ a|STA ax|STZ ax|STA alx
LDY ix|LDA dx_|LDX ix|LDA sr|LDY d|LDA d|LDX d|LDA dl|TAY|LDA im|TAX|PLB|LDY a|LDA a|LDX a|LDA al
BCS r|LDA d_y|LDA d_|LDA sry|LDY dx|LDA dx|LDX dy|LDA dly|CLV|LDA ay|TSX|TYX|LDY ax|LDA ax|LDX ay|LDA alx
CPY ix|CMP dx_|REP i8|CMP sr|CPY d|CMP d|DEC d|CMP dl|INY|CMP im|DEX|WAI|CPY a|CMP a|DEC a|CMP al
BNE r|CMP d_y|CMP d_|CMP sry|PEI d|CMP dx|DEC dx|CMP dly|CLD|CMP ay|PHX|STP|JML a_l|CMP ax|DEC ax|CMP alx
CPX ix|SBC dx_|SEP i8|SBC sr|CPX d|SBC d|INC d|SBC dl|INX|SBC im|NOP|XBA|CPX a|SBC a|INC a|SBC al
BEQ r|SBC d_y|SBC d_|SBC sry|PEA a|SBC dx|INC dx|SBC dly|SED|SBC ay|PLX|XCE|JSR ax_|SBC ax|INC ax|SBC alx"""
OPS = [e.split() + [''] * (2 - len(e.split())) for row in T.split('\n') for e in row.split('|')]
FMT = {'': '', 'A': 'A', 'i8': '#$%02x', 'd': '$%02x', 'dx': '$%02x,x', 'dy': '$%02x,y', 'd_': '($%02x)', 'dx_': '($%02x,x)',
       'd_y': '($%02x),y', 'dl': '[$%02x]', 'dly': '[$%02x],y', 'sr': '$%02x,s', 'sry': '($%02x,s),y', 'a': '$%04x', 'ax': '$%04x,x',
       'ay': '$%04x,y', 'a_': '($%04x)', 'ax_': '($%04x,x)', 'a_l': '[$%04x]', 'al': '$%06x', 'alx': '$%06x,x'}
LEN = {'': 0, 'A': 0, 'i8': 1, 'd': 1, 'dx': 1, 'dy': 1, 'd_': 1, 'dx_': 1, 'd_y': 1, 'dl': 1, 'dly': 1, 'sr': 1, 'sry': 1, 'a': 2,
       'ax': 2, 'ay': 2, 'a_': 2, 'ax_': 2, 'a_l': 2, 'al': 3, 'alx': 3, 'r': 1, 'rl': 2, 'mv': 2}

def off(addr):
    return addr & 0x3fffff

def dis(rom, addr, count=40, m=0, x=0, stop_rt=False):
    out = []
    for _ in range(count):
        o = off(addr)
        op = rom[o]
        mn, mode = OPS[op]
        if mode == 'im': n = 1 if m else 2
        elif mode == 'ix': n = 1 if x else 2
        else: n = LEN[mode]
        v = int.from_bytes(rom[o + 1:o + 1 + n], 'little') if n else 0
        if mode in ('im', 'ix'): arg = ('#$%02x' if n == 1 else '#$%04x') % v
        elif mode == 'r': arg = '$%06x' % ((addr & 0xff0000) | ((addr + 2 + (v - 256 if v > 127 else v)) & 0xffff))
        elif mode == 'rl': arg = '$%06x' % ((addr & 0xff0000) | ((addr + 3 + (v - 65536 if v > 32767 else v)) & 0xffff))
        elif mode == 'mv': arg = '$%02x,$%02x' % (v >> 8, v & 0xff)
        else: arg = FMT[mode] % v if '%' in FMT[mode] else FMT[mode]
        out.append('%06x  %-9s %s %s' % (addr, rom[o:o + 1 + n].hex(), mn, arg))
        if mn == 'REP': m, x = (0 if v & 0x20 else m), (0 if v & 0x10 else x)
        if mn == 'SEP': m, x = (1 if v & 0x20 else m), (1 if v & 0x10 else x)
        addr += 1 + n
        if stop_rt and mn in ('RTS', 'RTL', 'RTI'): break
    return out

if __name__ == '__main__':
    rom = open(sys.argv[1], 'rb').read()
    a = int(sys.argv[2], 16)
    c = int(sys.argv[3]) if len(sys.argv) > 3 else 40
    m = int(sys.argv[4]) if len(sys.argv) > 4 else 0
    x = int(sys.argv[5]) if len(sys.argv) > 5 else 0
    print('\n'.join(dis(rom, a, c, m, x)))
