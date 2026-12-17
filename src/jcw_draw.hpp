#ifndef JCW_DRAW_HPP
#define JCW_DRAW_HPP
namespace jcw {
// Compact RGBA8888 (transparent background), row stride 1280*4; caller owns 1280*480*4 bytes.
// Use one serialized render thread. No vehicle, graphics or font-library dependencies.
struct View {
  double v[48];
  bool ok[48];
  double history[20];
  bool historyOk[20];
};
// 0/1 coolant/oil, 2/3 pedals, 4 gear, 5 rpm, 6 LOAD, 7 boost,
// 8/9 lat/lon, 10..13 peak brake/left/accel/right, 14 hot, 15 progress,
// 16 EST, 17 pressure, 18 volts, 19 runtime min, 20 tank, 21 speed avg,
// 22 consumption avg, 23 litres, 24 intake, 25 raw level mm,
// 26 km, 27 min, 28 speed, 29..33 STFT/LTFT/cat/MAF/lambda,
// 34 estimated trip, 36 partial fuel (internal only, fixed labels),
// 38 steer, 40/41 cabin/evaporator. History indices 0..15 oldest to newest.
void draw(int screen, const View &, unsigned char *rgb);
} // namespace jcw
#endif
