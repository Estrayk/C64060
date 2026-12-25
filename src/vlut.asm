; vlut.asm - lines of characters, made by vlut.py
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

	cnop	0,16
_v_lutN:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	48(sp),a4
	movem.l	(a4),a0/a1/a3/a6
	moveq	#0,d2
	moveq	#0,d4
	moveq	#20,d6
	move.l	(a0)+,d0
	cnop	0,8
lN:	move.l	(a0)+,a2
	move.b	(a1,d0.l),d2
	move.l	(a0)+,d3
	move.l	(a2,d2.l*8),d7
	move.l	(a0)+,d0
	and.l	4(a2,d2.l*8),d3
	move.l	(a0)+,a2
	or.l	d3,d7
	move.l	d7,(a3)+
	move.b	(a1,d0.l),d2
	move.l	(a0)+,d3
	move.l	(a2,d2.l*8),d7
	move.l	(a0)+,d0
	and.l	4(a2,d2.l*8),d3
	or.l	d3,d7
	move.l	d7,(a3)+
	subq.l	#1,d6
	bne.w	lN
	movem.l	(sp)+,d2-d7/a2-a6
	rts

	cnop	0,16
_v_lutS:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	48(sp),a4
	movem.l	(a4),a0/a1/a3/a6
	moveq	#0,d2
	moveq	#0,d4
	moveq	#20,d6
	move.l	16(a4),a5		; bits to the right
	moveq	#32,d5
	sub.l	a5,d5
	move.l	20(a4),d1
	lsl.l	d5,d1
	move.l	d1,a4			; what comes from the cell before
	move.l	(a0)+,d0
	cnop	0,8
lS:	move.l	(a0)+,a2
	move.b	(a1,d0.l),d2
	move.l	(a0)+,d3
	move.l	(a2,d2.l*8),d7
	move.l	(a0)+,d0
	and.l	4(a2,d2.l*8),d3
	move.l	(a0)+,a2
	or.l	d3,d7
	move.l	a5,d3
	move.l	d7,d1
	lsr.l	d3,d7
	lsl.l	d5,d1
	move.l	a4,d3
	or.l	d3,d7
	move.l	d1,a4
	move.l	d7,(a3)+
	move.b	(a1,d0.l),d2
	move.l	(a0)+,d3
	move.l	(a2,d2.l*8),d7
	move.l	(a0)+,d0
	and.l	4(a2,d2.l*8),d3
	or.l	d3,d7
	move.l	a5,d3
	move.l	d7,d1
	lsr.l	d3,d7
	lsl.l	d5,d1
	move.l	a4,d3
	or.l	d3,d7
	move.l	d1,a4
	move.l	d7,(a3)+
	subq.l	#1,d6
	bne.w	lS
	movem.l	(sp)+,d2-d7/a2-a6
	rts

	cnop	0,16
_v_lutC:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	48(sp),a4
	movem.l	(a4),a0/a1/a3/a6
	moveq	#0,d2
	moveq	#0,d4
	moveq	#20,d6
	move.l	(a0)+,d0
	cnop	0,8
lC:	move.l	(a0)+,a2
	move.b	(a1,d0.l),d2
	move.l	(a0)+,d3
	move.l	(a2,d2.l*8),d7
	move.l	(a0)+,d0
	and.l	4(a2,d2.l*8),d3
	move.l	(a0)+,a2
	or.l	d3,d7
	cmp.l	(a3)+,d7
	bne.w	dCa
rCa:
	move.b	(a1,d0.l),d2
	move.l	(a0)+,d3
	move.l	(a2,d2.l*8),d7
	move.l	(a0)+,d0
	and.l	4(a2,d2.l*8),d3
	or.l	d3,d7
	cmp.l	(a3)+,d7
	bne.w	dCb
rCb:
	subq.l	#1,d6
	bne.w	lC
	movem.l	(sp)+,d2-d7/a2-a6
	rts
dCa:	move.l	d7,-4(a3)
	move.w	(bits,pc,d6.l*2),d3
	or.w	d3,(a6)
	bra.w	rCa
dCb:	move.l	d7,-4(a3)
	move.w	(bits,pc,d6.l*2),d3
	or.w	d3,(a6)
	bra.w	rCb

	cnop	0,16
_v_lutT:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	48(sp),a4
	movem.l	(a4),a0/a1/a3/a6
	moveq	#0,d2
	moveq	#0,d4
	moveq	#20,d6
	move.l	16(a4),a5		; bits to the right
	moveq	#32,d5
	sub.l	a5,d5
	move.l	20(a4),d1
	lsl.l	d5,d1
	move.l	d1,a4			; what comes from the cell before
	move.l	(a0)+,d0
	cnop	0,8
lT:	move.l	(a0)+,a2
	move.b	(a1,d0.l),d2
	move.l	(a0)+,d3
	move.l	(a2,d2.l*8),d7
	move.l	(a0)+,d0
	and.l	4(a2,d2.l*8),d3
	move.l	(a0)+,a2
	or.l	d3,d7
	move.l	a5,d3
	move.l	d7,d1
	lsr.l	d3,d7
	lsl.l	d5,d1
	move.l	a4,d3
	or.l	d3,d7
	move.l	d1,a4
	cmp.l	(a3)+,d7
	bne.w	dTa
rTa:
	move.b	(a1,d0.l),d2
	move.l	(a0)+,d3
	move.l	(a2,d2.l*8),d7
	move.l	(a0)+,d0
	and.l	4(a2,d2.l*8),d3
	or.l	d3,d7
	move.l	a5,d3
	move.l	d7,d1
	lsr.l	d3,d7
	lsl.l	d5,d1
	move.l	a4,d3
	or.l	d3,d7
	move.l	d1,a4
	cmp.l	(a3)+,d7
	bne.w	dTb
rTb:
	subq.l	#1,d6
	bne.w	lT
	movem.l	(sp)+,d2-d7/a2-a6
	rts
dTa:	move.l	d7,-4(a3)
	move.w	(bits,pc,d6.l*2),d3
	or.w	d3,(a6)
	bra.w	rTa
dTb:	move.l	d7,-4(a3)
	move.w	(bits,pc,d6.l*2),d3
	or.w	d3,(a6)
	bra.w	rTb
	end
