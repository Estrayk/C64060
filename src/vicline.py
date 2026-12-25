# writes vicline.asm: the loops for each graphics mode, with and without scroll
H='''; vicline.asm - one VIC-II line, exact to the cycle, for the 68060. Made by gen.py
;
; Between two writes to the VIC nothing changes, so the line is drawn in runs:
; each run is a tight loop for one graphics mode, and only the ends of the runs
; look at the log of writes. Pixels are packed two to a byte: 8 are one long.
;
; What the VIC reads in a bad line is kept in 40 cells of 16 bytes, one line of
; the data cache each: colour of the high nibble, of the low one and of the
; colour RAM, all as 8 pixels, then the character * 8 and its table (words).
	xdef	_v_line
	xdef	_v_latch
	xdef	_v_modes
LOG	equ	0
LOGEND	equ	4
DST	equ	8
FONT	equ	12
BMP	equ	16
LAT	equ	20
FGM	equ	24
TAB	equ	28
BORD	equ	32
BG0	equ	36
BG1	equ	40
BG2	equ	44
BG3	equ	48
XB	equ	52
XS	equ	56
END	equ	60
CYCN	equ	64
MODE	equ	68
R11	equ	72
R16	equ	73
REP	equ	76
RUN	equ	80
PREV	equ	84
PTRS	equ	88
	section	code,code

; void v_latch(const u8 *scr, const u8 *col, u32 *cells, const u32 *rep)
	cnop	0,16
_v_latch:
	movem.l	d2-d5/a2-a3,-(sp)
	movem.l	28(sp),a0-a3
	moveq	#39,d5
	moveq	#0,d0
	moveq	#0,d1
	moveq	#15,d4
la1:	move.b	(a0)+,d0
	move.l	d0,d2
	move.b	(a1)+,d1
	lsr.l	#4,d2
	move.l	d0,d3
	and.l	d4,d3
	move.l	(a3,d2.l*4),(a2)+
	move.l	(a3,d3.l*4),(a2)+
	lsl.l	#3,d0
	move.l	(a3,d1.l*4),d2
	lsl.l	#5,d1
	move.l	d2,(a2)+
	move.w	d0,(a2)+
	and.w	#$100,d1
	move.w	d1,(a2)+
	moveq	#0,d0
	moveq	#0,d1
	subq.l	#1,d5
	bpl.b	la1
	movem.l	(sp)+,d2-d5/a2-a3
	rts

; void v_modes(struct vline *): after changing the registers by hand
_v_modes:
	move.l	a6,-(sp)
	move.l	8(sp),a6
	bsr.w	setmode
	move.l	(sp)+,a6
	rts

setmode:
	moveq	#7,d1
	and.b	R16(a6),d1
	moveq	#0,d0
	btst	#6,R11(a6)
	beq.b	sm1
	moveq	#4,d0
sm1:	btst	#5,R11(a6)
	beq.b	sm2
	addq.l	#2,d0
sm2:	btst	#4,R16(a6)
	beq.b	sm3
	addq.l	#1,d0
sm3:	lsl.l	#2,d1
	move.l	d1,XS(a6)
	move.l	(modes,pc,d0.l*4),MODE(a6)
	move.l	BG2(a6),d0
	move.l	BG0(a6),d1
	eor.l	d1,d0
	move.l	d0,XB(a6)
	rts
	cnop	0,4
modes:	dc.l	txt,mct,bmh,bmm,ecm,bad,bad,bad

; void v_line(struct vline *)
	cnop	0,16
_v_line:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	48(sp),a6
	move.l	LAT(a6),a0
	move.l	FONT(a6),a1
	move.l	TAB(a6),a2
	move.l	DST(a6),a3
	move.l	FGM(a6),a5
	moveq	#0,d5
	moveq	#12,d7
; d7 = cycle. Apply the writes up to it, and find how far to go
vl:	move.l	LOG(a6),a4
vl0:	moveq	#63,d1
	cmp.l	LOGEND(a6),a4
	bcc.w	vl2
	move.w	(a4)+,d1
	cmp.l	d7,d1
	bgt.w	vl1
	moveq	#0,d0
	move.w	(a4)+,d0		; register << 8 | value
	move.l	d0,d2
	lsr.l	#8,d0
	and.l	#63,d0
	sub.l	#$11,d0
	bmi.b	vl0
	moveq	#$14,d1
	cmp.l	d1,d0
	bcc.b	vl0
	moveq	#0,d1
	move.w	(regs,pc,d0.l*2),d1
	beq.b	vl0
	cmp.l	#2,d1
	bls.b	vl3
	cmp.l	#3,d1
	beq.b	vl4
	and.l	#15,d2
	move.l	a4,LOG(a6)
	move.l	REP(a6),a4		; a colour
	move.l	(a4,d2.l*4),(a6,d1.l)
	cmp.l	#BORD,d1
	beq.b	vl
	move.l	BG2(a6),d0
	move.l	BG0(a6),d1
	eor.l	d1,d0
	move.l	d0,XB(a6)
	bra.b	vl
vl4:	move.l	a4,LOG(a6)		; other memory for the characters or the bitmap
	move.l	PTRS(a6),a4
	move.l	(a4)+,a1
	move.l	a1,FONT(a6)
	move.l	(a4)+,BMP(a6)
	move.l	a4,PTRS(a6)
	bra.w	vl
vl3:	move.b	d2,(R11-1,a6,d1.l)
	move.l	a4,LOG(a6)
	bsr.w	setmode
	bra.w	vl
	cnop	0,4
regs:	dc.w	1,3,0,0,0,2,0,0,0,0,0,0,0,0,0,BORD,BG0,BG1,BG2,BG3
vl1:	subq.l	#2,a4
vl2:	move.l	a4,LOG(a6)
	moveq	#16,d0
	cmp.l	d0,d7
	bcs.b	bo
	moveq	#56,d0
	cmp.l	d0,d7
	bcs.b	win
	moveq	#60,d0
	cmp.l	d0,d7
	bcs.b	bo
	moveq	#127,d7			; the rest of the writes; the last may be late
	cmp.l	LOGEND(a6),a4
	bcs.w	vl0
	movem.l	(sp)+,d2-d7/a2-a6
	rts
bo:	cmp.l	d1,d0
	bls.b	bo1
	move.l	d1,d0
bo1:	move.l	BORD(a6),d1
bo2:	move.l	d1,(a3)+
	addq.l	#1,d7
	cmp.l	d0,d7
	bcs.b	bo2
	move.l	BG0(a6),d5
	bra.w	vl
win:	cmp.l	d1,d0
	bls.b	wi1
	move.l	d1,d0
wi1:	move.l	d0,CYCN(a6)
	sub.l	d7,d0
	move.l	a0,d1
	sub.l	LAT(a6),d1
	lsl.l	#4,d0
	lsr.l	#1,d1
	add.l	a0,d0
	move.l	MODE(a6),a4
	move.l	d0,END(a6)
	move.l	a3,RUN(a6)
	move.l	BG0(a6),d4
	moveq	#0,d3
	moveq	#0,d2
	moveq	#0,d0
	jmp	(a4)			; the loop of the mode
'''
O=[H]
def loop(name,pre,body,post=''):
    O.append('\n\tcnop\t0,16\n%s:\n%s\tcnop\t0,8\n%sl:\n%s\tcmp.l\td1,a0\n\tbcs.b\t%sl\n%s\tbra.w\twend\n'%(name,pre,name,body,name,post))
