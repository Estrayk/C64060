; vicfast.asm - the VIC, a line at a time, for the 68060
;
; Most lines are like the one before: nothing was written to the VIC. All the
; work of such a line is here, in one piece of code that fits in a corner of the
; cache. The others go to vic.c, that knows all the special cases.
	xdef	_vic_sync
	xdef	_vic_halt
	xdef	_v_sprites
	xdef	_c64_read
	xdef	_c64_write
	xdef	_vic_rowsum
	xdef	_vic_early
	xref	_c64_rd,_c64_wr,_vic_idle,_vic_flatch,_vic_key,_vic_lut,_v_lutN,_v_lutS,_v_lutC,_v_lutT
	xref	_vic_pre,_vic_take17,_vic_sides,_vic_edges,_vic_late
	xref	_C,_vic_sync_c,_vic_halt_c,_vic_fastline,_vic_setup,_vic_latch
	xref	_vic_sprsetup,_vic_touch,_vic_hit,_vic_raise,_v_line,_v_sprite,_v_spritep,_v_spritef,_v_diff
	include	"offs.i"
LCYC	equ	63
LINES	equ	312
	section	code,code

; void vic_sync(u32 t): all the lines that ended before t
	cnop	0,16
_vic_sync:
	lea	_C,a0
	move.l	4(sp),d0
	move.l	d0,d1
	sub.l	VT(a0),d0
	ble.b	vs9			; nothing to do
	sub.l	VT0(a0),d1
	moveq	#2,d0
	cmp.l	VCYC(a0),d0
	bne.b	vs1
	moveq	#LCYC,d0
	cmp.l	d0,d1
	bge.b	vs1			; the line has not ended
	tst.l	VEXACT(a0)
	bne.b	vs1
	tst.l	VRASTER(a0)
	beq.b	vs1
vs9:	rts
vs1:	move.l	4(sp),d1
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	d1,-(sp)		; t
	move.l	a0,a5
vsl:	move.l	(sp),d1
	move.l	d1,d0
	sub.l	VT(a5),d0
	ble.b	vse
	moveq	#1,d2
	move.l	VCYC(a5),d0
	cmp.l	d2,d0
	beq.w	newline
	subq.l	#2,d0
	or.l	VEXACT(a5),d0
	bne.b	vsc
	tst.l	VRASTER(a5)
	beq.b	vsc
	moveq	#LCYC,d2
	sub.l	VT0(a5),d1
	cmp.l	d2,d1
	blt.b	vse
	bsr.w	line
	tst.l	d0
	bne.b	vsl
	clr.l	VZERO(a5)
	moveq	#1,d0
	move.l	d0,VEXACT(a5)
vsc:	jsr	_vic_sync_c		; t is there
vse:	addq.l	#4,sp
	movem.l	(sp)+,d2-d7/a2-a6
	rts

; cycle 1
	cnop	0,8
newline:
	move.l	VRASTER(a5),d3
	move.l	VT(a5),d4
	addq.l	#1,d3
	cmp.l	#LINES,d3
	beq.b	vsc			; a new frame
	moveq	#0,d0
	moveq	#0,d1
	move.b	VR+$11(a5),d0
	move.b	VR+$12(a5),d1
	and.l	#$80,d0
	add.l	d0,d0
	or.l	d1,d0
	moveq	#0,d1
	move.l	d3,VRASTER(a5)
	cmp.l	d3,d0
	bne.b	nl2
	moveq	#1,d1
	tst.l	VRASTERHIT(a5)
	bne.b	nl2
	move.l	d1,VRASTERHIT(a5)
	move.l	d4,-(sp)
	jsr	_vic_raise
	addq.l	#4,sp
	moveq	#1,d1
nl2:	move.l	d1,VRASTERHIT(a5)
	move.l	d4,VT0(a5)
	addq.l	#1,d4
	moveq	#2,d0
	move.l	d4,VT(a5)
	move.l	d0,VCYC(a5)
	clr.b	VMOK(a5)
	bra.w	vsl

; void vic_halt(u32 s, u32 e): it stops the program from s to e
	cnop	0,16
_vic_halt:
	lea	_C,a0
	moveq	#2,d0
	cmp.l	VCYC(a0),d0
	bne.b	vh1
	move.l	4(sp),d0
	move.l	8(sp),d1
	sub.l	VT0(a0),d0
	sub.l	VT0(a0),d1
	cmp.l	#74,d0
	bge.b	vh9
	cmp.l	#12,d1
	blt.b	vh9
	cmp.l	#54,d1
	ble.b	vh2
	tst.l	VEXACT(a0)
	bne.b	vh2
	moveq	#54,d1
	cmp.l	d1,d0
	bge.b	vh3
	move.l	VRASTER(a0),d0		; it was a bad line, but not any more: nothing stops
	move.b	VR+$11(a0),d1
	eor.b	d1,d0
	and.b	#7,d0
	bne.b	vh9
vh3:
	tst.l	VRASTER(a0)
	beq.b	vh2
	movem.l	d2-d7/a2-a6,-(sp)	; sprites: all the line
	move.l	a0,a5
	bsr.w	line
	movem.l	(sp)+,d2-d7/a2-a6
	tst.l	d0
	bne.b	vh9
	moveq	#1,d0
	move.l	d0,_C+VEXACT
	bra.b	vh2
vh1:	moveq	#1,d0
	cmp.l	VCYC(a0),d0
	beq.b	vh9
vh2:	jmp	_vic_halt_c
vh9:	rts

; int c64_read(int address): what most programs read all the time is $D012
	cnop	0,16
