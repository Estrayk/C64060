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
; int v_diff(line, copy): 160 bytes, ten blocks of 32 pixels. It updates the
; copy, and gives which blocks were not the same: bit 9 is the first one
	cnop	0,16
_v_diff:
	move.l	4(sp),a0
	move.l	8(sp),a1
	movem.l	d2-d4,-(sp)
	moveq	#0,d4
	move.l	(a0)+,d0
	move.l	(a1)+,d1
	move.l	(a0)+,d2
	sub.l	d0,d1
	move.l	(a1)+,d3
	sub.l	d2,d3
	or.l	d1,d3
	bne.w	vx0a
	move.l	(a0)+,d1
	move.l	(a1)+,d2
	move.l	(a0)+,d3
	sub.l	d1,d2
	move.l	(a1)+,d0
	sub.l	d3,d0
	or.l	d0,d2
	bne.w	vx0b
vy0:
	move.l	(a0)+,d0
	move.l	(a1)+,d1
	move.l	(a0)+,d2
	sub.l	d0,d1
	move.l	(a1)+,d3
	sub.l	d2,d3
	or.l	d1,d3
	bne.w	vx1a
	move.l	(a0)+,d1
	move.l	(a1)+,d2
	move.l	(a0)+,d3
	sub.l	d1,d2
	move.l	(a1)+,d0
	sub.l	d3,d0
	or.l	d0,d2
	bne.w	vx1b
vy1:
	move.l	(a0)+,d0
	move.l	(a1)+,d1
	move.l	(a0)+,d2
	sub.l	d0,d1
	move.l	(a1)+,d3
	sub.l	d2,d3
	or.l	d1,d3
	bne.w	vx2a
	move.l	(a0)+,d1
	move.l	(a1)+,d2
	move.l	(a0)+,d3
	sub.l	d1,d2
	move.l	(a1)+,d0
	sub.l	d3,d0
	or.l	d0,d2
	bne.w	vx2b
vy2:
	move.l	(a0)+,d0
	move.l	(a1)+,d1
	move.l	(a0)+,d2
	sub.l	d0,d1
	move.l	(a1)+,d3
	sub.l	d2,d3
	or.l	d1,d3
	bne.w	vx3a
	move.l	(a0)+,d1
	move.l	(a1)+,d2
	move.l	(a0)+,d3
	sub.l	d1,d2
	move.l	(a1)+,d0
	sub.l	d3,d0
	or.l	d0,d2
	bne.w	vx3b
vy3:
	move.l	(a0)+,d0
	move.l	(a1)+,d1
	move.l	(a0)+,d2
	sub.l	d0,d1
	move.l	(a1)+,d3
	sub.l	d2,d3
	or.l	d1,d3
	bne.w	vx4a
	move.l	(a0)+,d1
	move.l	(a1)+,d2
	move.l	(a0)+,d3
	sub.l	d1,d2
	move.l	(a1)+,d0
	sub.l	d3,d0
	or.l	d0,d2
	bne.w	vx4b
vy4:
	move.l	(a0)+,d0
	move.l	(a1)+,d1
	move.l	(a0)+,d2
	sub.l	d0,d1
	move.l	(a1)+,d3
	sub.l	d2,d3
	or.l	d1,d3
	bne.w	vx5a
	move.l	(a0)+,d1
	move.l	(a1)+,d2
	move.l	(a0)+,d3
	sub.l	d1,d2
	move.l	(a1)+,d0
	sub.l	d3,d0
	or.l	d0,d2
	bne.w	vx5b
vy5:
	move.l	(a0)+,d0
	move.l	(a1)+,d1
	move.l	(a0)+,d2
	sub.l	d0,d1
	move.l	(a1)+,d3
	sub.l	d2,d3
	or.l	d1,d3
	bne.w	vx6a
	move.l	(a0)+,d1
	move.l	(a1)+,d2
	move.l	(a0)+,d3
	sub.l	d1,d2
	move.l	(a1)+,d0
	sub.l	d3,d0
	or.l	d0,d2
	bne.w	vx6b
vy6:
	move.l	(a0)+,d0
	move.l	(a1)+,d1
	move.l	(a0)+,d2
	sub.l	d0,d1
	move.l	(a1)+,d3
	sub.l	d2,d3
	or.l	d1,d3
	bne.w	vx7a
	move.l	(a0)+,d1
	move.l	(a1)+,d2
	move.l	(a0)+,d3
	sub.l	d1,d2
	move.l	(a1)+,d0
	sub.l	d3,d0
	or.l	d0,d2
	bne.w	vx7b
