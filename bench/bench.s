; bench.s - C64BENCH: ten scenes of 100 frames, each one works a part of the machine.
; For emulators: $02F0 = the scene now, $02F1 = "BEN". Assemble with ca65
	.setcpu "6502"
frame	= $fb
scene	= $fc
cnt	= $fd
tmp	= $fe
ptr	= $f8
off	= $f7
VEC	= $f0			; the raster interrupt of the scene
	.segment "CODE"
	.word $0801
	.org $0801
	.word nx
	.word 10
	.byte $9e,"2061",0
nx:	.word 0
start:	sei
	lda #$35
	sta $01
	lda #$7f
	sta $dc0d
	sta $dd0d
	lda $dc0d
	lda $dd0d
	lda #'B'
	sta $02f1
	lda #'E'
	sta $02f2
	lda #'N'
	sta $02f3
	lda #<irq
	sta $fffe
	lda #>irq
	sta $ffff
	lda #<nmi
	sta $fffa
	lda #>nmi
	sta $fffb
	lda #0
	sta scene
again:	sei
	ldx #$ff
	txs
	lda #0
	sta $d015
	sta $d01a
	sta $dc0e
	lda #$7f
	sta $dc0d
	lda $dc0d
	jsr plain
	lda scene
	sta $02f0
	asl
	tax
	lda names,x
	sta ptr
	lda names+1,x
	sta ptr+1
	ldy #15
nm:	lda (ptr),y
	and #$3f
	sta $0400+12,y
	lda #1
	sta $d800+12,y
	dey
	bpl nm
	lda #<last
	sta VEC
	lda #>last
	sta VEC+1
	lda #251
	sta $d012
	lda $d011
	and #$7f
	sta $d011
	lda #1
	sta $d01a
	sta $d019
	lda #100
	sta cnt
	lda #0
	sta frame
	sta off
	lda scene
	asl
	tax
	lda setups,x
	sta ptr
	lda setups+1,x
	sta ptr+1
	jsr go
	cli
wait:	lda frame			; the usual loop
	beq wait
	dec frame
	inc off
	lda scene
	asl
	tax
	lda works,x
	sta ptr
	lda works+1,x
	sta ptr+1
	jsr go
	dec cnt
	bne wait
	ldx scene
	inx
	cpx #SCENES
	bne s1
	ldx #0
s1:	stx scene
	jmp again
go:	jmp (ptr)

irq:	pha
	txa
	pha
	tya
	pha
	lda $dc0d
	bmi ciairq
	inc $d019
	jmp (VEC)
last:	inc frame
irqend:	pla
	tay
	pla
	tax
	pla
	rti
ciairq:	inc $0400
	jmp irqend
nmi:	rti

; a page of text in multicolour
plain:	lda #$1b
	sta $d011
	lda #$08
	sta $d016
	lda #$15
	sta $d018
	lda #$03
	sta $dd00
	lda #0
	sta $d020
	lda #6
	sta $d021
	lda #11
	sta $d022
	lda #14
	sta $d023
	ldx #0
pl1:	txa
	and #$3f
	sta $0400,x
	sta $0500,x
	sta $0600,x
	sta $06e8,x
	txa
	and #15
	sta $d800,x
	sta $d900,x
	sta $da00,x
	sta $dae8,x
	inx
	bne pl1
	ldx #39
	lda #32
pl2:	sta $0400,x
	dex
	bpl pl2
nothing: rts

; 1: smooth scroll, and the whole screen every 8 frames
scroll:	lda off
	and #7
	eor #7
	ora #$10
	sta $d016
	and #7
	cmp #7
	beq sc0
	rts
sc0:	ldx #0
sc1:
	.repeat 24,I
	lda $0429+I*40,x
	sta $0428+I*40,x
	.endrepeat
	inx
	cpx #39
	beq sc9
	jmp sc1
sc9:	rts

; 2: bitmap in multicolour, with some of it different every frame
bmset:	lda #$3b
	sta $d011
	lda #$18
	sta $d016
	sta $d018
	lda #$20
	sta ptr+1
	ldy #0
	sty ptr
bs1:	tya
	eor ptr+1
	sta (ptr),y
	iny
	bne bs1
	inc ptr+1
	lda ptr+1
	cmp #$40
	bne bs1
	rts
bmwork:	ldx off
	ldy #0
bw1:	txa
	sta $2800,y
	sta $2900,y
	eor #$ff
	sta $2a00,y
	inx
	iny
	bne bw1
	rts

; 3: eight sprites in multicolour over the text
spset:	lda #$18
	sta $d016
	ldx #0
ss1:	txa
	eor #$5a
	ora #$22
	sta $3000,x
	inx
	bne ss1
	ldx #7