_c64_read:
	move.l	4(sp),d0
	lea	_C,a0
	sub.l	#$d011,d0
	moveq	#1,d1
	cmp.l	d1,d0
	bhi.b	rdc
	move.l	ENDC(a0),d1
	tst.l	STEPPING(a0)
	bne.b	rdc
	sub.l	CPU_CYC(a0),d1
	move.l	d0,-(sp)
	sub.l	VT0(a0),d1
	moveq	#LCYC,d0
	cmp.l	d0,d1
	bge.b	rdc2			; the line has ended
	moveq	#2,d0
	cmp.l	VCYC(a0),d0
	bne.b	rdc2
	tst.l	VEXACT(a0)
	bne.b	rdc2
	move.l	VRASTER(a0),d0
	beq.b	rdc2
	move.l	(sp)+,d1
	beq.b	rd11
	and.l	#255,d0
	rts
rd11:	lsr.l	#1,d0
	move.b	VR+$11(a0),d1
	and.l	#$80,d0
	and.l	#$7f,d1
	or.l	d1,d0
	rts
rdc2:	addq.l	#4,sp
rdc:	jmp	_c64_rd

; void c64_write(int address, int value): most of them are colours and sprites
	cnop	0,16
_c64_write:
	move.l	4(sp),d0
	lea	_C,a0
	sub.l	#$d000,d0
	moveq	#$2e,d1
	cmp.l	d1,d0
	bhi.w	wrc
	moveq	#$20,d1
	cmp.l	d1,d0
	bcc.b	wr1			; a colour
	moveq	#$10,d1			; the X of a sprite
	cmp.l	d1,d0
	bhi.w	wrh
	btst	#0,d0
	bne.b	wrc
wr1:	move.l	ENDC(a0),d1
	tst.l	STEPPING(a0)
	bne.b	wrc
	sub.l	CPU_CYC(a0),d1		; the write is in the cycle before
	lea	VR(a0,d0.l),a1
	sub.l	VT0(a0),d1
	cmp.l	#54,d1
	bge.b	wrc
	tst.l	VEXACT(a0)
	bne.b	wrc
	tst.l	VRASTER(a0)
	beq.b	wrc
	move.l	d2,-(sp)
	moveq	#2,d2
	cmp.l	VCYC(a0),d2
	bne.b	wrc2
	move.b	15(sp),d2
	cmp.b	(a1),d2
	beq.b	wr9			; the same
	move.b	d2,(a1)
	move.l	VNLOG(a0),d2
	cmp.l	#60,d2
	bgt.b	wrc3
	lea	(VLOG,a0,d2.l*4),a1
	addq.l	#1,d2
	move.b	d1,(a1)+
	move.l	d2,VNLOG(a0)
	move.b	d0,(a1)+
	cmp.b	#$20,d0
	bne.b	wr2
	st	VLOG20(a0)
wr2:	move.b	15(sp),(a1)
wr9:	move.l	(sp)+,d2
	rts
wrc3:	move.b	15(sp),d2		; it has to look different, or it would do nothing
	not.b	d2
	move.b	d2,(a1)
wrc2:	move.l	(sp)+,d2
wrc:	jmp	_c64_wr

; $D011, $D016 to $D018: what the demos write in each line. The rest is for vic_write()
wrh:	moveq	#$18,d1
	cmp.l	d1,d0
	bhi.b	wrc
	move.l	ENDC(a0),d1
	tst.l	STEPPING(a0)
	bne.b	wrc
	sub.l	CPU_CYC(a0),d1
	tst.l	VEXACT(a0)
	bne.b	wrc
	tst.l	VRASTER(a0)
	beq.b	wrc
	sub.l	VT0(a0),d1		; the cycle, from 1
	ble.b	wrc
	tst.l	VSHADOW(a0)
	beq.b	wrc
	movem.l	d2-d3,-(sp)
	moveq	#2,d2
	moveq	#63,d3
	cmp.l	VCYC(a0),d2
	bne.w	wh8
	cmp.l	d3,d1
	bgt.w	wh8
	lea	VR(a0,d0.l),a1
	move.b	19(sp),d2
	move.b	(a1),d3
	eor.b	d2,d3
	beq.w	wh9			; the same
	cmp.l	#59,VNLOG(a0)
	bgt.w	wh8
	cmp.b	#$17,d0
	beq.b	wh17
	bhi.b	wh18
	cmp.b	#$11,d0
	beq.b	wh11
	cmp.b	#$16,d0
	bne.w	wh8
	moveq	#15,d3
	cmp.l	d3,d1
	ble.b	whpre
wh16:	addq.b	#1,VN16(a0)
whlog:	move.b	d2,(a1)
	move.l	VNLOG(a0),d3
	lea	(VLOG,a0,d3.l*4),a1
	addq.l	#1,d3
	move.b	d1,(a1)+
	move.l	d3,VNLOG(a0)
	move.b	d0,(a1)+
	move.b	d2,(a1)
wh9:	movem.l	(sp)+,d2-d3
	rts
wh17:	moveq	#15,d3
	cmp.l	d3,d1
	ble.b	wh8
	moveq	#54,d3
	cmp.l	d3,d1
	bgt.b	wh8
	addq.b	#1,VN17(a0)
	bra.b	whlog
wh18:	moveq	#54,d3
	cmp.l	d3,d1
	bgt.b	wh8
	moveq	#11,d3
	cmp.l	d3,d1
	ble.b	whpre
	move.b	VRASTER+3(a0),d3	; not in a bad line
	move.b	VR+$11(a0),d2
	eor.b	d2,d3
	move.b	19(sp),d2
	and.b	#7,d3
	beq.b	wh8
	moveq	#15,d3
	cmp.l	d3,d1
	bgt.b	wh16
whpre:	st	VPRE(a0)
	bra.b	whlog
wh11:	and.b	#$f8,d3			; only the vertical scroll
	bne.b	wh8
	moveq	#11,d3
	cmp.l	d3,d1
	ble.b	wh11p
	moveq	#54,d3
	cmp.l	d3,d1
	bgt.b	wh11l
	moveq	#13,d3
	cmp.l	d3,d1
	bgt.b	wh8
	move.b	VRASTER+3(a0),d3
	eor.b	d2,d3
	and.b	#7,d3
	beq.b	wh8