vy7:
	move.l	(a0)+,d0
	move.l	(a1)+,d1
	move.l	(a0)+,d2
	sub.l	d0,d1
	move.l	(a1)+,d3
	sub.l	d2,d3
	or.l	d1,d3
	bne.w	vx8a
	move.l	(a0)+,d1
	move.l	(a1)+,d2
	move.l	(a0)+,d3
	sub.l	d1,d2
	move.l	(a1)+,d0
	sub.l	d3,d0
	or.l	d0,d2
	bne.w	vx8b
vy8:
	move.l	(a0)+,d0
	move.l	(a1)+,d1
	move.l	(a0)+,d2
	sub.l	d0,d1
	move.l	(a1)+,d3
	sub.l	d2,d3
	or.l	d1,d3
	bne.w	vx9a
	move.l	(a0)+,d1
	move.l	(a1)+,d2
	move.l	(a0)+,d3
	sub.l	d1,d2
	move.l	(a1)+,d0
	sub.l	d3,d0
	or.l	d0,d2
	bne.w	vx9b
vy9:
	move.l	d4,d0
	movem.l	(sp)+,d2-d4
	rts
vx0a:	move.l	d0,-8(a1)
	move.l	(a0)+,d1
	move.l	(a0)+,d3
	move.l	d2,-4(a1)
	bset	#9,d4
	move.l	d1,(a1)+
	move.l	d3,(a1)+
	bra.w	vy0
vx0b:	bset	#9,d4
	move.l	d1,-8(a1)
	move.l	-16(a0),d0
	move.l	d3,-4(a1)
	bra.w	vy0
vx1a:	move.l	d0,-8(a1)
	move.l	(a0)+,d1
	move.l	(a0)+,d3
	move.l	d2,-4(a1)
	bset	#8,d4
	move.l	d1,(a1)+
	move.l	d3,(a1)+
	bra.w	vy1
vx1b:	bset	#8,d4
	move.l	d1,-8(a1)
	move.l	-16(a0),d0
	move.l	d3,-4(a1)
	bra.w	vy1
vx2a:	move.l	d0,-8(a1)
	move.l	(a0)+,d1
	move.l	(a0)+,d3
	move.l	d2,-4(a1)
	bset	#7,d4
	move.l	d1,(a1)+
	move.l	d3,(a1)+
	bra.w	vy2
vx2b:	bset	#7,d4
	move.l	d1,-8(a1)
	move.l	-16(a0),d0
	move.l	d3,-4(a1)
	bra.w	vy2
vx3a:	move.l	d0,-8(a1)
	move.l	(a0)+,d1
	move.l	(a0)+,d3
	move.l	d2,-4(a1)
	bset	#6,d4
	move.l	d1,(a1)+
	move.l	d3,(a1)+
	bra.w	vy3
vx3b:	bset	#6,d4
	move.l	d1,-8(a1)
	move.l	-16(a0),d0
	move.l	d3,-4(a1)
	bra.w	vy3
vx4a:	move.l	d0,-8(a1)
	move.l	(a0)+,d1
	move.l	(a0)+,d3
	move.l	d2,-4(a1)
	bset	#5,d4
	move.l	d1,(a1)+
	move.l	d3,(a1)+
	bra.w	vy4
vx4b:	bset	#5,d4
	move.l	d1,-8(a1)
	move.l	-16(a0),d0
	move.l	d3,-4(a1)
	bra.w	vy4
vx5a:	move.l	d0,-8(a1)
	move.l	(a0)+,d1
	move.l	(a0)+,d3
	move.l	d2,-4(a1)
	bset	#4,d4
	move.l	d1,(a1)+
	move.l	d3,(a1)+
	bra.w	vy5
vx5b:	bset	#4,d4
	move.l	d1,-8(a1)
	move.l	-16(a0),d0
	move.l	d3,-4(a1)
	bra.w	vy5
vx6a:	move.l	d0,-8(a1)
	move.l	(a0)+,d1
	move.l	(a0)+,d3
	move.l	d2,-4(a1)
	bset	#3,d4
	move.l	d1,(a1)+
	move.l	d3,(a1)+
	bra.w	vy6
vx6b:	bset	#3,d4
	move.l	d1,-8(a1)
	move.l	-16(a0),d0
	move.l	d3,-4(a1)
	bra.w	vy6
vx7a:	move.l	d0,-8(a1)
	move.l	(a0)+,d1
	move.l	(a0)+,d3
	move.l	d2,-4(a1)
	bset	#2,d4
	move.l	d1,(a1)+
	move.l	d3,(a1)+
	bra.w	vy7
