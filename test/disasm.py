import sys
ops={}
t="""BRK:00 ORAix:01 ORAz:05 ASLz:06 PHP:08 ORA#:09 ASL:0a ORAa:0d ASLa:0e BPLr:10 ORAiy:11 ORAzx:15 ASLzx:16 CLC:18 ORAay:19 ORAax:1d ASLax:1e JSRa:20 ANDix:21 BITz:24 ANDz:25 ROLz:26 PLP:28 AND#:29 ROL:2a BITa:2c ANDa:2d ROLa:2e BMIr:30 ANDiy:31 ANDzx:35 ROLzx:36 SEC:38 ANDay:39 ANDax:3d ROLax:3e RTI:40 EORix:41 EORz:45 LSRz:46 PHA:48 EOR#:49 LSR:4a JMPa:4c EORa:4d LSRa:4e BVCr:50 EORiy:51 EORzx:55 LSRzx:56 CLI:58 EORay:59 EORax:5d LSRax:5e RTS:60 ADCix:61 ADCz:65 RORz:66 PLA:68 ADC#:69 ROR:6a JMPi:6c ADCa:6d RORa:6e BVSr:70 ADCiy:71 ADCzx:75 RORzx:76 SEI:78 ADCay:79 ADCax:7d RORax:7e STAix:81 STYz:84 STAz:85 STXz:86 DEY:88 TXA:8a STYa:8c STAa:8d STXa:8e BCCr:90 STAiy:91 STYzx:94 STAzx:95 STXzy:96 TYA:98 STAay:99 TXS:9a STAax:9d LDY#:a0 LDAix:a1 LDX#:a2 LDYz:a4 LDAz:a5 LDXz:a6 TAY:a8 LDA#:a9 TAX:aa LDYa:ac LDAa:ad LDXa:ae BCSr:b0 LDAiy:b1 LDYzx:b4 LDAzx:b5 LDXzy:b6 CLV:b8 LDAay:b9 TSX:ba LDYax:bc LDAax:bd LDXay:be CPY#:c0 CMPix:c1 CPYz:c4 CMPz:c5 DECz:c6 INY:c8 CMP#:c9 DEX:ca CPYa:cc CMPa:cd DECa:ce BNEr:d0 CMPiy:d1 CMPzx:d5 DECzx:d6 CLD:d8 CMPay:d9 CMPax:dd DECax:de CPX#:e0 SBCix:e1 CPXz:e4 SBCz:e5 INCz:e6 INX:e8 SBC#:e9 NOP:ea CPXa:ec SBCa:ed INCa:ee BEQr:f0 SBCiy:f1 SBCzx:f5 INCzx:f6 SED:f8 SBCay:f9 SBCax:fd INCax:fe"""
for w in t.split(): n,h=w.split(':'); ops[int(h,16)]=(n[:3],n[3:])
L={'':1,'#':2,'z':2,'zx':2,'zy':2,'ix':2,'iy':2,'r':2,'a':3,'ax':3,'ay':3,'i':3}
m=open(sys.argv[1],'rb').read(); p=int(sys.argv[2],16); e=int(sys.argv[3],16)
while p<e:
    n,a=ops.get(m[p],('???','')); l=L[a]; v=m[p+1] if l==2 else m[p+1]|m[p+2]<<8 if l==3 else 0
    if a=='r': v=(p+2+(v^128)-128)&65535
    print('%04x %-9s %s %s'%(p,m[p:p+l].hex(),n,{'':'','#':'#$%02x'%v,'z':'$%02x'%v,'zx':'$%02x,x'%v,'zy':'$%02x,y'%v,'ix':'($%02x,x)'%v,'iy':'($%02x),y'%v,'i':'($%04x)'%v,'r':'$%04x'%v,'a':'$%04x'%v,'ax':'$%04x,x'%v,'ay':'$%04x,y'%v}[a])); p+=l