wh11p:	st	VPRE(a0)
	bra.b	wh11b
wh11l:	addq.b	#1,VN16(a0)
wh11b:	move.l	CPU_CYC(a0),d3		; the bus may be another one: c64_busresched()
	clr.l	BLOK(a0)
	sub.l	d3,ENDC(a0)
	clr.l	CPU_CYC(a0)
	bra.w	whlog
wh8:	movem.l	(sp)+,d2-d3
	jmp	_c64_wr

cline:	jmp	_vic_fastline

; A sum of all that a row of characters shows: if it is the same as the last
; time, its lines are not drawn again
	cnop	0,16
_vic_rowsum:			; for vic.c
	movem.l	d2-d5/a5,-(sp)
	lea	_C,a5
	move.l	VVCBASE(a5),d5
	bsr.b	rowsum
	movem.l	(sp)+,d2-d5/a5
	rts
	cnop	0,16
rowsum:
	lea	VCBUF(a5),a0		; the 40 characters and their colours
	moveq	#9,d1
	move.l	d5,d0
	move.l	d5,d3			; the two halves are mixed all the time: $ffffffff is the
rs1:	rol.l	#5,d0			; same when it turns, and two rows could give the same
	add.l	(a0)+,d0
	rol.l	#7,d3
	add.l	(a0)+,d3
	eor.l	d0,d3
	subq.l	#1,d1
	bpl.b	rs1
	add.l	d3,d0
	btst	#5,VLR+$11(a5)
	bne.b	rs5
	lea	VCBUF(a5),a0
	move.l	VFONTBASE(a5),a1
	moveq	#19,d1
	moveq	#0,d2
	moveq	#0,d4
rs2:	move.b	(a0)+,d2
	move.b	(a0)+,d4
	rol.l	#3,d0
	add.l	(a1,d2.l*8),d0
	rol.l	#7,d3
	add.l	4(a1,d2.l*8),d3
	rol.l	#3,d0
	add.l	(a1,d4.l*8),d0
	rol.l	#7,d3
	add.l	4(a1,d4.l*8),d3
	eor.l	d0,d3
	subq.l	#1,d1
	bpl.b	rs2
	bra.b	rs9
rs5:	move.l	VBMPBASE(a5),a1
	moveq	#19,d1
	lea	(a1,d5.l*8),a1
rs6:	rol.l	#3,d0
	add.l	(a1)+,d0
	rol.l	#7,d3
	add.l	(a1)+,d3
	rol.l	#3,d0
	add.l	(a1)+,d0
	rol.l	#7,d3
	add.l	(a1)+,d3
	eor.l	d0,d3
	subq.l	#1,d1
	bpl.b	rs6
rs9:	rol.l	#3,d3
	eor.l	d3,d0
	move.l	d0,VROWSIG(a5)
	rts

; One line, from cycle 2 on -> d0 = 0 if it could not
; a5 = struct c64, d7 = raster, d6 = bad line
	cnop	0,16
line:	move.l	VRASTER(a5),d7
	move.l	VEXACT(a5),d0
	or.b	VALWAYS(a5),d0
	or.b	(VKIND,a5,d7.l),d0
	or.b	VHARD(a5),d0
	bne.w	cline
	tst.b	VMBORDER(a5)
	beq.b	lnop
	tst.b	VN16(a5)
	beq.b	lncl
lnop:	tst.l	VSHADOW(a5)		; the border at the sides is open, or it may be
	beq.w	cline
	tst.b	VBORDER(a5)
	bne.w	cline
	tst.b	VLOG20(a5)
	bne.w	cline
lncl:	move.l	VNLOG(a5),d0
	beq.b	ln1
	tst.b	VPRE(a5)
	beq.b	ln0
	jsr	_vic_pre
	move.l	VNLOG(a5),d0
ln0:	moveq	#0,d1
	move.b	VN17(a5),d1
	sub.l	d1,d0
	move.b	VN16(a5),d1
	cmp.l	d1,d0
	beq.b	ln1
	tst.l	VSHOW(a5)		; some colours were written
	beq.b	lnns
	tst.b	VLOG20(a5)		; the one of the border is only easy if it is at the sides
	beq.b	ln1
	tst.b	VBORDER(a5)
	bne.w	cline
	tst.l	VWIDE(a5)
	beq.w	cline
	bra.b	ln1
lnns:	move.b	VDISP(a5),d0		; nobody will see them
	beq.b	lnn1
	tst.b	COLLW(a5)
	bne.w	cline
lnn1:	move.b	VN16(a5),d0
	or.b	VN17(a5),d0
	bne.w	cline
	bsr.w	uselog
	moveq	#1,d0
	move.l	d0,VDIRTY(a5)
ln1:
	moveq	#0,d6
	moveq	#-$30,d0
	move.l	VVCBASE(a5),d5
	add.l	d7,d0
	cmp.l	#$c7,d0
	bhi.b	ln2
	move.b	VLR+$11(a5),d1
	eor.l	d7,d1
	and.l	#7,d1
	bne.b	ln2
	tst.l	VDEN(a5)
	beq.b	ln2
	moveq	#1,d6
ln2:	tst.b	VBORDER(a5)
	beq.b	ln3
	bra.b	ln4
ln3:	tst.l	VDISPLAY(a5)
	bne.b	ln3b
	tst.l	d6
	beq.b	ln4
ln3b:	cmp.l	VVCMAX(a5),d5
	bgt.w	cline
ln4:	tst.b	VN17(a5)
	beq.b	ln4a
	jsr	_vic_take17