vx7b:	bset	#2,d4
	move.l	d1,-8(a1)
	move.l	-16(a0),d0
	move.l	d3,-4(a1)
	bra.w	vy7
vx8a:	move.l	d0,-8(a1)
	move.l	(a0)+,d1
	move.l	(a0)+,d3
	move.l	d2,-4(a1)
	bset	#1,d4
	move.l	d1,(a1)+
	move.l	d3,(a1)+
	bra.w	vy8
vx8b:	bset	#1,d4
	move.l	d1,-8(a1)
	move.l	-16(a0),d0
	move.l	d3,-4(a1)
	bra.w	vy8
vx9a:	move.l	d0,-8(a1)
	move.l	(a0)+,d1
	move.l	(a0)+,d3
	move.l	d2,-4(a1)
	bset	#0,d4
	move.l	d1,(a1)+
	move.l	d3,(a1)+
	bra.w	vy9
vx9b:	bset	#0,d4
	move.l	d1,-8(a1)
	move.l	-16(a0),d0
	move.l	d3,-4(a1)
	bra.w	vy9
; void v_c2pm(src, p0, p1, p2, p3, mask): only the blocks of 32 pixels in the mask
; two swaps at once, for the two pipes
SWP2	macro	; a,b,c,d,shift, with the mask in d5: a with b and c with d
	move.l	\1,d4
	move.l	\3,d7
	lsr.l	#\5,d4
	lsr.l	#\5,d7
	eor.l	\2,d4
	eor.l	\4,d7
	and.l	d5,d4
	and.l	d5,d7
	eor.l	d4,\2
	eor.l	d7,\4
	lsl.l	#\5,d4
	lsl.l	#\5,d7
	eor.l	d4,\1
	eor.l	d7,\3
	endm
	xdef	_v_c2pm
; void v_c2pm(src, p0, p1, p2, p3, mask, copy): only the blocks of the mask, and
; of them only the planes that change. copy: what is in the chip memory, four
; longs per block; a write there takes as long as fifty instructions
PUT	macro	; new, plane, offset in the copy
	cmp.l	\3(a5),\1
	beq.b	pu\@
	move.l	\1,(\2)
	move.l	\1,\3(a5)
pu\@:
	endm
	cnop	0,16
_v_c2pm:
	movem.l	d2-d7/a2-a6,-(sp)
	movem.l	48(sp),a0-a4
	move.l	68(sp),d6
	move.l	72(sp),a5
	moveq	#22,d0
	lsl.l	d0,d6			; the first one is bit 31 now
	bra.b	vm2
vm0:	lea	16(a0),a0
	lea	16(a5),a5
	addq.l	#4,a1
	addq.l	#4,a2
	addq.l	#4,a3
	addq.l	#4,a4
vm2:	add.l	d6,d6
	bcc.w	vm3
	movem.l	(a0)+,d0-d3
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
	SWP2	d1,d0,d3,d2,8
	move.l	#$0f0f0f0f,d5
	SWP2	d2,d0,d3,d1,4
	move.l	#$33333333,d5
	SWP2	d1,d0,d3,d2,2
	move.l	#$55555555,d5
	SWP2	d2,d0,d3,d1,1
	PUT	d3,a1,0
	PUT	d1,a2,4
	PUT	d2,a3,8
	PUT	d0,a4,12
	addq.l	#4,a1
	addq.l	#4,a2
	addq.l	#4,a3
	addq.l	#4,a4
	lea	16(a5),a5
	bra.w	vm2
vm3:	bne.w	vm0
	movem.l	(sp)+,d2-d7/a2-a6
	rts
; void v_chunkym(src, dst, tab, mask): the same for a graphics card
	xdef	_v_chunkym
	cnop	0,16
_v_chunkym:
	movem.l	d2-d6/a2,-(sp)
	movem.l	28(sp),a0-a2
	move.l	40(sp),d6
	moveq	#22,d0
	lsl.l	d0,d6
	moveq	#0,d0
	moveq	#0,d1
	bra.b	vn2
vn0:	lea	16(a0),a0
	lea	32(a1),a1
vn2:	add.l	d6,d6
	bcc.b	vn3
	moveq	#4,d4
vn1:	move.b	(a0)+,d0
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
	subq.l	#1,d4
	move.l	d3,(a1)+
	tst.l	d4
	bne.b	vn1
	bra.b	vn2
vn3:	bne.b	vn0
	movem.l	(sp)+,d2-d6/a2
	rts
