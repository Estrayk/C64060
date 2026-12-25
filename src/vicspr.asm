; vicspr.asm - one line of one sprite. Made by gens.py
; void v_sprite(struct vspr *)
; table: for each byte the masks of colours 1, 2, 3 and of all of them
	xdef	_v_sprite
LIN	equ	0
FG	equ	4
SPM	equ	8
DAT	equ	12
STAB	equ	16
SX	equ	20
C1	equ	24
C2	equ	28
C3	equ	32
PRI	equ	36
FGC	equ	40
SPC	equ	44
	section	code,code
	cnop	0,16
_v_sprite:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	48(sp),a6
	move.l	SX(a6),d0
	moveq	#7,d6
	and.l	d0,d6
	lsr.l	#3,d0
	lsl.l	#2,d6			; bits to the right
	lsl.l	#2,d0
	moveq	#32,d3
	movem.l	(a6),a0-a4
	sub.l	d6,d3
	add.l	d0,a0
	add.l	d0,a1
	add.l	d0,a2
	moveq	#0,d4
	moveq	#0,d5
	moveq	#0,d2
	move.b	(a3)+,d2
	beq.w	se1
sn1:	lsl.l	#4,d2
	add.l	a4,d2
	move.l	d2,a5
	move.l	C1(a6),d0
	move.l	C2(a6),d1
	move.l	C3(a6),d2
	and.l	(a5)+,d0
	and.l	(a5)+,d1
	and.l	(a5)+,d2
	or.l	d1,d0
	move.l	(a5),d7
	or.l	d2,d0
	move.l	d7,d2
	move.l	d0,d1
	lsr.l	d6,d2
	lsr.l	d6,d1
	or.l	d5,d2
	or.l	d4,d1
	lsl.l	d3,d0
	lsl.l	d3,d7
	move.l	d0,d4
	move.l	d7,d5
	move.l	(a1)+,d0		; foreground
	move.l	d0,d7
	and.l	d2,d7
	or.l	d7,FGC(a6)
	and.l	PRI(a6),d0
	move.l	(a2),d7
	not.l	d0
	and.l	d2,d7
	or.l	d2,(a2)+
	and.l	d0,d2
	or.l	d7,SPC(a6)
	not.l	d2
	and.l	d0,d1
	and.l	(a0),d2
	or.l	d1,d2
	move.l	d2,(a0)+
sx1:
	moveq	#0,d2
	move.b	(a3)+,d2
	beq.w	se2
sn2:	lsl.l	#4,d2
	add.l	a4,d2
	move.l	d2,a5
	move.l	C1(a6),d0
	move.l	C2(a6),d1
	move.l	C3(a6),d2
	and.l	(a5)+,d0
	and.l	(a5)+,d1
	and.l	(a5)+,d2
	or.l	d1,d0
	move.l	(a5),d7
	or.l	d2,d0
	move.l	d7,d2
	move.l	d0,d1
	lsr.l	d6,d2
	lsr.l	d6,d1
	or.l	d5,d2
	or.l	d4,d1
	lsl.l	d3,d0
	lsl.l	d3,d7
	move.l	d0,d4
	move.l	d7,d5
	move.l	(a1)+,d0		; foreground
	move.l	d0,d7
	and.l	d2,d7
	or.l	d7,FGC(a6)
	and.l	PRI(a6),d0
	move.l	(a2),d7
	not.l	d0
	and.l	d2,d7
	or.l	d2,(a2)+
	and.l	d0,d2
	or.l	d7,SPC(a6)
	not.l	d2
	and.l	d0,d1
	and.l	(a0),d2
	or.l	d1,d2
	move.l	d2,(a0)+
sx2:
	moveq	#0,d2
	move.b	(a3)+,d2
	beq.w	se3
sn3:	lsl.l	#4,d2
	add.l	a4,d2
	move.l	d2,a5
	move.l	C1(a6),d0
	move.l	C2(a6),d1
	move.l	C3(a6),d2
	and.l	(a5)+,d0
	and.l	(a5)+,d1
	and.l	(a5)+,d2
	or.l	d1,d0
	move.l	(a5),d7
	or.l	d2,d0
	move.l	d7,d2
	move.l	d0,d1
	lsr.l	d6,d2
	lsr.l	d6,d1
	or.l	d5,d2
	or.l	d4,d1
	lsl.l	d3,d0
	lsl.l	d3,d7
	move.l	d0,d4
	move.l	d7,d5
	move.l	(a1)+,d0		; foreground
	move.l	d0,d7
	and.l	d2,d7
	or.l	d7,FGC(a6)
	and.l	PRI(a6),d0
	move.l	(a2),d7
	not.l	d0
	and.l	d2,d7
	or.l	d2,(a2)+
	and.l	d0,d2
	or.l	d7,SPC(a6)
	not.l	d2
	and.l	d0,d1
	and.l	(a0),d2
	or.l	d1,d2
	move.l	d2,(a0)+
sx3:
	move.l	d5,d2
	beq.b	sp9
	move.l	d4,d1
	move.l	(a1)+,d0		; foreground
	move.l	d0,d7
	and.l	d2,d7
	or.l	d7,FGC(a6)
	and.l	PRI(a6),d0
	move.l	(a2),d7
	not.l	d0
	and.l	d2,d7
	or.l	d2,(a2)+
	and.l	d0,d2
	or.l	d7,SPC(a6)
	not.l	d2
	and.l	d0,d1
	and.l	(a0),d2
	or.l	d1,d2
	move.l	d2,(a0)+
sp9:	movem.l	(sp)+,d2-d7/a2-a6
	rts
se1:	tst.l	d5
	bne.w	sn1
	moveq	#0,d4
	addq.l	#4,a0
	addq.l	#4,a1
	addq.l	#4,a2
	bra.w	sx1
se2:	tst.l	d5
	bne.w	sn2
	moveq	#0,d4
	addq.l	#4,a0
	addq.l	#4,a1
	addq.l	#4,a2
	bra.w	sx2
se3:	tst.l	d5
	bne.w	sn3
	moveq	#0,d4
	addq.l	#4,a0
	addq.l	#4,a1
	addq.l	#4,a2
	bra.w	sx3