ln4a:	tst.b	VMBORDER(a5)
	beq.b	ln4s
	tst.b	VN16(a5)
	beq.b	ln4b
ln4s:	jsr	_vic_sides
ln4b:	move.l	d6,VBAD(a5)
	move.l	d5,VVC(a5)
	moveq	#0,d0
	move.l	d0,VZERO(a5)
	tst.l	VDIRTY(a5)
	beq.b	ln5
	jsr	_vic_setup
ln5:	tst.l	d6
	beq.b	ln6
	clr.l	VRC(a5)
	moveq	#1,d0
	move.l	d0,VDISPLAY(a5)
	move.l	d0,VLATCH(a5)
	move.l	d0,VFLATCH(a5)
	tst.b	VMOK(a5)
	bne.w	ln5s
	; the characters: sprbase is 1016 bytes after the screen
	move.l	VSPRBASE(a5),a0
	lea	VCBUF(a5),a1
	lea	-$3f8(a0,d5.l),a0
	moveq	#4,d1
cp1:	move.l	(a0)+,(a1)+
	move.l	(a0)+,(a1)+
	subq.l	#1,d1
	bpl.b	cp1
	lea	COLRAM(a5),a0
	lea	VKBUF(a5),a1
	add.l	d5,a0
	moveq	#4,d1
cp2:	move.l	(a0)+,(a1)+
	move.l	(a0)+,(a1)+
	subq.l	#1,d1
	bpl.b	cp2
ln5s:	st	SUMBAD(a5)
; cycle 16: the counters of the sprites
ln6:	moveq	#0,d3
	move.b	VDMA(a5),d3
	beq.b	dr0
	move.b	VEXPF(a5),d2
	cmp.b	#$ff,d2
	bne.b	s16b
	move.l	VMC(a5),d0		; all of them
	move.l	VMC+4(a5),d1
	move.l	d0,VMCBASE(a5)
	move.l	d1,VMCBASE+4(a5)
	bra.b	s16c
s16b:	lea	VMC(a5),a0
	lea	VMCBASE(a5),a1
	and.l	d3,d2
s16l:	btst	#0,d2
	beq.b	s16n
	move.b	(a0),(a1)
s16n:	addq.l	#1,a0
	addq.l	#1,a1
	lsr.l	#1,d2
	bne.b	s16l
	move.l	VMCBASE(a5),d0
	move.l	VMCBASE+4(a5),d1
s16c:	tst.b	VENDS(a5)		; is any of them 63? only if it is in its last line
	beq.b	dr0
	and.b	VEXPF(a5),d3
	lea	VMCBASE(a5),a0
	moveq	#0,d1
	moveq	#63,d0
s16e:	btst	d1,d3
	beq.b	s16f
	cmp.b	(a0,d1.l),d0
	bne.b	s16f
	bclr	d1,VDMA(a5)
s16f:	addq.l	#1,d1
	cmp.b	#8,d1
	bne.b	s16e
; the graphics
dr0:	tst.l	VSHOW(a5)
	bne.b	dr00
	tst.b	VDISP(a5)
	beq.w	post
	tst.b	COLLW(a5)
	beq.w	post
dr00:
	tst.b	VBORDER(a5)
	bne.w	border0
	lea	(VLINESIG,a5,d7.l*4),a3
	moveq	#0,d3
	tst.l	VDISPLAY(a5)
	beq.b	sgi
	tst.b	VDISP(a5)
	bne.b	sg2
	tst.l	VNLOG(a5)
	bne.b	sg2
	tst.l	VKEYBAD(a5)
	beq.b	sg1
	jsr	_vic_key
sg1:	tst.b	SUMBAD(a5)
	beq.b	sg1b
	clr.b	SUMBAD(a5)
	bsr.w	rowsum
sg1b:	move.l	VRC(a5),d3
	ror.l	#4,d3
	move.l	VROWSIG(a5),d0
	eor.l	d0,d3
sg1c:	moveq	#0,d0
	add.l	VREGKEY(a5),d3
	move.b	VSIDE(a5),d0
	ror.l	#8,d0
	eor.l	d0,d3
	cmp.l	(a3),d3
	beq.w	post			; it is there already
	lea	(VSEEN,a5,d7.l*4),a2	; the letters may be changing right now: only if
	cmp.l	(a2),d3			; it was the same in the last frame too
	beq.b	sg2
	move.l	d3,(a2)
	moveq	#0,d3
	bra.b	sg2
sgi:	tst.b	VDISP(a5)		; an idle line, with the same byte all along
	bne.b	sg2
	tst.l	VNLOG(a5)
	bne.b	sg2
	tst.l	VKEYBAD(a5)
	beq.b	sgi1
	jsr	_vic_key
sgi1:	move.l	VIDLEPTR(a5),a0
	move.l	#$5bd1e900,d3
	move.b	(a0),d3
	bra.b	sg1c
sg2:	move.l	d3,(a3)
	tst.l	VDISPLAY(a5)
	bne.b	dr0b
	move.l	VIDLEPTR(a5),a0		; idle: the same byte all along the line
	moveq	#0,d0
	move.b	(a0),d0
	cmp.l	VIDLEVAL(a5),d0
	bne.b	dr0a
	tst.l	VIDLE(a5)
	bne.b	dr0c
dr0a:	jsr	_vic_idle
dr0c:	move.l	VVLP(a5),a6
	move.l	VIDLE8(a5),12(a6)
	move.l	VIDLE320(a5),16(a6)
	bra.w	dr1b
dr0b:	tst.l	VNLOG(a5)		; only characters, nothing written?
	bne.w	dr0e
	move.l	VLUTMODE(a5),d1
	beq.w	dr0e
	bpl.b	lu0
	jsr	_vic_lut		; the colours are not the same
	move.l	VLUTMODE(a5),d1
	beq.w	dr0e
