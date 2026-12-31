; sched.asm - time and the bus: who runs, and for how long. c64.c has the same in C (CSCHED)
	xdef	_c64_line
	xref	_vic_halt,_C,_vic_sync,_c64_lines,_c64_trap
	include	"offs.i"
	section	code,code

; Between two opcodes: d6 = the time, d7 = where to end, a4-a3 = when the VIC has
; the bus from now on (start, end), a5 = struct c64, that starts with the CPU
	cnop	0,16
_c64_line:
	movem.l	d2-d7/a2-a6,-(sp)
	lea	_C,a5
	moveq	#0,d5			; d7 not known yet
	move.b	RESTORE(a5),d0
	move.l	CLK(a5),d6
	cmp.b	NMIOLD(a5),d0
	beq.b	refresh
	clr.l	EVOK(a5)
	bra.b	refresh

	cnop	0,16
loop:	tst.l	BLOK(a5)
	beq.b	refresh
	tst.l	VEXACT(a5)
	bne.b	refresh
	tst.l	VRASTER(a5)
	bgt.b	good
refresh:
	move.l	d6,-(sp)
	jsr	_vic_sync
	addq.l	#4,sp
	bra.w	steals			; comes back to good
pass:	addq.l	#8,a4
good:	move.l	#$3fffffff,d4
	cmp.l	a3,a4
	bcc.b	ev
	move.l	4(a4),d0
	sub.l	d6,d0
	ble.b	pass
	move.l	(a4),d4
	sub.l	d6,d4			; cycles until it takes it
ev:	move.l	EV(a5),d3
	tst.l	EVOK(a5)
	beq.w	newev
	sub.l	d6,d3
	ble.w	newev
ev2:	move.l	d7,d0
	sub.l	d6,d0
	cmp.l	d0,d3
	ble.b	ev3
	move.l	d0,d3
ev3:	tst.b	CPU_HALT(a5)
	bne.b	halted
	tst.l	d4
	ble.b	taken
	moveq	#7,d0
	sub.l	d0,d4
	ble.w	step
	cmp.l	d4,d3
	ble.b	go
	move.l	d4,d3
go:	add.l	d3,d6
	clr.w	CPU_BRTK(a5)		; and INTF
	move.l	d3,CPU_CYC(a5)
	move.l	d6,ENDC(a5)
	move.l	a5,-(sp)
	move.l	CORE(a5),a0
	jsr	(a0)
	move.l	ENDC(a5),d6
	addq.l	#4,sp
	sub.l	CPU_CYC(a5),d6
next:	move.l	d6,CLK(a5)
next2:	move.l	d7,d0
	sub.l	d6,d0
	ble.b	done
	tst.l	EXITCODE(a5)
	bmi.w	loop
done:	move.l	d6,-(sp)
	jsr	_vic_sync
	addq.l	#4,sp
	movem.l	(sp)+,d2-d7/a2-a6
	rts
halted:	jsr	_c64_trap		; the disk drive?
	tst.l	d0
	beq.b	hl1
	move.l	CLK(a5),d6
	bra.w	next2
hl1:	add.l	d3,d6
	bra.w	next
taken:	move.l	4(a4),-(sp)		; between two opcodes
	move.l	d6,-(sp)
	jsr	_vic_halt
	addq.l	#8,sp
	move.l	NST(a5),d0
	move.l	d6,(ST,a5,d0.l*8)
	move.l	4(a4),d6
	move.l	d6,(ST+4,a5,d0.l*8)
	addq.l	#1,d0
	moveq	#3,d1
	and.l	d1,d0
	addq.l	#8,a4
	move.l	d0,NST(a5)
	bra.b	next
newev:	move.l	d6,-(sp)
	jsr	_vic_sync
	moveq	#1,d0
	addq.l	#4,sp
	move.l	d0,EVOK(a5)
	jsr	_c64_lines
	move.l	d0,EV(a5)
	move.l	d0,d3
	sub.l	d6,d3
	bra.w	ev2

; One opcode, that may be stopped by the VIC: reads wait, up to three writes do not
	cnop	0,16
step:	moveq	#0,d0
	move.w	CPU_PC(a5),d0
	move.l	RAM(a5),a0
	move.l	d0,d1
	lsr.l	#8,d1
	lsr.l	#4,d1
	subq.l	#8,d1
	bmi.b	st1
	move.l	(CPU_PCMAP,a5,d1.l*4),d1
	btst	#0,d1
	bne.b	st1
	add.l	d1,d0
st1:	moveq	#0,d1
	tst.b	CPU_NMI(a5)
	bne.b	stint
	tst.b	CPU_IRQ(a5)
	beq.b	st2
	move.b	CPU_NOINT(a5),d2
	cmp.b	#2,d2
	beq.b	stint
	tst.b	d2
	bne.b	st2
	btst	#2,CPU_P(a5)
	beq.b	stint
