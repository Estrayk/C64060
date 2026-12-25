# writes vlut.asm: a line of characters without sprites, with a table that has
# the colours of the background in it. Two cells at a time, so that one works
# while the data of the other arrives
H='''; vlut.asm - lines of characters, made by vlut.py
;
; void v_lutX(struct vlut *): X = N, S: to a line in memory; C, T: straight to
; the copy of the screen, looking for what is different. S and T: with scroll
; cells: character * 8, table, colour (12 bytes). table: for each byte of the
; font its pixels in the colours of the background, and where the colour goes
	xdef	_v_lutN
	xdef	_v_lutS
	xdef	_v_lutC
	xdef	_v_lutT
	xdef	_v_flatch
	section	code,code
; struct: cells, font, dst, changed (word), scroll in bits, bg0
bits:	dc.w	0
	dc.w	1,1,2,2,4,4,8,8,16,16,32,32,64,64,128,128,256,256,512,512
; void v_flatch(scr, col, cells, rep, lut, multicolour)
	cnop	0,16
_v_flatch:
	movem.l	d2-d6/a2-a5,-(sp)
	movem.l	40(sp),a0-a4
	move.l	60(sp),d5
	moveq	#39,d4
	moveq	#0,d0
	moveq	#0,d1
	lea	2048(a4),a5
fl1:	move.b	(a0)+,d0
	move.b	(a1)+,d1
	move.l	d0,d2
	move.l	a4,d3
	lsl.l	#3,d2
	tst.l	d5
	beq.b	fl2
	btst	#3,d1
	beq.b	fl2
	move.l	a5,d3
	and.l	#7,d1
fl2:	move.l	d2,(a2)+
	move.l	(a3,d1.l*4),d6
	move.l	d3,(a2)+
	subq.l	#1,d4
	move.l	d6,(a2)+
	tst.l	d4
	bpl.b	fl1
	movem.l	(sp)+,d2-d6/a2-a5
	rts
'''
O=[H]
def emit(n,scroll,comp):
    s='\n\tcnop\t0,16\n_v_lut%s:\n\tmovem.l\td2-d7/a2-a6,-(sp)\n\tmove.l\t48(sp),a4\n\tmovem.l\t(a4),a0/a1/a3/a6\n\tmoveq\t#0,d2\n\tmoveq\t#0,d4\n\tmoveq\t#20,d6\n'%n
    if scroll: s+='\tmove.l\t16(a4),a5\t\t; bits to the right\n\tmoveq\t#32,d5\n\tsub.l\ta5,d5\n\tmove.l\t20(a4),d1\n\tlsl.l\td5,d1\n\tmove.l\td1,a4\t\t\t; what comes from the cell before\n'
    s+='\tmove.l\t(a0)+,d0\n\tcnop\t0,8\nl%s:\tmove.l\t(a0)+,a2\n'%n
    def cell(r,last):
        # d0 = character of this cell, a2 = its table
        t='\tmove.b\t(a1,d0.l),d2\n\tmove.l\t(a0)+,d3\n\tmove.l\t(a2,d2.l*8),d7\n\tmove.l\t(a0)+,d0\n\tand.l\t4(a2,d2.l*8),d3\n'
        if not last: t+='\tmove.l\t(a0)+,a2\n'
        t+='\tor.l\td3,d7\n'
        if scroll: t+='\tmove.l\ta5,d3\n\tmove.l\td7,d1\n\tlsr.l\td3,d7\n\tlsl.l\td5,d1\n\tmove.l\ta4,d3\n\tor.l\td3,d7\n\tmove.l\td1,a4\n'
        if comp: t+='\tcmp.l\t(a3)+,d7\n\tbne.w\td%s%s\nr%s%s:\n'%(n,r,n,r)
        else: t+='\tmove.l\td7,(a3)+\n'
        return t
    s+=cell('a',0)+cell('b',1)
    s+='\tsubq.l\t#1,d6\n\tbne.w\tl%s\n\tmovem.l\t(sp)+,d2-d7/a2-a6\n\trts\n'%n
    if comp:
        for r in 'ab': s+='d%s%s:\tmove.l\td7,-4(a3)\n\tmove.w\t(bits,pc,d6.l*2),d3\n\tor.w\td3,(a6)\n\tbra.w\tr%s%s\n'%(n,r,n,r)
    O.append(s)
for n,s,c in (('N',0,0),('S',1,0),('C',0,1),('T',1,1)): emit(n,s,c)
open('vlut.asm','w').write(''.join(O)+'\tend\n')