lu0:
	cmp.l	VFMODE(a5),d1
	bne.b	lu1
	tst.l	VFLATCH(a5)
	beq.b	lu2
lu1:	jsr	_vic_flatch
lu2:	move.l	VFONTBASE(a5),a0
	add.l	VRC(a5),a0
	lea	VLV(a5),a4
	move.l	a0,4(a4)
	move.b	#$ff,(VSOLID,a5,d7.l)
	tst.b	VDISP(a5)
	bne.b	lu5
	move.l	VSHADOW(a5),d0		; straight to the copy of the screen?
	beq.b	lu5
	tst.l	VWIDE(a5)
	beq.b	lu5
	btst	#2,VSIDE(a5)
	bne.b	lu5
	btst	#1,VSIDE(a5)
	bne.b	lu5
	lea	(VHOT,a5,d7.l),a3
	tst.b	(a3)
	bne.b	lu4			; it changed the last time: it is better in two steps
	move.l	d7,d3
	sub.l	VTOP(a5),d3
	cmp.l	VHEIGHT(a5),d3
	bcc.w	post
	move.l	d3,d1
	lsl.l	#2,d1
	add.l	d3,d1
	move.l	VCHANGED(a5),a0
	lsl.l	#5,d1
	lea	(a0,d3.l*2),a0
	add.l	d1,d0
	move.l	a0,12(a4)
	move.l	d0,8(a4)
	move.l	a4,-(sp)
	tst.l	16(a4)
	bne.b	lu3
	jsr	_v_lutC
	bra.b	lu3b
lu3:	jsr	_v_lutT
lu3b:	addq.l	#4,sp
	move.l	12(a4),a0
	move.w	(a0),d0
	cmp.w	#$ff,d0			; a lot of it
	shi	(a3)
	bra.w	post
lu4:	subq.b	#1,(a3)			; but look again now and then
	and.b	#$87,(a3)
lu5:	move.l	VLBUF(a5),a0
	lea	16(a0),a0
	move.l	a0,8(a4)
	move.l	a4,-(sp)
	tst.l	16(a4)
	bne.b	lu6
	jsr	_v_lutN
	bra.b	lu7
lu6:	jsr	_v_lutS
lu7:	addq.l	#4,sp
	moveq	#0,d0
	move.b	VDISP(a5),d0
	beq.w	lu9
	tst.b	COLLW(a5)		; and nobody asks for the collisions?
	bne.b	fg0
	move.b	VLR+$1b(a5),d1
	and.b	d0,d1
	beq.w	lu9			; and they are all in front
fg0:
; the foreground, only where there are sprites
	cmp.l	VSPRSET(a5),d0
	bne.b	fg1
	tst.l	VSPROK(a5)
	bne.b	fg2
fg1:	jsr	_vic_sprsetup
fg2:	move.l	VSPRLO(a5),d0
	move.l	VSPRHI(a5),d1
	subq.l	#1,d0			; one more, for the scroll
	moveq	#4,d2
	cmp.l	d2,d0
	bge.b	fg3
	move.l	d2,d0
fg3:	moveq	#44,d2
	cmp.l	d2,d1
	ble.b	fg4
	move.l	d2,d1
fg4:	sub.l	d0,d1
	ble.b	lu9
	move.l	VFG(a5),a3
	lea	(a3,d0.l*4),a3
	lea	(VKBUF-4,a5,d0.l),a2
	lea	(VCBUF-4,a5,d0.l),a0
	move.l	4(a4),a1		; font
	move.l	VVLP(a5),a6
	move.l	28(a6),a6		; masks
	moveq	#0,d2
	moveq	#0,d3
	move.b	VLR+$16(a5),d4
	lsr.b	#1,d4			; bit 3: multicolour
fg5:	move.b	(a0)+,d2
	move.b	(a2)+,d0
	moveq	#0,d3
	and.b	d4,d0
	move.b	(a1,d2.l*8),d3
	and.b	#8,d0
	beq.b	fg6
	add.l	#256,d3
fg6:	move.l	(a6,d3.l*8),d0
	subq.l	#1,d1
	move.l	d0,(a3)+
	tst.l	d1
	bne.b	fg5
lu9:
	tst.l	VSHADOW(a5)
	bne.w	dr1d
	move.l	VLBUF(a5),a2		; for the tests: somebody wants the sides too
	move.l	VBORD(a5),d2
	move.l	d2,(a2)
	move.l	d2,4(a2)
	move.l	d2,8(a2)
	move.l	d2,12(a2)
	move.l	d2,44*4(a2)
	move.l	d2,45*4(a2)
	move.l	d2,46*4(a2)
	move.l	d2,47*4(a2)
	bra.w	dr1d
dr0e:	move.l	VLATCH(a5),d0
	or.l	VIDLE(a5),d0
	beq.b	dr1
	jsr	_vic_latch
dr1:	move.l	VVLP(a5),a6
	move.l	VRC(a5),d0
	move.l	VFONTBASE(a5),a0
	lea	(a0,d0.l),a0
	move.l	a0,12(a6)		; FONT
	move.l	VBMPBASE(a5),a0
	lea	(a0,d5.l*8),a0
	add.l	d0,a0
	move.l	a0,16(a6)		; BMP
dr1b:
	clr.l	(a6)			; no log
	clr.l	4(a6)
	move.l	VNLOG(a5),d1
	bne.w	mklog
dr1c:
	move.b	#$ff,(VSOLID,a5,d7.l)
	move.l	a6,-(sp)
	jsr	_v_line
	addq.l	#4,sp
	tst.l	VNLOG(a5)
	beq.b	dr1d
	bsr.w	uselog
	move.l	VVLP(a5),a6
	move.l	32(a6),VBORD(a5)
