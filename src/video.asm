; VIC-II prototype. Pixels are packed two to a byte, so a character is one long
	xdef	_v_text
	xdef	_v_mcbm
	xdef	_v_c2p
	xdef	_v_chunky
	xdef	_v_diff
	section	code,code
; void v_text(scr, col, font+row, dst, mask, rep, bg)
	cnop	0,16
_v_text:
	movem.l	d2-d6/a2-a5,-(sp)
	movem.l	40(sp),a0-a5
	move.l	64(sp),d4
	moveq	#39,d6
	moveq	#0,d0
	moveq	#0,d1
vt1:	move.b	(a0)+,d0
	move.b	(a1)+,d1
	moveq	#0,d2
	move.b	(a2,d0.l*8),d2
	move.l	(a5,d1.l*4),d3
	move.l	(a4,d2.l*4),d5
	eor.l	d4,d3
	and.l	d5,d3
	eor.l	d4,d3
	move.l	d3,(a3)+
	subq.l	#1,d6
	bpl.b	vt1
	movem.l	(sp)+,d2-d6/a2-a5
	rts
; void v_mcbm(scr, col, bitmap+row, dst, tab, rep, bg)
; tab: 256 x 4 longs, the masks of the pairs 01, 10, 11 (and 00)
	cnop	0,16
_v_mcbm:
	movem.l	d2-d7/a2-a6,-(sp)
	movem.l	48(sp),a0-a5
	move.l	72(sp),d4
	moveq	#39,d6
vm1:	moveq	#0,d0
	move.b	(a2),d0
	addq.l	#8,a2
	lsl.l	#4,d0
	lea	(a4,d0.l),a6
	moveq	#0,d1
	move.b	(a0)+,d1
	move.l	d1,d2
	lsr.l	#4,d1
	moveq	#15,d3
	and.l	d3,d2
	move.l	(a5,d1.l*4),d1
	move.l	(a5,d2.l*4),d2
	moveq	#0,d3
	move.b	(a1)+,d3
	move.l	(a5,d3.l*4),d3
	and.l	(a6)+,d1
	and.l	(a6)+,d2
	and.l	(a6)+,d3
	or.l	d1,d2
	move.l	(a6),d0
	or.l	d2,d3
	and.l	d4,d0
	or.l	d0,d3
	move.l	d3,(a3)+
	subq.l	#1,d6
	bpl.b	vm1
	movem.l	(sp)+,d2-d7/a2-a6
	rts
; void v_c2p(src, p0, p1, p2, p3, n): n x 32 pixels
SWP	macro	; a,b,shift,mask,tmp: (a>>s ^ b) & mask
	move.l	\1,\5
	lsr.l	#\3,\5
	eor.l	\2,\5
	and.l	\4,\5
	eor.l	\5,\2
	lsl.l	#\3,\5
	eor.l	\5,\1
	endm
	cnop	0,16
_v_c2p:
	movem.l	d2-d7/a2-a6,-(sp)
	movem.l	48(sp),a0-a4
	move.l	68(sp),a6
vc1:	movem.l	(a0)+,d0-d3
	; 16: d0/d2, d1/d3
	swap	d2
	swap	d3
	move.w	d2,d4
	move.w	d0,d2
	move.w	d4,d0
	move.w	d3,d4
	move.w	d1,d3
	move.w	d4,d1
	swap	d2
	swap	d3
	move.l	#$00ff00ff,d5
	SWP	d1,d0,8,d5,d4
	SWP	d3,d2,8,d5,d4
	move.l	#$0f0f0f0f,d5
	SWP	d2,d0,4,d5,d4
	SWP	d3,d1,4,d5,d4
	move.l	#$33333333,d5
	SWP	d1,d0,2,d5,d4
	SWP	d3,d2,2,d5,d4
	move.l	#$55555555,d5
	SWP	d2,d0,1,d5,d4
	SWP	d3,d1,1,d5,d4
	move.l	d3,(a1)+
	move.l	d1,(a2)+
	move.l	d2,(a3)+
	move.l	d0,(a4)+
	subq.l	#1,a6
	tst.l	a6
	bne.w	vc1
	movem.l	(sp)+,d2-d7/a2-a6
	rts
; void v_chunky(src, dst, tab, longs of src): tab 256 words
	cnop	0,16
_v_chunky:
	movem.l	d2-d4/a2,-(sp)
	movem.l	20(sp),a0-a2
	move.l	32(sp),d4
	moveq	#0,d0
	moveq	#0,d1
vk1:	move.b	(a0)+,d0
	move.b	(a0)+,d1
	move.w	(a2,d0.l*2),d2
	move.b	(a0)+,d0
	swap	d2
	move.w	(a2,d1.l*2),d2
	move.b	(a0)+,d1
	move.l	d2,(a1)+
	move.w	(a2,d0.l*2),d3
	swap	d3
	move.w	(a2,d1.l*2),d3
	move.l	d3,(a1)+
	subq.l	#1,d4
	bne.b	vk1
	movem.l	(sp)+,d2-d4/a2
	rts
; int v_diff(line, copy): 160 bytes. If they are not the same it updates the
; copy, and gives 1
	cnop	0,16
_v_diff:
	move.l	4(sp),a0
	move.l	8(sp),a1
	movem.l	d2-d3,-(sp)
	moveq	#10,d3
vd1:	move.l	(a0)+,d0
	move.l	(a1)+,d1
	cmp.l	d0,d1
	bne.b	vd2
	move.l	(a0)+,d0
	move.l	(a1)+,d1
	cmp.l	d0,d1
	bne.b	vd3
	move.l	(a0)+,d0
	move.l	(a1)+,d1
	cmp.l	d0,d1
	bne.b	vd4
	move.l	(a0)+,d0
	move.l	(a1)+,d1
	cmp.l	d0,d1
	bne.b	vd5
	subq.l	#1,d3
	bne.b	vd1
	moveq	#0,d0
	movem.l	(sp)+,d2-d3
	rts
	; the rest is copied, all of it
	cnop	0,8
vd2:	move.l	d0,-4(a1)
	move.l	(a0)+,d0
	addq.l	#4,a1
vd3:	move.l	d0,-4(a1)
	move.l	(a0)+,d0
	addq.l	#4,a1
vd4:	move.l	d0,-4(a1)
	move.l	(a0)+,d0
	addq.l	#4,a1
vd5:	move.l	d0,-4(a1)
	subq.l	#1,d3
	beq.b	vd7
vd6:	move.l	(a0)+,d0
	move.l	(a0)+,d1
	move.l	d0,(a1)+
	move.l	(a0)+,d2
	move.l	d1,(a1)+
	move.l	(a0)+,d0
	move.l	d2,(a1)+
	subq.l	#1,d3
	move.l	d0,(a1)+
	tst.l	d3
	bne.b	vd6
vd7:	moveq	#1,d0
	movem.l	(sp)+,d2-d3
	rts