st2:	move.b	(a0,d0.l),d1
	moveq	#0,d3
	move.b	(WMASK,a5,d1.l*2),d3
	moveq	#0,d2
	move.b	(WMASK+1,a5,d1.l*2),d2
	move.b	(WREADS,a5,d1.l),d1
	bra.b	st3
stint:	moveq	#$1c,d3
	moveq	#0,d2
	moveq	#2,d1
st3:	move.l	d3,STMASK(a5)
	add.l	d6,d1
	move.l	d2,STLEFT(a5)
	sub.l	(a4),d1			; if it has to wait before it writes, the VIC reads first
	ble.b	st4
	moveq	#2,d5
	bsr.w	halt
st4:	moveq	#1,d0
	move.l	(a4),STFROM(a5)
	move.l	d0,STEPPING(a5)
	add.l	d0,d6
	clr.w	CPU_BRTK(a5)
	move.l	d0,CPU_CYC(a5)
	move.l	d6,ENDC(a5)
	move.l	a5,-(sp)
	move.l	CORE(a5),a0
	jsr	(a0)
	move.l	ENDC(a5),d6
	addq.l	#4,sp
	sub.l	CPU_CYC(a5),d6
	clr.l	STEPPING(a5)
	move.l	(a4),d0
	move.l	d6,d1
	sub.l	d0,d1
	ble.w	next			; it ended in time
	subq.l	#2,d5
	beq.b	st5
	bsr.w	halt
	move.l	(a4),d0
	move.l	d6,d1
	sub.l	d0,d1
st5:	moveq	#1,d5
	subq.l	#1,d1			; d1+1 cycles from there on
	move.l	STMASK(a5),d2
	move.l	d0,d6
	move.l	a4,a2
sw1:	cmp.l	a3,a2
	bcc.b	sw4
	move.l	4(a2),d3
	cmp.l	d6,d3
	bgt.b	sw2
	addq.l	#8,a2
	bra.b	sw1
sw2:	move.l	d6,d4
	sub.l	(a2),d4
	bmi.b	sw4
	btst	d1,d2
	beq.b	sw3
	subq.l	#3,d4
	bmi.b	sw4			; a write
sw3:	move.l	NST(a5),d0		; it waits
	move.l	d6,(ST,a5,d0.l*8)
	move.l	d3,(ST+4,a5,d0.l*8)
	addq.l	#1,d0
	moveq	#3,d4
	and.l	d4,d0
	move.l	d3,d6
	move.l	d0,NST(a5)
	addq.l	#8,a2
	bra.b	sw1
sw4:	addq.l	#1,d6
	subq.l	#1,d1
	bpl.b	sw1
	bra.w	next

; When the VIC has the bus on this line and at the start of the next one
; a0 = start of the line, d1 = raster, d2 = where we are, d3 = sprites
	cnop	0,16
steals:	move.l	VCYC(a5),d0
	move.l	VT(a5),a0
	move.l	VRASTER(a5),d1
	sub.l	d0,a0
	addq.l	#1,a0
	subq.l	#1,d0
	bne.b	sl1
	addq.l	#1,d1
	cmp.l	LINES(a5),d1
	bne.b	sl1
	moveq	#0,d1
sl1:	move.l	d6,d2
	moveq	#0,d3
	sub.l	a0,d2
	move.b	VDMA(a5),d3
	lea	BL(a5),a4
	moveq	#1,d0
	move.l	a4,a3
	cmp.l	VCYC(a5),d0
	bne.b	sl2
	move.l	BE(a5),d0		; the line is done already, but it stops until here
	cmp.l	VT(a5),d0
	bgt.b	sl2
	move.l	d0,a1
	sub.l	d6,d0
	ble.b	sl2
	move.l	d6,(a3)+
	move.l	a1,(a3)+
sl2:
	tst.l	d3
	beq.b	sl5
	moveq	#11,d0
	cmp.l	d0,d2
	bge.b	sl5
	move.l	d3,d0
	tst.l	d2
	bmi.b	sl4			; still in the line before: all of them
	and.l	#$f8,d0			; 3 to 7, from the line before
	beq.b	sl5
sl4:
	lea	(SPRBUS,a5,d0.l*8),a1
	move.l	a0,a2
	sub.l	LCYC(a5),a2
	bsr.w	spr
sl5:	cmp.l	#54,d2
	bge.b	sl8
	bsr.w	isbad
	bne.b	sl8
	move.l	VBAFROM(a5),d0
	cmp.l	#99,d0
	beq.b	sl6
	subq.l	#1,d0
	bra.b	sl7
sl6:	moveq	#11,d0
	cmp.l	d0,d2
	ble.b	sl7
	move.l	d2,d0