dr1d:	move.l	VBORD(a5),d2
	move.l	VLBUF(a5),a2
	tst.b	VDISP(a5)
	beq.b	dr3
	bsr.w	spr
	move.l	VBORD(a5),d2
	move.l	VLBUF(a5),a2
	move.l	d2,(a2)			; not over the border
	move.l	d2,4(a2)
	move.l	d2,8(a2)
	move.l	d2,12(a2)
	move.l	d2,44*4(a2)
	move.l	d2,45*4(a2)
	move.l	d2,46*4(a2)
	move.l	d2,47*4(a2)
dr3:	tst.b	VSIDE(a5)
	beq.b	dr3b
	jsr	_vic_edges
	move.l	VLBUF(a5),a2
	bra.b	dr4
dr3b:	tst.l	VWIDE(a5)
	bne.b	dr4
	moveq	#15,d1			; 38 columns
	move.l	16(a2),d0
	and.l	d1,d0
	move.l	d2,d3
	and.l	d2,d1
	eor.l	d1,d3
	or.l	d3,d0
	move.l	d0,16(a2)
	move.l	42*4(a2),d0
	and.b	#$f0,d0
	or.l	d1,d0
	move.l	d0,42*4(a2)
	move.l	d2,43*4(a2)
dr4:	tst.l	VSHOW(a5)
	beq.w	post
	bsr.w	out
	bra.w	post
; the log for _v_line: the colours of the graphics count from the next cycle on
mklog:	move.l	VWL(a5),a1
	lea	VLOG(a5),a0
	move.l	a1,(a6)
ml1:	move.l	(a0)+,d0		; cycle, register, value, 0
	lsr.l	#8,d0
	move.l	d0,d2
	lsr.l	#8,d2
	and.l	#$ff,d2
	sub.l	#$20,d2
	bmi.b	ml4
	beq.b	ml2
	subq.l	#4,d2
	bgt.b	ml3
	add.l	#$10000,d0
ml2:	move.l	d0,(a1)+
ml3:	subq.l	#1,d1
	bne.b	ml1
	move.l	a1,4(a6)
	bra.w	dr1c
ml4:	moveq	#-10,d3
	cmp.l	d3,d2			; $D016
	beq.b	ml5
	moveq	#-14,d3
	cmp.l	d3,d2			; other letters: see vic_sides
	bne.b	ml3
ml5:
	add.l	#$10000,d0
	bra.b	ml2
; and after the line: what was written is there now.
uselog:	move.l	VNLOG(a5),d1
	move.l	d1,VKEYBAD(a5)
	lea	VLOG(a5),a0
	lea	VLR(a5),a1
	moveq	#0,d2
ul1:	move.w	(a0)+,d0
	move.b	d0,d2
	moveq	#0,d0
	move.b	(a0)+,d0
	addq.l	#1,a0
	cmp.b	#$24,d2
	bhi.b	ul3
	cmp.b	#$20,d2
	beq.b	ul2
	bcs.b	ul4
	moveq	#-1,d3
	move.l	d3,VLUTMODE(a5)
	bra.b	ul2
ul4:	cmp.b	#16,d2
	bcs.b	ul5
	cmp.b	#$12,d2
	beq.b	ul6			; not a register
	cmp.b	#$16,d2
	bne.b	ul3
	moveq	#7,d3
	and.l	d0,d3
	move.l	d3,VXS(a5)
	moveq	#1,d3
	move.l	d3,VDIRTY(a5)
	bra.b	ul2
ul5:
	btst	#0,d2
	beq.b	ul3
	move.l	d2,d3			; the line where a sprite begins
	moveq	#1,d4
	lsr.l	#1,d3
	lsl.l	d3,d4
	moveq	#0,d3
	move.b	(a1,d2.l),d3
	lea	(VYLIN,a5,d3.l),a3
	move.b	(a3),d3
	not.b	d4
	and.b	d4,d3
	move.b	d3,(a3)
	not.b	d4
	lea	(VYLIN,a5,d0.l),a3
	or.b	d4,(a3)
	bra.b	ul2
ul3:	clr.l	VSPROK(a5)
ul2:	move.b	d0,(a1,d2.l)
ul6:	subq.l	#1,d1
	bne.b	ul1
	move.l	d1,VNLOG(a5)
	move.l	d1,VDONE(a5)
	clr.b	VLOG20(a5)
	rts
border0:
	tst.l	VNLOG(a5)
	beq.b	border
	bsr.w	uselog
	moveq	#1,d0			; the drawing has not seen them
	move.l	d0,VDIRTY(a5)
border:	moveq	#0,d0
	move.b	VDISP(a5),d0
	beq.b	bd0
	move.l	d0,d1			; sprites behind the border: only to know if they touch
	subq.l	#1,d1
	and.l	d0,d1
	beq.b	bd0			; only one
	move.b	#$ff,(VSOLID,a5,d7.l)
	move.l	VFG(a5),a0
	moveq	#23,d1
	moveq	#0,d0
bdf:	move.l	d0,(a0)+
	move.l	d0,(a0)+
	subq.l	#1,d1
	bpl.b	bdf
	bsr.w	spr
	tst.l	VSHOW(a5)
	beq.w	post
bd0:	tst.l	VSHOW(a5)
	beq.w	post
	moveq	#15,d0
	and.b	VLR+$20(a5),d0
	lea	(VSOLID,a5,d7.l),a0
	cmp.b	(a0),d0
	beq.b	post			; it is there already
	move.b	d0,(a0)
	clr.l	(VLINESIG,a5,d7.l*4)	; and what was there is not
	move.l	VLBUF(a5),a2
	move.l	VBORD(a5),d2
	moveq	#23,d0
	move.l	a2,a0
bd1:	move.l	d2,(a0)+
	subq.l	#1,d0
	move.l	d2,(a0)+
	tst.l	d0
	bpl.b	bd1
	bsr.w	out