ss2:	lda #$c0
	sta $07f8,x
	txa
	ora #1
	sta $d027,x
	dex
	bpl ss2
	lda #$ff
	sta $d015
	sta $d01c
	lda #0
	sta $d017
	sta $d01d
	sta $d010
	sta $d01b
	lda #2
	sta $d025
	lda #7
	sta $d026
spmove:	ldx #7
sm1:	txa
	asl
	tay
	asl
	asl
	asl
	asl
	clc
	adc off
	sta $d000,y
	lda off
	asl
	and #$7f
	clc
	adc ys,x
	sta $d001,y
	dex
	bpl sm1
	rts
ys:	.byte 60,63,66,69,72,75,78,81

; 4: six rows of eight sprites
muxset:	jsr spset
	lda #<mux
	sta VEC
	lda #>mux
	sta VEC+1
	lda #0
	sta tmp
	lda #50
	sta $d012
	rts
mux:	ldx tmp
	lda mxy,x
	ldy #14
mx1:	sta $d001,y
	dey
	dey
	bpl mx1
	inx
	cpx #6
	bne mx2
	inc frame
	ldx #0
mx2:	stx tmp
	lda mxi,x
	sta $d012
	jmp irqend
mxy:	.byte 60,90,120,150,180,210
mxi:	.byte 50,82,112,142,172,202
muxwrk:	ldx #7
mw1:	txa
	asl
	tay
	lda $d000,y
	clc
	adc #1
	sta $d000,y
	dex
	bpl mw1
	rts

; 5: a colour on every line
bars:	ldx #50
	ldy #0
ba1:	cpx $d012
	bne ba1
	lda cols,y
	sta $d020
	sta $d021
	iny
	cpy #16
	bne ba2
	ldy #0
ba2:	inx
	cpx #250
	bne ba1
	rts
cols:	.byte 0,6,11,4,14,5,3,13,7,1,7,13,3,5,14,4

; 6: only the processor
calc:	lda #0
	sta ptr
	lda #$40
	sta ptr+1
	ldx #6
ca1:	ldy #0
ca2:	lda (ptr),y
	clc
	adc off
	rol
	eor $3000,y
	sta (ptr),y
	iny
	bne ca2
	inc ptr+1
	dex
	bne ca1
	ldx #150
ca3:	lda $3000,x
	jsr mul
	sta $3000,x
	dex
	bne ca3
	rts
mul:	sta tmp
	lda #0
	ldy #4
mu1:	asl
	asl tmp
	bcc mu2
	clc
	adc #13
mu2:	dey
	bne mu1
	rts

; 7: interrupts of a timer, and the ports
ciaset:	lda #<600
	sta $dc04
	lda #>600
	sta $dc05
	lda #$81
	sta $dc0d
	lda #$11
	sta $dc0e
	rts
ciawrk:	ldx #100
cw1:	lda #$fe
	sta $dc00
	lda $dc01
	sta $0402
	lda $dc00
	sta $0403
	lda $dc04
	sta $0404
	dex
	bne cw1
	rts

; 8: FLI, a bad line on every line
fliset:	jsr bmset
	ldx #0
fs1:	txa
	.repeat 4,I
	sta $0400+I*$100,x
	sta $0800+$4000+I*$100,x
	.endrepeat
	inx
	bne fs1
	rts
fli:	ldy #0
fl0:	lda $d012
	cmp #55
	bne fl0
	ldx #8				; wait until the first one is written in cycle 14
fl2:	dex
	bne fl2
	nop
	.repeat 128,I
	lda #$18 | ((I & 1) * $e0)
	sta $d018
	lda #$38 | ((58+I) & 7)
	sta $d011
	nop
	nop
	nop
	nop
	bit $02
	.endrepeat
	rts
; 9: a lot of everything
allset:	jsr spset
	lda #$ff
	sta $d017
	sta $d01d
	lda #$1c
	sta $d018			; characters at $3000
	rts
allwrk:	jsr spmove
	lda off
	and #7
	ora #$10
	sta $d016
	ldx #0
al1:	inc $3000,x
	inx
	bne al1
al2:	txa
	adc off
	sta $0450,x
	sta $0550,x
	eor #$0f
	sta $d850,x
	inx
	bne al2
	rts

SCENES	= 10
setups:	.word nothing,nothing,bmset,spset,muxset,nothing,nothing,ciaset,fliset,allset
works:	.word nothing,scroll,bmwork,spmove,muxwrk,bars,calc,ciawrk,fli,allwrk
names:	.word n0,n1,n2,n3,n4,n5,n6,n7,n8,n9
n0:	.byte "TEXT            "
n1:	.byte "SMOOTH SCROLL   "
n2:	.byte "BITMAP          "
n3:	.byte "8 SPRITES       "
n4:	.byte "48 SPRITES      "
n5:	.byte "COLOUR BARS     "
n6:	.byte "PROCESSOR       "
n7:	.byte "TIMERS          "
n8:	.byte "FLI             "
n9:	.byte "EVERYTHING      "