sl7:	add.l	a0,d0
	move.l	d0,(a3)+
	lea	54(a0),a1
	move.l	a1,(a3)+
sl8:	move.l	VCYC(a5),d0
	move.l	d0,d4
	sub.l	NTSC(a5),d4		; there the sprites are a cycle later
	cmp.l	#56,d4
	bge.b	sl10
	cmp.l	#16,d0
	bge.b	sl9
	move.b	VENDS(a5),d0		; their last line ends in cycle 16
	and.b	VEXPF(a5),d0
	not.b	d0
	and.b	d0,d3
sl9:	moveq	#0,d0
	move.b	d1,d0
	move.b	(VYSEL,a5,d0.l),d0	; and these start in 55
	and.b	VR+$15(a5),d0
	or.b	d0,d3
sl10:	tst.l	d3
	beq.b	sl12
	lea	(SPRBUS,a5,d3.l*8),a1
	move.l	a0,a2
	btst	#0,d3
	beq.b	sl11
	cmp.l	a4,a3
	beq.b	sl11
	tst.l	NTSC(a5)
	bne.b	sl11
	lea	54(a0),a6		; the bus is not free between a bad line and sprite 0
	cmp.l	-4(a3),a6
	bne.b	sl11
	move.l	-8(a3),d0
	subq.l	#8,a3
	move.l	a3,a6
	bsr.w	spr
	move.l	d0,(a6)
	bra.b	sl12
sl11:	bsr.w	spr
sl12:	addq.l	#1,d1
	bsr.w	isbad
	bne.b	sl13
	move.l	LCYC(a5),d0
	lea	11(a0,d0.l),a1
	move.l	a1,(a3)+
	lea	54(a0,d0.l),a1
	move.l	a1,(a3)+
sl13:	subq.l	#1,d1
	move.l	a3,d0
	sub.l	a4,d0
	lsr.l	#3,d0
	move.l	d0,NBL(a5)
	moveq	#1,d2
	move.l	d2,BLOK(a5)
; and where to end: after this line; or in the border above and below, with no
; sprites, several lines at once: the bus is always free
	add.l	LCYC(a5),a0
	addq.l	#1,a0
	tst.l	d5
	bne.b	le8
	moveq	#1,d5
	move.l	a0,d7
	tst.l	d0
	bne.w	good
	tst.l	SINGLE(a5)
	bne.w	good
	tst.l	VEXACT(a5)
	bne.w	good
	tst.b	VBORDER(a5)
	beq.w	good
	move.b	VDMA(a5),d0
	or.b	VDISP(a5),d0
	bne.w	good
	tst.l	d1
	beq.w	good
	lea	VYSEL(a5),a1
	move.b	VR+$15(a5),d3
	moveq	#46,d2
	moveq	#0,d4
	cmp.l	d2,d1
	ble.b	le1
	cmp.l	#251,d1
	ble.w	good
	move.l	LINES(a5),d2
	subq.l	#1,d2
le1:	cmp.l	d2,d1
	bge.w	good
	addq.l	#1,d1
	move.b	d1,d4
	move.b	(a1,d4.l),d0
	and.b	d3,d0
	bne.w	good
	add.l	LCYC(a5),d7
	bra.b	le1
le8:	move.l	d7,d0
	sub.l	a0,d0
	ble.w	good
	move.l	a0,d7
	bra.w	good

halt:	move.l	4(a4),d0		; steals looks at it
	move.l	d0,BE(a5)
	move.l	d0,-(sp)
	move.l	(a4),-(sp)
	jsr	_vic_halt
	addq.l	#8,sp
	rts

; the times of a set of sprites: a1 = table, a2 = the line
spr:	moveq	#0,d4
	move.b	(a1)+,d4
sp1:	moveq	#0,d2
	move.b	(a1)+,d2
	add.l	a2,d2
	move.l	d2,(a3)+
	moveq	#0,d2
	move.b	(a1)+,d2
	add.l	a2,d2
	move.l	d2,(a3)+
	subq.l	#1,d4
	bgt.b	sp1
	move.l	d6,d2			; as they were
	sub.l	a0,d2
	rts
; d1: bad line? eq: yes
isbad:	move.l	d1,d4
	sub.l	#$30,d4
	cmp.l	#$c7,d4
	bhi.b	ib9
	move.b	VR+$11(a5),d4
	eor.b	d1,d4
	and.b	#7,d4
	bne.b	ib9
	tst.l	VDEN(a5)
	bne.b	ib1
	cmp.l	#$30,d1
	bne.b	ib9
	btst	#4,VR+$11(a5)
	beq.b	ib8
ib1:	moveq	#0,d4
ib9:	rts
ib8:	moveq	#1,d4
	rts
	end