; the rest of the line
post:	tst.b	VN17(a5)
	beq.b	po0
	move.b	VM17(a5),d0
	clr.b	VN17(a5)
	or.b	d0,VEXPF(a5)
	move.b	VV17(a5),VLR+$17(a5)
po0:	tst.b	VSIDE(a5)
	beq.b	po0b
	jsr	_vic_late
	move.l	VBAD(a5),d6
	tst.l	d0
	beq.b	po0b
	moveq	#40,d0			; this line has not shown anything
	sub.l	d0,d5
po0b:	moveq	#0,d1
	move.b	d7,d1
	move.b	VDMA(a5),d2
	move.b	(VYLIN,a5,d1.l),d4	; the sprites that begin here
	move.b	d2,d0
	not.b	d0
	and.b	d4,d0
	and.b	VLR+$15(a5),d0
	beq.b	po2
	or.b	d0,d2
	or.b	d0,VEXPF(a5)
	move.b	d2,VDMA(a5)
	lea	VMCBASE(a5),a0
po1:	lsr.b	#1,d0
	bcc.b	po1b
	clr.b	(a0)
po1b:	addq.l	#1,a0
	tst.b	d0
	bne.b	po1
po2:	moveq	#0,d3
	move.b	VRC+3(a5),d3
	tst.l	VDISPLAY(a5)
	beq.b	po3
	moveq	#40,d0
	add.l	d0,d5
	move.l	d5,VVC(a5)
	cmp.b	#7,d3
	bne.b	po4
	move.l	d5,VVCBASE(a5)
	move.l	d6,VDISPLAY(a5)		; it goes on only if it is a bad line
	beq.b	po5
	moveq	#0,d3
	move.l	d3,VRC(a5)
	bra.b	po5
po4:	addq.l	#1,d3
	move.l	d3,VRC(a5)
	bra.b	po5
po3:	cmp.b	#7,d3
	bne.b	po5
	move.l	d5,VVCBASE(a5)
po5:	move.b	d2,d0
	clr.b	VENDS(a5)
	or.b	VDISP(a5),d0
	beq.w	fin			; no sprites
	move.b	VLR+$17(a5),d0
	and.b	d2,d0
	eor.b	d0,VEXPF(a5)
	and.b	d2,VDISP(a5)
	and.b	d2,d4
	or.b	d4,VDISP(a5)
	tst.b	d2
	beq.w	fin
; read them. d2 = which, a2 = pointers, a3 = data, a4 = counters
	move.l	VMCBASE(a5),VMC(a5)
	moveq	#0,d4			; ends
	move.l	VMCBASE+4(a5),VMC+4(a5)
	move.l	VSPRBASE(a5),a2
	lea	VSDAT(a5),a3
	lea	VMC(a5),a4
	and.l	#255,d2
	moveq	#1,d6
	move.l	RAM(a5),a6
	add.l	VLBANK(a5),a6
	moveq	#0,d7
f1:	lsr.l	#1,d2
	bcc.b	f2
	moveq	#0,d0
	move.b	(a2),d0
	move.b	(a4),d7
	lsl.l	#6,d0
	cmp.b	#60,d7
	bne.b	f3
	or.l	d6,d4
f3:	move.l	d0,d1
	and.l	#$3000,d1
	cmp.l	#$1000,d1
	beq.b	from
	lea	(a6,d0.l),a0
f4:	cmp.b	#61,d7
	bhi.b	fwrap
	move.l	(a0,d7.l),d0		; it reads one more
	addq.l	#3,d7
	clr.b	d0
	and.l	#63,d7
	move.l	d0,(a3)
f5:	move.b	d7,(a4)
f2:	addq.l	#1,a2
	addq.l	#4,a3
	addq.l	#1,a4
	add.l	d6,d6
	tst.l	d2
	bne.b	f1
	move.b	d4,VENDS(a5)
fin:	moveq	#LCYC,d0
	clr.b	VOP(a5)
	tst.b	VLATE(a5)
	beq.b	fin2
	clr.b	VLATE(a5)
	moveq	#1,d1
	move.l	d1,VDISPLAY(a5)
fin2:
	moveq	#99,d1
	add.l	VT0(a5),d0
	move.l	d1,VBAFROM(a5)
	move.l	d0,VT(a5)
	moveq	#1,d0
	move.l	d0,VCYC(a5)
	rts
from:	btst	#6,VLBANK+2(a5)		; in banks 0 and 2 the VIC sees the characters
	bne.b	fram
	move.l	CHR(a5),a0
	and.l	#$fff,d0
	add.l	d0,a0
	bra.b	f4
fram:	lea	(a6,d0.l),a0
	bra.b	f4
fwrap:	moveq	#0,d0
	moveq	#2,d1
fw1:	lsl.l	#8,d0
	move.b	(a0,d7.l),d0
	addq.l	#1,d7
	and.l	#63,d7
	subq.l	#1,d1
	bpl.b	fw1
	lsl.l	#8,d0
	move.l	d0,(a3)
	bra.b	f5

; lbuf to the screen; d7 = raster
	cnop	0,8
out:	move.l	VSHADOW(a5),d0
	beq.b	ou2
	move.l	d7,d3
	sub.l	VTOP(a5),d3
	cmp.l	VHEIGHT(a5),d3
	bcc.b	ou9
	move.l	d3,d1
	lsl.l	#2,d1
	add.l	d3,d1
	lsl.l	#5,d1			; 160 bytes each
	add.l	d1,d0
	move.l	d0,-(sp)
	pea	16(a2)
	jsr	_v_diff
	addq.l	#8,sp
	tst.l	d0
	beq.b	ou9
	move.l	VCHANGED(a5),a0
	lea	(a0,d3.l*2),a0
	move.w	(a0),d1
	or.w	d0,d1
	move.w	d1,(a0)
