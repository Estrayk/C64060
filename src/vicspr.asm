; vicspr.asm - one line of one sprite
; void v_sprite(struct vspr *): and if it touches the graphics or other sprites
; void v_spritep(...): nobody asks what touches. It goes behind the graphics
; void v_spritef(...): the same, in front of them
; table: for each byte the masks of colours 1, 2, 3 and of all of them
	xdef	_v_sprite
	xdef	_v_spritep
	xdef	_v_spritef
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
; the pixels d1 with the mask d2 go to the line: \1 = 0 everything, 1 behind, 2 in front
PIX	macro
	ifeq	\1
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
	endc
	ifeq	\1-1
	move.l	(a1)+,d0
	move.l	(a0),d7
	not.l	d0
	and.l	d0,d2
	and.l	d0,d1
	not.l	d2
	and.l	d7,d2
	or.l	d1,d2
	move.l	d2,(a0)+
	endc
	ifeq	\1-2
	not.l	d2
	and.l	(a0),d2
	or.l	d1,d2
	move.l	d2,(a0)+
	endc
	endm
; a byte of the sprite. \1 = which kind, \2 = letter, \3 = number, \4 = the next one
BYT	macro
	moveq	#0,d2
	move.b	(a3)+,d2
	beq.w	\2e\3
\2n\3:	lsl.l	#4,d2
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
	PIX	\1
\2x\3:
	endm
EMP	macro
\2e\3:	tst.l	d5
	bne.w	\2n\3
	moveq	#0,d4
	addq.l	#4,a0
	ifne	\1-2
	addq.l	#4,a1
	endc
	ifeq	\1
	addq.l	#4,a2
	endc
	bra.w	\2x\3
	endm
SPR	macro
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
	BYT	\1,\2,1
	BYT	\1,\2,2
	BYT	\1,\2,3
	move.l	d5,d2
	beq.b	\2p9
	move.l	d4,d1
	PIX	\1
\2p9:	movem.l	(sp)+,d2-d7/a2-a6
	rts
	EMP	\1,\2,1
	EMP	\1,\2,2
	EMP	\1,\2,3
	endm
	cnop	0,16
_v_sprite:
	SPR	0,s
	cnop	0,16
_v_spritep:
	SPR	1,p
	cnop	0,16
_v_spritef:
	SPR	2,f
	end
