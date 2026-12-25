; sidwave.asm - the waveforms of the SID, for the 68060
;
; void sid_saw  (s32 *buf, u32 n, u32 *phase, u32 inc, u32 env)
; void sid_tri  (the same)
; void sid_pulse(s32 *buf, u32 n, u32 *phase, u32 inc, u32 env, u32 width)
; void sid_noise(s32 *buf, u32 n, u32 *phase, u32 inc, u32 env, u32 *lfsr)
; void sid_mix4 (const s32 *buf, s16 *out, u32 n, s32 vol, s32 *dc)
; void sid_mix2 (the same)
;
; They add n samples of a voice to buf. The phase has 32 bits, the 24 of the chip
; and 8 more. sid_mix makes a sample out of four, or two, and takes away what
; does not move: the level that the volume works on when a program talks.
	section	code,code
	xdef	_sid_saw,_sid_tri,_sid_pulse,_sid_noise,_sid_mix4,_sid_mix2

	cnop	0,16
_sid_saw:
	movem.l	d2-d4,-(sp)
	move.l	16(sp),a0		; buf
	move.l	20(sp),d1		; n
	move.l	24(sp),a1
	move.l	28(sp),d4		; inc
	move.l	32(sp),d3		; env
	move.l	(a1),d0
	eor.l	#$80000000,d0		; the middle is 0
	lsr.l	#1,d1
	bcc.s	.even
	add.l	d4,d0
	move.l	d0,d2
	swap	d2
	muls.w	d3,d2
	add.l	d2,(a0)+
.even	tst.l	d1
	beq.s	.end
	cnop	0,16
.loop	add.l	d4,d0
	move.l	d0,d2
	add.l	d4,d0
	swap	d2
	muls.w	d3,d2
	add.l	d2,(a0)+
	move.l	d0,d2
	swap	d2
	muls.w	d3,d2
	add.l	d2,(a0)+
	subq.l	#1,d1
	bne.s	.loop
.end	eor.l	#$80000000,d0
	move.l	d0,(a1)
	movem.l	(sp)+,d2-d4
	rts

	cnop	0,16
_sid_tri:
	movem.l	d2-d6,-(sp)
	move.l	24(sp),a0		; buf
	move.l	28(sp),d1		; n
	move.l	32(sp),a1
	move.l	36(sp),d4
	move.l	40(sp),d3
	move.l	(a1),d0
	move.l	#$80000000,d6
	cnop	0,16
.loop	add.l	d4,d0
	move.l	d0,d2
	add.l	d2,d2
	subx.l	d5,d5			; the second half goes down
	eor.l	d6,d2
	eor.l	d5,d2
	swap	d2
	muls.w	d3,d2
	add.l	d2,(a0)+
	subq.l	#1,d1
	bne.s	.loop
	move.l	d0,(a1)
	movem.l	(sp)+,d2-d6
	rts

	cnop	0,16
_sid_pulse:
	movem.l	d2-d6,-(sp)
	move.l	24(sp),a0		; buf
	move.l	28(sp),d1		; n
	move.l	32(sp),a1
	move.l	36(sp),d4
	move.l	40(sp),d3
	move.l	44(sp),d5		; width
	move.l	(a1),d0
	moveq	#15,d2
	lsl.l	d2,d3			; high: env * 32768
	move.l	d3,d6
	add.l	d6,d6
	neg.l	d6			; and low is so much less
	cnop	0,16
.loop	add.l	d4,d0
	move.l	d0,d2
	sub.l	d5,d2
	subx.l	d2,d2			; -1 when it is under the width
	and.l	d6,d2
	add.l	d3,d2
	add.l	d2,(a0)+
	subq.l	#1,d1
	bne.s	.loop
	move.l	d0,(a1)
	movem.l	(sp)+,d2-d6
	rts

; a new number each time that bit 19 of the 24 goes up; never twice in a sample
	cnop	0,16
_sid_noise:
	movem.l	d2-d7/a2,-(sp)
	move.l	32(sp),a0		; buf
	move.l	36(sp),d1		; n
	move.l	40(sp),a1
	move.l	44(sp),d4
	move.l	48(sp),d3
	move.l	52(sp),a2
	move.l	(a1),d0
	add.l	#$08000000,d0
	move.l	(a2),d7
	bsr.s	.out
	cnop	0,16
.loop	move.l	d0,d2
	add.l	d4,d0
	eor.l	d0,d2
	and.l	#$f0000000,d2
	bne.s	.clock
.same	add.l	d6,(a0)+
	subq.l	#1,d1
	bne.s	.loop
	sub.l	#$08000000,d0
	move.l	d0,(a1)
	move.l	d7,(a2)
	movem.l	(sp)+,d2-d7/a2
	rts
.clock	move.l	d7,d2			; bit 22 ^ bit 17 goes in at the right
	lsl.l	#5,d2
	eor.l	d7,d2
	lsl.l	#8,d2
	add.l	d2,d2			; (bit 22 is now bit 31)
	add.l	d2,d2
	addx.l	d7,d7
	bsr.s	.out
	bra.s	.same
.out	moveq	#0,d6			; bits 20 18 14 11 9 5 2 0
	move.l	d7,d2
	lsl.l	#8,d2
	lsl.l	#4,d2
	addx.l	d6,d6
	lsl.l	#2,d2
	addx.l	d6,d6
	lsl.l	#4,d2
	addx.l	d6,d6
	lsl.l	#3,d2
	addx.l	d6,d6
	lsl.l	#2,d2
	addx.l	d6,d6
	lsl.l	#4,d2
	addx.l	d6,d6
	lsl.l	#3,d2
	addx.l	d6,d6
	lsl.l	#2,d2
	addx.l	d6,d6
	sub.l	#128,d6
	asl.l	#8,d6
	muls.w	d3,d6
	rts

	cnop	0,16
_sid_mix4:
	movem.l	d2-d6/a2,-(sp)
	moveq	#12,d5
	bra.s	mix
_sid_mix2:
	movem.l	d2-d6/a2,-(sp)
	moveq	#11,d5
mix	movem.l	28(sp),a0/a1
	move.l	36(sp),d1		; n
	move.l	40(sp),d3		; volume, 0 to 225
	move.l	44(sp),a2
	move.l	(a2),d4			; the average, * 512
	moveq	#9,d6
	cmp.w	#12,d5
	bne.s	.two
	cnop	0,16
.four	move.l	(a0)+,d0
	add.l	(a0)+,d0
	add.l	(a0)+,d0
	add.l	(a0)+,d0
	bsr.s	.put
	bne.s	.four
	bra.s	.end
.two	move.l	(a0)+,d0
	add.l	(a0)+,d0
	bsr.s	.put
	bne.s	.two
.end	move.l	d4,(a2)
	movem.l	(sp)+,d2-d6/a2
	rts
	cnop	0,16
.put	asr.l	d5,d0
	add.w	#5000,d0		; the level of the chip
	muls.w	d3,d0
	move.l	d4,d2
	asr.l	#7,d0
	asr.l	d6,d2
	sub.l	d2,d0
	add.l	d0,d4
	cmp.l	#32767,d0
	bgt.s	.high
	cmp.l	#-32768,d0
	blt.s	.low
	move.w	d0,(a1)+
	subq.l	#1,d1
	rts
.high	move.w	#32767,(a1)+
	subq.l	#1,d1
	rts
.low	move.w	#-32768,(a1)+
	subq.l	#1,d1
	rts
	end