ou9:	rts
ou2:	move.l	a2,-(sp)
	move.l	d7,-(sp)
	move.l	VSHOW(a5),a0
	jsr	(a0)
	addq.l	#8,sp
	rts

; int vic_early(void): the line that is being drawn, before it ends. 0 = it could not
_vic_early:
	movem.l	d2-d7/a2-a6,-(sp)
	lea	_C,a5
	bsr.w	line
	movem.l	(sp)+,d2-d7/a2-a6
	rts
; void v_sprites(void): the sprites of V.disp in lbuf
_v_sprites:
	movem.l	d2-d7/a2-a6,-(sp)
	lea	_C,a5
	bsr.b	spr
	movem.l	(sp)+,d2-d7/a2-a6
	rts
; keeps d5-d7, a5. a6: how to draw them
	cnop	0,16
spr:	movem.l	d5-d7,-(sp)
	moveq	#0,d0
	move.b	VDISP(a5),d0
	cmp.l	VSPRSET(a5),d0
	bne.b	sr1
	tst.l	VSPROK(a5)
	bne.b	sr2
sr1:	jsr	_vic_sprsetup
sr2:	moveq	#0,d7
	move.b	VSPRVIS(a5),d7
	beq.w	sr9
	lea	_v_sprite,a6
	move.l	VSPRHI(a5),d1
	move.l	VSPRLO(a5),d0
	tst.b	COLLW(a5)
	bne.b	sr2b
	move.b	VLR+$1b(a5),d2		; nobody asks what they touch: it is quicker
	and.b	d7,d2
	beq.b	sr6			; and no one is behind the graphics
	bra.b	sr3b
sr2b:
	move.l	VSPM(a5),a0
	sub.l	d0,d1
	moveq	#0,d2
	lea	(a0,d0.l*4),a0
sr3:	move.l	d2,(a0)+
	subq.l	#1,d1
	bgt.b	sr3
	move.l	VSPRHI(a5),d1
sr3b:	move.l	VXS(a5),d3		; the scroll moves the foreground too
	beq.b	sr6
	lsl.l	#2,d3
	moveq	#44,d2
	cmp.l	d2,d1
	ble.b	sr4
	move.l	d2,d1
sr4:	moveq	#4,d2
	cmp.l	d2,d0
	bge.b	sr4b
	move.l	d2,d0
sr4b:	sub.l	d0,d1
	ble.b	sr6
	move.l	VFG(a5),a0
	moveq	#32,d4
	lea	(a0,d0.l*4),a0
	sub.l	d3,d4
	moveq	#0,d5
	cmp.l	d2,d0
	beq.b	sr5
	move.l	-4(a0),d5
	lsl.l	d4,d5
sr5:	move.l	(a0),d0
	move.l	d0,d2
	lsr.l	d3,d0
	lsl.l	d4,d2
	or.l	d5,d0
	move.l	d2,d5
	move.l	d0,(a0)+
	subq.l	#1,d1
	bgt.b	sr5
; from 7 to 0, for the priority. d6 = who touches (graphics << 8 | sprites)
sr6:	moveq	#0,d6
	moveq	#7,d5
	lea	VDESC+7*48(a5),a2
	lea	VSDAT+7*4(a5),a3
sr7:	btst	d5,d7
	beq.b	sr8
	move.l	(a3),d0
	beq.b	sr8			; it is empty
	clr.l	40(a2)
	clr.l	44(a2)
	tst.b	COLLW(a5)
	bne.b	sr7a
	lea	_v_spritef,a6		; in front of the graphics
	tst.l	36(a2)
	beq.b	sr7a
	lea	_v_spritep,a6		; or behind
sr7a:	btst	d5,VSPRWIDE(a5)
	bne.b	wide
	move.l	a2,-(sp)
	jsr	(a6)
	addq.l	#4,sp
	move.l	40(a2),d0
	move.l	44(a2),d1
sr7b:	tst.l	d1
	beq.b	sr7c
	bset	d5,d6
sr7c:	tst.l	d0
	beq.b	sr8
	moveq	#8,d1
	add.l	d5,d1
	bset	d1,d6
sr8:	lea	-48(a2),a2
	subq.l	#4,a3
	subq.l	#1,d5
	bpl.b	sr7
	move.l	d6,d0
	and.l	#255,d0
	beq.b	sr8b
	move.l	d0,-(sp)
	jsr	_vic_touch
	addq.l	#4,sp
sr8b:	lsr.l	#8,d6
	beq.b	sr9
	move.l	d6,-(sp)
	jsr	_vic_hit
	addq.l	#4,sp
sr9:	movem.l	(sp)+,d5-d7
	rts
; twice as wide: two halves
wide:	move.l	VXHI(a5),a0
	btst	d5,VSPRMC(a5)
	beq.b	wi1
	move.l	VXMC(a5),a0
wi1:	subq.l	#8,sp
	moveq	#0,d1
	move.l	sp,a4
	move.b	(a3),d1
	move.w	(a0,d1.l*2),(a4)
	move.b	1(a3),d1
	move.w	(a0,d1.l*2),2(a4)
	move.b	2(a3),d1
	move.w	(a0,d1.l*2),4(a4)
	move.l	a4,12(a2)
	move.l	a2,-(sp)
	jsr	(a6)
	addq.l	#4,sp
	move.l	40(a2),d2
	move.l	44(a2),d3
	btst	d5,VSPRVIS2(a5)
	beq.b	wi2
	lea	8*48(a2),a4
	lea	3(sp),a0
	clr.l	40(a4)
	clr.l	44(a4)
	move.l	a0,12(a4)
	move.l	a4,-(sp)
	jsr	(a6)
	addq.l	#4,sp
	or.l	40(a4),d2
	or.l	44(a4),d3
wi2:	addq.l	#8,sp
	move.l	d2,d0
	move.l	d3,d1
	bra.w	sr7b
	end
