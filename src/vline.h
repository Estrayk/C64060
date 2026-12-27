struct vline {          /* offsets known to vicline.asm */
	const void *log, *logend; u32 *dst; const u8 *font, *bmp; u32 *lat, *fgm; const u32 *tab;
	u32 bord, bg[4], xb, xs, end, cyc, mode; u8 r11, r16, pad[2]; const u32 *rep; u32 *run; u32 prev; const u8 **ptrs;
};
void v_line(struct vline *);
void v_latch(const u8 *, const u8 *, u32 *, const u32 *);
void v_modes(struct vline *);
struct vspr { u32 *line; const u32 *fg; u32 *spm; const u8 *data; const u32 *tab; u32 x, c1, c2, c3, pri, fgc, spc; };
void v_sprite(struct vspr *);
void v_sprites(void); int vic_early(void); int v_diff(const u32 *, u32 *);
void v_flatch(const u8 *, const u8 *, u32 *, const u32 *, void *, int);
