#!/usr/bin/env python3
"""MIPS (R3000) disassembler for the PS1 executable, with names from the decomp's symbols.txt."""
uso: psxdis.py SLUS_010.32 symbols.txt NOME_OU_ENDERECO [NOME...]
     psxdis.py SLUS_010.32 symbols.txt --range 0x8009... 0x8009...
"""
import sys, struct, re
R=['zero','at','v0','v1','a0','a1','a2','a3','t0','t1','t2','t3','t4','t5','t6','t7','s0','s1','s2','s3','s4','s5','s6','s7','t8','t9','k0','k1','gp','sp','fp','ra']
SP={0:'sll',2:'srl',3:'sra',4:'sllv',6:'srlv',7:'srav',8:'jr',9:'jalr',12:'syscall',13:'break',16:'mfhi',17:'mthi',18:'mflo',19:'mtlo',24:'mult',25:'multu',26:'div',27:'divu',32:'add',33:'addu',34:'sub',35:'subu',36:'and',37:'or',38:'xor',39:'nor',42:'slt',43:'sltu'}
OP={4:'beq',5:'bne',6:'blez',7:'bgtz',8:'addi',9:'addiu',10:'slti',11:'sltiu',12:'andi',13:'ori',14:'xori',15:'lui',32:'lb',33:'lh',34:'lwl',35:'lw',36:'lbu',37:'lhu',38:'lwr',40:'sb',41:'sh',42:'swl',43:'sw',46:'swr',50:'lwc2',58:'swc2'}
GTE={0x01:'RTPS',0x06:'NCLIP',0x0C:'OP',0x10:'DPCS',0x11:'INTPL',0x12:'MVMVA',0x13:'NCDS',0x14:'CDP',0x16:'NCDT',0x1B:'NCCS',0x1C:'CC',0x1E:'NCS',0x20:'NCT',0x28:'SQR',0x29:'DCPL',0x2A:'DPCT',0x2D:'AVSZ3',0x2E:'AVSZ4',0x30:'RTPT',0x3D:'GPF',0x3E:'GPL',0x3F:'NCCT'}
GD=['VXY0','VZ0','VXY1','VZ1','VXY2','VZ2','RGBC','OTZ','IR0','IR1','IR2','IR3','SXY0','SXY1','SXY2','SXYP','SZ0','SZ1','SZ2','SZ3','RGB0','RGB1','RGB2','RES1','MAC0','MAC1','MAC2','MAC3','IRGB','ORGB','LZCS','LZCR']
GC=['R11R12','R13R21','R22R23','R31R32','R33','TRX','TRY','TRZ','L11L12','L13L21','L22L23','L31L32','L33','RBK','GBK','BBK','LR1LR2','LR3LG1','LG2LG3','LB1LB2','LB3','RFC','GFC','BFC','OFX','OFY','H','DQA','DQB','ZSF3','ZSF4','FLAG']
def s16(x): return x-65536 if x&0x8000 else x
syms={}; names={}
def load_syms(p):
    for l in open(p):
        m=re.match(r'\s*([A-Za-z_][A-Za-z0-9_]*)\s*=\s*(0x[0-9A-Fa-f]+)',l)
        if m: a=int(m.group(2),16); syms.setdefault(a,m.group(1)); names[m.group(1)]=a
def lab(a): return syms.get(a,'%08X'%a)
def dis(a,w):
    op=w>>26;rs=(w>>21)&31;rt=(w>>16)&31;rd=(w>>11)&31;sh=(w>>6)&31;fn=w&63;imm=w&0xffff
    if w==0: return 'nop'
    if op==0:
        n=SP.get(fn,'?sp%d'%fn)
        if fn<4: return '%s %s,%s,%d'%(n,R[rd],R[rt],sh)
        if fn<8: return '%s %s,%s,%s'%(n,R[rd],R[rt],R[rs])
        if fn==8: return 'jr %s'%R[rs]
        if fn==9: return 'jalr %s,%s'%(R[rd],R[rs])
        if fn in(16,18): return '%s %s'%(n,R[rd])
        if fn in(17,19): return '%s %s'%(n,R[rs])
        if fn in(24,25,26,27): return '%s %s,%s'%(n,R[rs],R[rt])
        if fn in (12,13): return n
        return '%s %s,%s,%s'%(n,R[rd],R[rs],R[rt])
    if op==1: return '%s %s,%s'%(['bltz','bgez'][rt&1]+('al' if rt&16 else ''),R[rs],lab(a+4+(s16(imm)<<2)))
    if op in(2,3): return '%s %s'%('j' if op==2 else 'jal',lab((a&0xF0000000)|((w&0x3ffffff)<<2)))
    if op==16: return 'cop0 %08X'%w
    if op==18:
        if w&(1<<25):
            c=w&0x1ffffff; f=c&63
            return 'GTE %s sf=%d mx=%d v=%d cv=%d lm=%d (%07X)'%(GTE.get(f,'?%X'%f),(c>>19)&1,(c>>17)&3,(c>>15)&3,(c>>13)&3,(c>>10)&1,c)
        k={0:'mfc2',2:'cfc2',4:'mtc2',6:'ctc2'}.get(rs,'cop2?')
        rn=(GC if k in('cfc2','ctc2') else GD)[rd]
        return '%s %s,%s'%(k,R[rt],rn)
    n=OP.get(op,'?op%d'%op)
    if op in(4,5): return '%s %s,%s,%s'%(n,R[rs],R[rt],lab(a+4+(s16(imm)<<2)))
    if op in(6,7): return '%s %s,%s'%(n,R[rs],lab(a+4+(s16(imm)<<2)))
    if op==15: return 'lui %s,0x%04X'%(R[rt],imm)
    if op>=32:
        reg=GD[rt] if op in(50,58) else R[rt]
        return '%s %s,%d(%s)'%(n,reg,s16(imm),R[rs])
    if op in(12,13,14): return '%s %s,%s,0x%X'%(n,R[rt],R[rs],imm)
    return '%s %s,%s,%d'%(n,R[rt],R[rs],s16(imm))
def main():
    exe=open(sys.argv[1],'rb').read(); load_syms(sys.argv[2])
    load=struct.unpack_from('<I',exe,0x18)[0]
    def word(a): return struct.unpack_from('<I',exe,0x800+a-load)[0]
    sorted_addrs=sorted(syms)
    def end_of(a):
        for x in sorted_addrs:
            if x>a: return x
        return a+0x400
    args=sys.argv[3:]
    ranges=[]
    if args and args[0]=='--range': ranges=[(int(args[1],16),int(args[2],16))]
    else:
        for n in args:
            a=names[n] if n in names else int(n,16)
            ranges.append((a,end_of(a)))
    for a0,a1 in ranges:
        a=a0
        hi={}
        while a<a1:
            if a in syms: print('\n%s:'%syms[a]); hi={}
            w=word(a); txt=dis(a,w)
            op=w>>26; rs=(w>>21)&31; rt=(w>>16)&31
            note=''
            if op==15: hi[rt]=(w&0xffff)<<16
            elif op in (9,32,33,34,35,36,37,38,40,41,42,43,46,50,58) and rs in hi:
                full=(hi[rs]+s16(w&0xffff))&0xffffffff
                best=max([x for x in sorted_addrs if x<=full] or [0])
                if best and full-best<0x400: note='   ; %s%s'%(syms[best], '+0x%X'%(full-best) if full!=best else '')
                else: note='   ; 0x%08X'%full
                if op==9: hi[rt]=full
                elif op in (32,33,34,35,36,37,38) : hi.pop(rt,None)
            elif op in (8,9,10,11,12,13,14,32,33,34,35,36,37,38): hi.pop(rt,None)
            elif op==0 and (w&63) not in (8,24,25,26,27): hi.pop((w>>11)&31,None)
            if op in (2,3) or (op==0 and (w&63) in (8,9)): hi={}
            print('  %08X  %s%s'%(a,txt,note)); a+=4
main()