def pair(name,pre,p2,p1):
    """two cells at a time: while the data of one arrives, the other one works"""
    O.append('''
	cnop	0,16
%(n)s:
%(pre)s	move.l	a0,d0
	moveq	#32,d1
	add.l	d1,d0
	cmp.l	END(a6),d0
	bhi.b	%(n)ss
	moveq	#0,d0
	cnop	0,8
%(n)sl:
%(p2)s	bls.b	%(n)sl
%(n)ss:	cmp.l	END(a6),a0
	bcc.w	wend
	moveq	#0,d0
%(p1)s	bra.w	wend
'''%dict(n=name,pre=pre,p2=p2,p1=p1))
BM='	move.l	BMP(a6),a4\n	add.l	d1,a4\n'
pair('txt','	moveq	#-32,d1\n	add.l	END(a6),d1\n	move.l	d1,a4\n','''	move.w	12(a0),d0
	move.l	8(a0),d1
	move.w	28(a0),d7
	move.l	24(a0),d6
	move.b	(a1,d0.w),d2
	eor.l	d4,d1
	move.b	(a1,d7.w),d3
	eor.l	d4,d6
	lea	32(a0),a0
	move.l	(a2,d2.l*8),d0
	move.l	(a2,d3.l*8),d7
	and.l	d0,d1
	move.l	d0,(a5)+
	and.l	d7,d6
	move.l	d7,(a5)+
	eor.l	d4,d1
	move.l	d1,(a3)+
	eor.l	d4,d6
	move.l	d6,(a3)+
	cmp.l	a4,a0
''','''	move.w	12(a0),d0
	move.l	8(a0),d1
	move.b	(a1,d0.w),d2
	eor.l	d4,d1
	lea	16(a0),a0
	move.l	(a2,d2.l*8),d0
	and.l	d0,d1
	move.l	d0,(a5)+
	eor.l	d4,d1
	move.l	d1,(a3)+
''')
pair('bmh',BM,'''	move.b	(a4),d2
	move.l	(a0),d1
	move.b	8(a4),d3
	move.l	4(a0),d7
	lea	16(a4),a4
	move.l	(a2,d2.l*8),d0
	eor.l	d7,d1
	move.l	16(a0),d6
	and.l	d0,d1
	move.l	d0,(a5)+
	eor.l	d7,d1
	move.l	20(a0),d7
	eor.l	d7,d6
	move.l	(a2,d3.l*8),d0
	lea	32(a0),a0
	move.l	d1,(a3)+
	and.l	d0,d6
	move.l	d0,(a5)+
	eor.l	d7,d6
	move.l	a0,d0
	add.l	#32,d0
	move.l	d6,(a3)+
	cmp.l	END(a6),d0
''','''	move.b	(a4),d2
	move.l	(a0),d1
	move.l	4(a0),d7
	eor.l	d7,d1
	lea	16(a0),a0
	move.l	(a2,d2.l*8),d0
	and.l	d0,d1
	move.l	d0,(a5)+
	eor.l	d7,d1
	move.l	d1,(a3)+
''')
# multicolour: H = high bit of each pair, L = low bit
loop('mct','	move.l	XB(a6),d3\n	move.l	BG1(a6),d6\n	move.w	12(a0),a4\n	move.l	END(a6),d1\n','''	move.w	14(a0),d2
	move.l	8(a0),d7
	move.b	(a1,a4.l),d2
	and.l	#$77777777,d7
	move.w	28(a0),a4
	eor.l	d6,d7
	lea	16(a0),a0
	move.l	(a2,d2.l*8),d0
	and.l	d0,d7
	move.l	d0,(a5)+
	and.l	d3,d0
	eor.l	d6,d7
	eor.l	d4,d0
	eor.l	d0,d7
	and.l	4(a2,d2.l*8),d7
	eor.l	d0,d7
	move.l	d7,(a3)+
''')
loop('bmm',BM+'	lea	2048(a2),a1\n	move.l	END(a6),d1\n','''	move.b	(a4),d2
	move.l	(a0),d6
	addq.l	#8,a4
	move.l	8(a0),d7
	move.l	4(a0),d3
	eor.l	d6,d7
	move.l	(a1,d2.l*8),d0
	eor.l	d4,d3
	and.l	d0,d7
	move.l	d0,(a5)+
	and.l	d0,d3
	eor.l	d6,d7
	eor.l	d4,d3
	eor.l	d3,d7
	lea	16(a0),a0
	and.l	4(a1,d2.l*8),d7
	eor.l	d3,d7
	move.l	d7,(a3)+
''','	move.l	FONT(a6),a1\n')
loop('ecm','	lea	BG0(a6),a4\n	move.l	END(a6),d1\n','''	moveq	#0,d0
	move.w	12(a0),d0
	move.l	8(a0),d6
	move.l	d0,d7
	and.l	#$1f8,d0
	lsr.l	#8,d7
	lsr.l	#1,d7
	move.b	(a1,d0.l),d2
	move.l	(a4,d7.l*4),d7
	lea	16(a0),a0
	eor.l	d7,d6
	move.l	(a2,d2.l*8),d0
	and.l	d0,d6
	move.l	d0,(a5)+
	eor.l	d7,d6
	move.l	d6,(a3)+
''')
loop('bad','	move.l	END(a6),d1\n','''	clr.l	(a5)+
	lea	16(a0),a0
	clr.l	(a3)+
''')
O.append('''
; The end of a run. Fine scroll moves its cells to the right afterwards
	cnop	0,16
wend:	move.l	XS(a6),d6
	bne.b	wshift
	move.l	-4(a3),d5
	move.l	CYCN(a6),d7
	bra.w	vl
wshift:	moveq	#32,d3
	move.l	RUN(a6),a4
	sub.l	d6,d3
	move.l	-4(a3),d2		; what the next run starts with
	lsl.l	d3,d5
	move.l	d2,PREV(a6)
	move.l	a3,d7
	sub.l	a4,d7
	lsr.l	#3,d7			; pairs; carry: an odd one
	bcc.b	ws2
	move.l	(a4),d0
	move.l	d0,d2
	lsr.l	d6,d0
	or.l	d5,d0
	lsl.l	d3,d2
	move.l	d0,(a4)+
	move.l	d2,d5
	tst.l	d7
ws2:	beq.b	ws9
ws1:	move.l	(a4),d0
	move.l	4(a4),d1
	move.l	d0,d2
	lsr.l	d6,d0
	or.l	d5,d0
	lsl.l	d3,d2
	move.l	d1,d5
	lsr.l	d6,d1
	move.l	d0,(a4)+
	or.l	d2,d1
	lsl.l	d3,d5
	move.l	d1,(a4)+
	subq.l	#1,d7
	bne.b	ws1
ws9:	move.l	PREV(a6),d5
	move.l	CYCN(a6),d7
	bra.w	vl
''')
open('vicline.asm','w').write(''.join(O))
