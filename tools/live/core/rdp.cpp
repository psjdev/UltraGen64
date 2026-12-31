// The RDP's work as far as UltraGen64 asks for it: rectangles in copy mode through a palette, and filled ones, into 16-bit
// pictures. ares itself leaves all drawing to the graphics card (paraLLEl-RDP), which a page can't have.
static u8 tmem[4096]; static u16 colors[256];
static struct { u32 line, at, sl, tl; } tiles[8];
static auto inside(s32& x0, s32& y0, s32& x1, s32& y1, const RDP::Scissor& s) -> void {
  x0 = max<s32>(x0, u32(s.x.hi) >> 2); y0 = max<s32>(y0, u32(s.y.hi) >> 2); x1 = min<s32>(x1, (s32(u32(s.x.lo)) >> 2) - 1); y1 = min<s32>(y1, (s32(u32(s.y.lo)) >> 2) - 1);
}
auto RDP::setTile() -> void { auto& t = tiles[tile.index]; t.line = tile.line * 8; t.at = tile.address * 8; }
auto RDP::setTileSize() -> void { auto& t = tiles[tileSize.index]; t.sl = tileSize.s.lo >> 2; t.tl = tileSize.t.lo >> 2; }
auto RDP::loadTile() -> void {
  auto& l = load_.tile; auto& t = tiles[l.index]; t.sl = l.s.lo >> 2; t.tl = l.t.lo >> 2; if(set.texture.size != 1) return;
  for(u32 y = t.tl; y <= l.t.hi >> 2; y++) for(u32 x = t.sl; x <= l.s.hi >> 2; x++)
    tmem[t.at + (y - t.tl) * t.line + x - t.sl & 4095] = rdram.ram.read<Byte>(set.texture.dramAddress + y * (set.texture.width + 1) + x, RBusDevice::DP_DRAW);
}
auto RDP::loadTLUT() -> void {
  u32 to = tiles[tlut.index].at / 8, n = (tlut.s.hi >> 2) - (tlut.s.lo >> 2) + 1, from = set.texture.dramAddress + (tlut.s.lo >> 2) * 2;
  for(u32 i = 0; i < n; i++) if(to + i >= 256 && to + i < 512) colors[to + i - 256] = rdram.ram.read<Half>(from + i * 2, RBusDevice::DP_DRAW);
}
auto RDP::textureRectangle() -> void {
  if(set.color.size != 2) return; auto& t = tiles[rectangle.tile]; u32 w = set.color.width + 1;
  s32 left = rectangle.x.hi >> 2, top = rectangle.y.hi >> 2, x0 = left, y0 = top, x1 = rectangle.x.lo >> 2, y1 = rectangle.y.lo >> 2; inside(x0, y0, x1, y1, scissor);
  s32 s = s16(rectangle.s.i) >> 5, v = s16(rectangle.t.i), dv = s16(rectangle.t.f);
  for(s32 y = y0; y <= y1; y++) {
    u32 row = t.at + ((v + (dv * (y - top) >> 5) >> 5) - t.tl) * t.line + s - t.sl - left, to = set.color.dramAddress + y * w * 2;
    for(s32 x = x0; x <= x1; x++) rdram.ram.write<Half>(to + x * 2, colors[tmem[row + x & 4095]], RBusDevice::DP_DRAW);
  }
}
auto RDP::fillRectangle() -> void {
  if(set.color.size != 2) return; u32 w = set.color.width + 1;
  s32 x0 = fillRectangle_.x.hi >> 2, y0 = fillRectangle_.y.hi >> 2, x1 = fillRectangle_.x.lo >> 2, y1 = fillRectangle_.y.lo >> 2; inside(x0, y0, x1, y1, scissor);
  for(s32 y = y0; y <= y1; y++) for(s32 x = x0; x <= x1; x++) rdram.ram.write<Half>(set.color.dramAddress + (y * w + x) * 2, u32(set.fill.color) >> (x & 1 ? 0 : 16), RBusDevice::DP_DRAW);
}
