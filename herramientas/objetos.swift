// objetos.swift <out dir>: models every item of the game from simple shapes,
// with one shared set of textures. Nothing here comes from anywhere else.
import Foundation
import CoreGraphics
import CoreText
import ImageIO

let out = CommandLine.arguments[1]
let N = 2048, C = 256
typealias RGB = (Double, Double, Double)
func ctx() -> CGContext {
    let c = CGContext(data: nil, width: N, height: N, bitsPerComponent: 8, bytesPerRow: N*4, space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!
    c.translateBy(x: 0, y: CGFloat(N)); c.scaleBy(x: 1, y: -1); return c
}
let D = ctx(), H = ctx(), O = ctx(), A = ctx()
var cells: [String: Int] = [:]
var cur = 0
func fill(_ c: CGContext, _ p: CGPath, _ k: RGB) { c.setFillColor(red: k.0, green: k.1, blue: k.2, alpha: 1); c.addPath(p); c.fillPath() }
func place(_ p: CGPath) -> CGPath { var t = CGAffineTransform(translationX: CGFloat(cur%8*C), y: CGFloat(cur/8*C)); return p.copy(using: &t)! }
func R(_ x: Double, _ y: Double, _ w: Double, _ h: Double, _ r: Double = 0) -> CGPath { CGPath(roundedRect: CGRect(x: x, y: y, width: w, height: h), cornerWidth: min(r, w/2, h/2), cornerHeight: min(r, w/2, h/2), transform: nil) }
func E(_ x: Double, _ y: Double, _ r: Double) -> CGPath { CGPath(ellipseIn: CGRect(x: x-r, y: y-r, width: 2*r, height: 2*r), transform: nil) }
// paint a shape in the current cell: color, height 0-1, roughness, metal, glow
func paint(_ p: CGPath, _ col: RGB, h: Double? = nil, r: Double? = nil, m: Double = 0, glow: RGB? = nil) {
    let q = place(p)
    fill(D, q, col)
    if let h = h { fill(H, q, (h, h, h)) }
    if let r = r { fill(O, q, (1, r, m)) }
    fill(A, q, glow ?? (0, 0, 0))
}
func cell(_ n: String, _ col: RGB, r: Double, m: Double = 0, glow: RGB? = nil, _ f: () -> Void = {}) {
    cells[n] = cur
    for c in [D, H, O, A] { c.saveGState(); c.clip(to: CGRect(x: cur%8*C, y: cur/8*C, width: C, height: C)) }
    paint(R(0, 0, 256, 256), col, h: 0.5, r: r, m: m, glow: glow)
    f()
    for c in [D, H, O, A] { c.restoreGState() }
    cur += 1
}
func text(_ s: String, _ x: Double, _ y: Double, _ size: Double, _ col: RGB, glow: RGB? = nil, center: Bool = true) {
    let f = CTFontCreateWithName("HelveticaNeue-CondensedBold" as CFString, size, nil)
    let a = NSAttributedString(string: s, attributes: [NSAttributedString.Key(kCTFontAttributeName as String): f, NSAttributedString.Key(kCTForegroundColorFromContextAttributeName as String): true])
    let l = CTLineCreateWithAttributedString(a), w = CTLineGetTypographicBounds(l, nil, nil, nil)
    for (c, k) in [(D, col), (A, glow ?? (0, 0, 0))] {
        c.saveGState(); c.translateBy(x: CGFloat(cur%8*C)+(center ? x-w/2 : x), y: CGFloat(cur/8*C)+y); c.scaleBy(x: 1, y: -1)
        c.textPosition = .zero; c.setFillColor(red: k.0, green: k.1, blue: k.2, alpha: 1); CTLineDraw(l, c); c.restoreGState()
    }
}
func frame(_ dark: RGB, _ w: Double = 10) {      // a groove and corner screws
    let g = CGMutablePath(); g.addPath(R(w, w, 256-2*w, 256-2*w, 14)); let i = R(w+7, w+7, 242-2*w, 242-2*w, 10)
    paint(g, dark, h: 0.32, r: 0.7); _ = i
}
func screws(_ e: Double = 26) { for (x, y) in [(e, e), (256-e, e), (e, 256-e), (256-e, 256-e)] { paint(E(x, y, 9), (0.25, 0.25, 0.26), h: 0.72, r: 0.35, m: 1); paint(R(x-7, y-1.5, 14, 3), (0.06, 0.06, 0.06), h: 0.4, r: 0.6) } }
func hazard(_ y: Double, _ h: Double, _ a: RGB = (0.86, 0.6, 0.05), _ b: RGB = (0.05, 0.05, 0.05)) {
    paint(R(0, y, 256, h), a, h: 0.52, r: 0.6)
    for i in -2..<9 { let p = CGMutablePath(); let x = Double(i)*42; p.move(to: CGPoint(x: x, y: y+h)); p.addLine(to: CGPoint(x: x+21, y: y+h)); p.addLine(to: CGPoint(x: x+21+h, y: y)); p.addLine(to: CGPoint(x: x+h, y: y)); p.closeSubpath()
        let q = place(p); for (c, k) in [(D, b)] { c.saveGState(); c.clip(to: CGRect(x: Double(cur%8*C), y: Double(cur/8*C)+y, width: 256, height: h)); fill(c, q, k); c.restoreGState() } }
}
func cross(_ x: Double, _ y: Double, _ s: Double, _ col: RGB, glow: RGB? = nil) {
    paint(R(x-s/6, y-s/2, s/3, s, 3), col, h: 0.6, r: 0.45, glow: glow); paint(R(x-s/2, y-s/6, s, s/3, 3), col, h: 0.6, r: 0.45, glow: glow)
}
let steel: RGB = (0.42, 0.43, 0.45), dark: RGB = (0.07, 0.075, 0.08), olive: RGB = (0.17, 0.2, 0.1), white: RGB = (0.78, 0.78, 0.75)

cell("steel", steel, r: 0.38, m: 1)
cell("dark", dark, r: 0.5, m: 0.4)
cell("brass", (0.72, 0.48, 0.16), r: 0.28, m: 1)
cell("copper", (0.62, 0.3, 0.17), r: 0.3, m: 1)
cell("olive", olive, r: 0.65, m: 0.1) { paint(R(12, 12, 232, 232, 12), (0.19, 0.22, 0.11), h: 0.6, r: 0.62); }
cell("bullets", olive, r: 0.62, m: 0.1) {
    paint(R(12, 12, 232, 232, 12), (0.2, 0.23, 0.12), h: 0.6, r: 0.6)
    paint(R(12, 150, 232, 40), (0.8, 0.6, 0.08), h: 0.6, r: 0.55); text("BALAS", 128, 118, 74, (0.85, 0.82, 0.68)); text("7,62 mm · 50", 128, 181, 30, (0.08, 0.08, 0.06)); screws()
}
cell("red", (0.5, 0.03, 0.025), r: 0.42) { for i in 0..<16 { paint(R(Double(i)*16+5, 0, 5, 256), (0.42, 0.025, 0.02), h: 0.42, r: 0.5) } }
cell("shellbox", (0.45, 0.05, 0.035), r: 0.75) {
    paint(R(0, 60, 256, 110), (0.82, 0.76, 0.6), h: 0.52, r: 0.8); text("CARTUCHOS", 128, 112, 48, (0.35, 0.03, 0.02)); text("CALIBRE 12 · 20 UDS", 128, 152, 24, (0.1, 0.09, 0.08)); hazard(214, 26)
}
cell("rocket", (0.3, 0.33, 0.27), r: 0.5, m: 0.3) {
    paint(R(0, 0, 256, 34), (0.75, 0.55, 0.05), h: 0.55, r: 0.5); paint(R(0, 120, 256, 8), dark, h: 0.3, r: 0.6); paint(R(0, 226, 256, 30), dark, h: 0.55, r: 0.4, m: 1); text("AT-9", 64, 190, 44, (0.8, 0.8, 0.72)); text("AT-9", 192, 190, 44, (0.8, 0.8, 0.72))
}
cell("warhead", (0.55, 0.05, 0.03), r: 0.35, m: 0.1)
cell("crate", (0.2, 0.22, 0.14), r: 0.7, m: 0.1) {
    for i in 0..<4 { paint(R(4, Double(i)*64+4, 248, 56, 4), (0.23, 0.25, 0.15), h: 0.62, r: 0.7) }
    text("COHETES", 128, 112, 62, (0.85, 0.8, 0.62)); hazard(196, 36); screws(20)
}
cell("cell", (0.1, 0.13, 0.17), r: 0.35, m: 0.8) {
    paint(R(14, 14, 228, 228, 18), (0.16, 0.2, 0.26), h: 0.62, r: 0.35, m: 0.8); paint(R(44, 52, 168, 152, 14), (0.01, 0.03, 0.04), h: 0.3, r: 0.15)
    for i in 0..<6 { paint(R(56, 64+Double(i)*22, 144, 13, 4), (0.3, 0.95, 0.75), h: 0.4, r: 0.2, glow: (0.25, 0.95, 0.65)) }
    text("PLASMA", 128, 42, 28, (0.7, 0.85, 0.9))
}
cell("medkit", white, r: 0.4) {
    paint(R(8, 8, 240, 240, 22), (0.84, 0.84, 0.8), h: 0.62, r: 0.36); paint(E(128, 120, 84), (0.7, 0.03, 0.025), h: 0.66, r: 0.4); cross(128, 120, 112, (0.93, 0.93, 0.9)); text("PRIMEROS AUXILIOS", 128, 236, 23, (0.25, 0.03, 0.02))
}
cell("white", white, r: 0.4) { paint(R(8, 8, 240, 240, 22), (0.84, 0.84, 0.8), h: 0.6, r: 0.36) }
cell("berserk", (0.05, 0.05, 0.055), r: 0.35, m: 0.3) { paint(R(8, 8, 240, 240, 22), (0.07, 0.07, 0.075), h: 0.62, r: 0.32, m: 0.3); cross(128, 128, 150, (1, 0.12, 0.06), glow: (1, 0.1, 0.05)) }
cell("vial", (0.05, 0.16, 0.6), r: 0.08, glow: (0.1, 0.32, 1))
cell("blueorb", (0.15, 0.4, 1), r: 0.1, glow: (0.2, 0.45, 1)) { for i in 0..<5 { paint(R(0, Double(i)*52+14, 256, 14), (0.55, 0.8, 1), h: 0.6, glow: (0.6, 0.85, 1)) } }
cell("megaorb", (0.6, 0.35, 1), r: 0.1, glow: (0.6, 0.3, 1)) { for i in 0..<5 { paint(R(0, Double(i)*52+14, 256, 14), (1, 0.75, 0.9), h: 0.6, glow: (1, 0.7, 0.9)) } }
cell("greenorb", (0.15, 0.9, 0.2), r: 0.1, glow: (0.15, 0.95, 0.2)) { for i in 0..<5 { paint(R(0, Double(i)*52+14, 256, 14), (0.8, 1, 0.6), h: 0.6, glow: (0.8, 1, 0.5)) } }
cell("redorb", (1, 0.12, 0.08), r: 0.1, glow: (1, 0.1, 0.07)) { for i in 0..<5 { paint(R(0, Double(i)*52+14, 256, 14), (1, 0.6, 0.4), h: 0.6, glow: (1, 0.55, 0.35)) } }
for (n, c) in [("greenarmor", (0.07, 0.3, 0.09)), ("bluearmor", (0.05, 0.12, 0.42))] as [(String, RGB)] {
    cell(n, c, r: 0.42, m: 0.5) { let l = (c.0*1.5, c.1*1.4, c.2*1.4); paint(R(10, 10, 236, 236, 26), l, h: 0.66, r: 0.4, m: 0.5); paint(R(36, 118, 184, 8), dark, h: 0.3, r: 0.6); paint(R(36, 142, 184, 8), dark, h: 0.3, r: 0.6)
        let g: RGB = n == "greenarmor" ? (0.3, 1, 0.35) : (0.3, 0.6, 1); paint(R(100, 40, 56, 14, 6), g, h: 0.5, r: 0.2, glow: g); screws(32) }
}
cell("canvas", (0.24, 0.21, 0.13), r: 0.95) { for i in 0..<32 { paint(R(0, Double(i)*8, 256, 3), (0.21, 0.185, 0.115), h: 0.42) }; paint(R(0, 100, 256, 6), (0.12, 0.1, 0.06), h: 0.3) }
cell("strap", (0.09, 0.08, 0.055), r: 0.85)
cell("tank", (0.75, 0.5, 0.03), r: 0.4, m: 0.2) { paint(R(0, 96, 256, 90), (0.08, 0.08, 0.07), h: 0.55, r: 0.5); for x in [64.0, 192.0] { paint(E(x, 141, 34), (0.8, 0.55, 0.04), h: 0.57, r: 0.5); paint(E(x, 141, 8), (0.05, 0.05, 0.05), h: 0.5)
    for k in 0..<3 { let a = Double(k)*2.0944-1.5708, p = CGMutablePath(); p.move(to: CGPoint(x: x+12*cos(a-0.5), y: 141+12*sin(a-0.5))); p.addArc(center: CGPoint(x: x, y: 141), radius: 29, startAngle: a-0.5, endAngle: a+0.5, clockwise: false); p.addLine(to: CGPoint(x: x+12*cos(a+0.5), y: 141+12*sin(a+0.5))); p.closeSubpath(); paint(p, (0.05, 0.05, 0.05), h: 0.55) } } }
cell("screen", (0.01, 0.03, 0.02), r: 0.12) {
    let g: RGB = (0.2, 1, 0.45); func w(_ x: Double, _ y: Double, _ a: Double, _ b: Double) { paint(R(x, y, a, b), (0.4, 1, 0.6), glow: g) }
    w(24, 30, 208, 4); w(24, 30, 4, 190); w(24, 216, 130, 4); w(230, 30, 4, 110); w(150, 140, 84, 4); w(150, 140, 4, 78); w(80, 30, 4, 90); w(80, 120, 44, 4); w(170, 70, 60, 4); paint(E(118, 170, 9), (1, 0.8, 0.3), glow: (1, 0.7, 0.2))
}
cell("lens", (0.6, 0.03, 0.02), r: 0.08, glow: (1, 0.12, 0.06))
for (n, c) in [("bluecard", (0.12, 0.35, 1)), ("yellowcard", (1, 0.75, 0.1)), ("redcard", (1, 0.1, 0.06))] as [(String, RGB)] {
    cell(n, (0.12, 0.125, 0.14), r: 0.35, m: 0.3) { paint(R(10, 10, 236, 236, 18), (c.0*0.5, c.1*0.5, c.2*0.5), h: 0.6, r: 0.35); paint(R(28, 36, 200, 46, 6), c, h: 0.64, r: 0.2, glow: c); paint(R(34, 120, 64, 52, 8), (0.8, 0.62, 0.25), h: 0.66, r: 0.25, m: 1); text("ACCESO", 172, 160, 32, (0.9, 0.9, 0.9)); for i in 0..<14 { paint(R(34+Double(i)*14, 200, i%3 == 0 ? 8 : 4, 26), (0.02, 0.02, 0.02)) } }
}
for (n, c) in [("blueglow", (0.15, 0.4, 1)), ("yellowglow", (1, 0.75, 0.1)), ("redglow", (1, 0.1, 0.05))] as [(String, RGB)] { cell(n, c, r: 0.2, glow: c) }
cell("bone", (0.62, 0.56, 0.44), r: 0.6)
cell("barrel", (0.16, 0.2, 0.17), r: 0.5, m: 0.6) {
    paint(R(0, 74, 256, 108), (0.62, 0.42, 0.04), h: 0.52, r: 0.55, m: 0.2); hazard(74, 20); hazard(162, 20)
    for x in [64.0, 192.0] { let p = CGMutablePath(); p.move(to: CGPoint(x: x, y: 98)); p.addLine(to: CGPoint(x: x+34, y: 158)); p.addLine(to: CGPoint(x: x-34, y: 158)); p.closeSubpath(); paint(p, (0.05, 0.05, 0.04), h: 0.54); text("!", x, 153, 52, (0.85, 0.6, 0.06)) }
}
cell("slime", (0.1, 0.55, 0.06), r: 0.1, glow: (0.2, 1, 0.1)) { for (x, y, r) in [(60.0, 70.0, 22.0), (150, 50, 14), (190, 150, 26), (90, 180, 16), (130, 118, 12), (40, 140, 9)] { paint(E(x, y, r), (0.45, 1, 0.3), h: 0.8, glow: (0.5, 1, 0.3)) } }
cell("rust", (0.16, 0.08, 0.045), r: 0.8, m: 0.4) { for i in 0..<40 { let x = Double((i*83)%256), y = Double((i*157)%256); paint(E(x, y, Double(6+i%5*5)), i%2 == 0 ? (0.22, 0.1, 0.045) : (0.09, 0.06, 0.05), h: 0.45+Double(i%4)*0.04, r: 0.9) } }
cell("ember", (1, 0.35, 0.05), r: 0.9, glow: (1, 0.35, 0.05))

// creatures that float, plants, stone and lamps
var seed: UInt64 = 7
func rnd() -> Double { seed = seed &* 6364136223846793005 &+ 1442695040888963407; return Double((seed >> 33) & 0xffff)/65535 }
func mottle(_ a: RGB, _ b: RGB, _ n: Int, _ r0: Double, _ r1: Double, _ lo: Double = 0.35, _ hi: Double = 0.75) { for _ in 0..<n { let k = rnd(); paint(E(rnd()*256, rnd()*256, r0+rnd()*(r1-r0)), (a.0+(b.0-a.0)*k, a.1+(b.1-a.1)*k, a.2+(b.2-a.2)*k), h: lo+rnd()*(hi-lo), r: 0.35+rnd()*0.35) } }
cell("cacoskin", (0.3, 0.035, 0.03), r: 0.45) { mottle((0.2, 0.02, 0.03), (0.42, 0.06, 0.04), 900, 1.5, 6) }
cell("painskin", (0.26, 0.14, 0.07), r: 0.55) { mottle((0.17, 0.08, 0.05), (0.36, 0.21, 0.11), 900, 1.5, 6) }
cell("eyeball", (0.75, 0.72, 0.6), r: 0.12) { for i in 0..<26 { let a = Double(i)*0.2417; paint(R(128+90*cos(a)-2, 128+90*sin(a)-2, 5, 5), (0.6, 0.1, 0.05)) }; paint(E(128, 128, 70), (0.1, 0.5, 0.08), h: 0.6, r: 0.1, glow: (0.35, 1, 0.2)); paint(E(128, 128, 46), (0.7, 0.95, 0.1), h: 0.6, r: 0.1, glow: (0.8, 1, 0.2)); paint(R(114, 78, 28, 100, 14), (0.01, 0.01, 0.01), h: 0.5, r: 0.05) }
cell("maw", (0.12, 0.01, 0.01), r: 0.3) { mottle((0.2, 0.02, 0.01), (0.5, 0.06, 0.03), 90, 4, 16); paint(E(128, 128, 60), (0.9, 0.3, 0.06), h: 0.3, r: 0.3, glow: (1, 0.32, 0.06)) }
cell("horn", (0.2, 0.17, 0.13), r: 0.4) { for i in 0..<14 { paint(R(0, Double(i)*19, 256, 6), (0.12, 0.1, 0.08), h: 0.35) } }
cell("bark", (0.2, 0.13, 0.075), r: 0.92) { for i in 0..<46 { let x = rnd()*256; paint(R(x, rnd()*140, 3+rnd()*8, 60+rnd()*160, 3), i%2 == 0 ? (0.27, 0.18, 0.1) : (0.11, 0.07, 0.045), h: i%2 == 0 ? 0.75 : 0.25) } }
cell("graybark", (0.27, 0.245, 0.21), r: 0.92) { for i in 0..<46 { let x = rnd()*256; paint(R(x, rnd()*140, 3+rnd()*8, 60+rnd()*160, 3), i%2 == 0 ? (0.38, 0.345, 0.3) : (0.14, 0.125, 0.11), h: i%2 == 0 ? 0.75 : 0.25) } }
cell("leaf", (0.09, 0.2, 0.045), r: 0.6) { mottle((0.05, 0.13, 0.03), (0.17, 0.32, 0.07), 200, 5, 18) }
for (n, c) in [("greenstone", (0.09, 0.24, 0.12)), ("redstone", (0.32, 0.05, 0.04)), ("graystone", (0.25, 0.25, 0.24))] as [(String, RGB)] { cell(n, c, r: 0.35) { mottle((c.0*0.6, c.1*0.6, c.2*0.6), (c.0*1.3, c.1*1.3, c.2*1.3), 120, 6, 26, 0.45, 0.58); for _ in 0..<9 { let p = CGMutablePath(); var x = rnd()*256, y = rnd()*256; p.move(to: CGPoint(x: x, y: y)); for _ in 0..<9 { x += rnd()*44-22; y += rnd()*44-22; p.addLine(to: CGPoint(x: x, y: y)) }; paint(p.copy(strokingWithWidth: 2, lineCap: .round, lineJoin: .round, miterLimit: 1), (c.0*1.9+0.08, c.1*1.9+0.08, c.2*1.9+0.08), h: 0.4) } } }
cell("bronze", (0.36, 0.22, 0.09), r: 0.36, m: 1)
cell("whitelamp", (1, 0.97, 0.9), r: 0.2, glow: (1, 0.95, 0.82)) { for i in 0..<6 { paint(R(0, Double(i)*44+34, 256, 7), (0.1, 0.1, 0.1), r: 0.5, m: 1) } }
cell("warmlamp", (1, 0.75, 0.25), r: 0.2, glow: (1, 0.72, 0.22))
cell("wax", (0.75, 0.68, 0.52), r: 0.5)

// wear, normals, files
let dp = D.data!.assumingMemoryBound(to: UInt8.self), hp = H.data!.assumingMemoryBound(to: UInt8.self), op = O.data!.assumingMemoryBound(to: UInt8.self), ap = A.data!.assumingMemoryBound(to: UInt8.self)
func hash(_ x: Int, _ y: Int) -> Double { var h = UInt32(truncatingIfNeeded: x &* 374761393 &+ y &* 668265263); h = (h ^ (h >> 13)) &* 1274126177; return Double((h ^ (h >> 16)) & 65535)/65535 }
func noise(_ x: Double, _ y: Double) -> Double { let i = Int(x), j = Int(y); var f = x-Double(i), g = y-Double(j); f = f*f*(3-2*f); g = g*g*(3-2*g)
    return (hash(i, j)*(1-f)+hash(i+1, j)*f)*(1-g)+(hash(i, j+1)*(1-f)+hash(i+1, j+1)*f)*g }
var height = [Float](repeating: 0, count: N*N)
DispatchQueue.concurrentPerform(iterations: N) { y in for x in 0..<N {
    let i = (y*N+x)*4, X = Double(x), Y = Double(y), lit = max(ap[i], ap[i+1], ap[i+2]) > 20
    let n = 0.5*noise(X/40, Y/40)+0.3*noise(X/13, Y/13)+0.2*noise(X/4, Y/4), scr = noise(X/90+Y/7, Y/160) > 0.93 ? noise(X/3, Y/30) : 0
    if !lit { let k = 0.72+n*0.56; for c in 0..<3 { dp[i+c] = UInt8(min(255, Double(dp[i+c])*k+scr*26)) }
        op[i+1] = UInt8(max(30, min(255, Double(op[i+1])*(0.78+n*0.44)))); op[i] = UInt8(200+55*min(1, n*1.4)) }
    height[y*N+x] = Float(Double(hp[i])/255+(lit ? 0 : (n-0.5)*0.05-scr*0.04))
} }
let nc = ctx(), np = nc.data!.assumingMemoryBound(to: UInt8.self)
DispatchQueue.concurrentPerform(iterations: N) { y in for x in 0..<N {
    func h(_ a: Int, _ b: Int) -> Float { height[min(max(b, y/C*C), y/C*C+C-1)*N+min(max(a, x/C*C), x/C*C+C-1)] }
    let gx = (h(x-1, y)-h(x+1, y)+0.5*(h(x-2, y)-h(x+2, y)))*3.2, gy = (h(x, y-1)-h(x, y+1)+0.5*(h(x, y-2)-h(x, y+2)))*3.2, m = 0.5/(1+gx*gx+gy*gy).squareRoot(), i = (y*N+x)*4
    np[i] = UInt8((gx*m+0.5)*255); np[i+1] = UInt8((gy*m+0.5)*255); np[i+2] = UInt8(min(255, (m+0.5)*255)); np[i+3] = 255
} }
func save(_ c: CGContext, _ n: String, _ jpg: Bool) { let u = URL(fileURLWithPath: out+"/"+n) as CFURL, d = CGImageDestinationCreateWithURL(u, (jpg ? "public.jpeg" : "public.png") as CFString, 1, nil)!
    CGImageDestinationAddImage(d, c.makeImage()!, [kCGImageDestinationLossyCompressionQuality: 0.9] as CFDictionary); CGImageDestinationFinalize(d) }
save(D, "objeto.jpg", true); save(nc, "objeto_n.png", false); save(O, "objeto_orm.jpg", true); save(A, "objeto_a.jpg", true)

// ---------------------------------------------------------------- geometry
typealias V = SIMD3<Double>
func dot(_ a: V, _ b: V) -> Double { (a*b).sum() }
func crossp(_ a: V, _ b: V) -> V { V(a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x) }
func norm(_ a: V) -> V { let l = dot(a, a).squareRoot(); return l > 1e-12 ? a/l : V(0, 0, 1) }
struct P { var p: V, n: V, t: V, u: Double, v: Double, s: Double }
var vs: [P] = [], ix: [UInt32] = []
var at = V(0, 0, 0), yaw = 0.0, tilt = 0.0            // where the next shape goes
func turn(_ p: V) -> V { let a = V(p.x*cos(tilt)+p.z*sin(tilt), p.y, -p.x*sin(tilt)+p.z*cos(tilt)); return V(a.x*cos(yaw)-a.y*sin(yaw), a.x*sin(yaw)+a.y*cos(yaw), a.z) }
func put(_ pts: [(V, V, Double, Double)], _ tri: [(Int, Int, Int)], _ c: String) {
    let b = vs.count, k = cells[c]!, pad = 3.0/256
    var q = pts.map { (turn($0.0)+at, turn($0.1), $0.2, $0.3) }
    var tan = [V](repeating: V(0, 0, 0), count: q.count), bit = tan
    for t in tri { let a = q[t.0], d = q[t.1], e = q[t.2], u1 = d.2-a.2, v1 = d.3-a.3, u2 = e.2-a.2, v2 = e.3-a.3, r = u1*v2-u2*v1; if abs(r) < 1e-9 { continue }
        let tt = ((d.0-a.0)*v2-(e.0-a.0)*v1)/r, bb = ((e.0-a.0)*u1-(d.0-a.0)*u2)/r; for i in [t.0, t.1, t.2] { tan[i] += tt; bit[i] += bb } }
    for i in 0..<q.count { let n = q[i].1; var t = tan[i]-n*dot(n, tan[i]); if dot(t, t) < 1e-12 { t = crossp(n, V(0.3, 0.9, 0.1)) }; t = norm(t)
        let u = (Double(k%8)+pad+(1-2*pad)*min(max(q[i].2, 0), 1))/8, v = (Double(k/8)+pad+(1-2*pad)*min(max(q[i].3, 0), 1))/8
        vs.append(P(p: q[i].0, n: n, t: t, u: u, v: v, s: dot(crossp(n, t), bit[i]) < 0 ? -1 : 1)) }
    for t in tri { let a = q[t.0], d = q[t.1], e = q[t.2], n = crossp(e.0-a.0, d.0-a.0), w = a.1+d.1+e.1; if dot(n, n) < 1e-14 { continue }
        ix += (dot(n, w) > 0 ? [t.0, t.1, t.2] : [t.0, t.2, t.1]).map { UInt32(b+$0) } }
    q.removeAll()
}
// box standing on z, with cut edges; faces: front/back (±y), sides (±x), top, bottom
func box(_ w: Double, _ d: Double, _ h: Double, _ front: String, side: String? = nil, top: String? = nil, cut: Double = 0.8, z: Double = 0) {
    let x = w/2, y = d/2, c = min(cut, w/3, d/3, h/3), m = V(0, 0, z+h/2), e = V(x, y, h/2)
    let ax = [V(1, 0, 0), V(0, 1, 0), V(0, 0, 1)]
    for a in 0..<3 { for s in [-1.0, 1.0] {
        let n = ax[a]*s, b1 = a == 2 ? ax[0] : (a == 0 ? ax[1] : ax[0]), b2 = a == 2 ? ax[1] : ax[2]
        let r = a == 2 ? 1.0 : (a == 1 ? -s : s), h1 = dot(e, b1)-c, h2 = dot(e, b2)-c, o = m+n*dot(e, ax[a])
        let corner: [(Double, Double)] = [(-1, 1), (1, 1), (1, -1), (-1, -1)]
        var q: [(V, V, Double, Double)] = []
        for k in corner { let i: V = b1*(r*k.0*h1), j: V = b2*(k.1*h2); q.append((o+i+j, n, (k.0+1)/2, (1-k.1)/2)) }
        put(q, [(0, 1, 2), (0, 2, 3)], a == 1 ? front : a == 0 ? (side ?? front) : (top ?? side ?? front))
    } }
    for a in 0..<3 { let b = (a+1)%3, g = (a+2)%3; for s in [-1.0, 1.0] { for t in [-1.0, 1.0] {
        let n1: V = ax[a]*s, n2: V = ax[b]*t, ea: Double = dot(e, ax[a]), eb: Double = dot(e, ax[b]), L: V = ax[g]*(dot(e, ax[g])-c)
        let p1: V = m+n1*ea+n2*(eb-c), p2: V = m+n1*(ea-c)+n2*eb
        put([(p1-L, n1, 0.02, 0.1), (p1+L, n1, 0.02, 0.9), (p2+L, n2, 0.05, 0.9), (p2-L, n2, 0.05, 0.1)], [(0, 1, 2), (0, 2, 3)], side ?? front)
    } } }
    for s in [-1.0, 1.0] { for t in [-1.0, 1.0] { for u in [-1.0, 1.0] { let w: V = V(s, t, u), k: V = m+w*e, i: V = w*c, n: V = norm(w)
        let q1: V = k-V(0, i.y, i.z), q2: V = k-V(i.x, 0, i.z), q3: V = k-V(i.x, i.y, 0)
        put([(q1, n, 0.02, 0.02), (q2, n, 0.04, 0.02), (q3, n, 0.03, 0.04)], [(0, 1, 2)], side ?? front) } } }
}
// turned shape around z; pairs (radius, height); sharp corners stay sharp
func lathe(_ pr: [(Double, Double)], _ c: String, n: Int = 20, squash: Double = 1, vr: (Double, Double)? = nil) {
    let lo = vr?.0 ?? pr.map { $0.1 }.min()!, hi = vr?.1 ?? pr.map { $0.1 }.max()!
    func nr(_ i: Int) -> (Double, Double) { let a = pr[i], b = pr[i+1], dx = b.0-a.0, dz = b.1-a.1, l = max((dx*dx+dz*dz).squareRoot(), 1e-9); return (dz/l, -dx/l) }
    for i in 0..<pr.count-1 {
        let me = nr(i); func mix(_ j: Int) -> (Double, Double) { if j < 0 || j >= pr.count-1 { return me }; let o = nr(j); if me.0*o.0+me.1*o.1 < 0.75 { return me }; let l = ((me.0+o.0)*(me.0+o.0)+(me.1+o.1)*(me.1+o.1)).squareRoot(); return ((me.0+o.0)/l, (me.1+o.1)/l) }
        let na = mix(i-1), nb = mix(i+1); var pts: [(V, V, Double, Double)] = [], tri: [(Int, Int, Int)] = []
        let flat = abs(pr[i+1].1-pr[i].1) < 1e-6, rm = max(pr[i].0, pr[i+1].0)
        for k in 0...n { let a = Double(k)/Double(n)*2*Double.pi, cs = cos(a), sn = sin(a)
            for (q, m) in [(pr[i], na), (pr[i+1], nb)] {
                let pp: V = V(q.0*cs, q.0*sn*squash, q.1), nn: V = norm(V(m.0*cs, m.0*sn/squash, m.1))
                let uu: Double = flat ? 0.5+0.48*cs*q.0/rm : Double(k)/Double(n)
                let span: Double = max(hi-lo, 1e-9)
                let vv: Double = flat ? 0.5+0.48*sn*q.0/rm : 1-(q.1-lo)/span
                pts.append((pp, nn, uu, vv)) }
            if k < n { tri += [(2*k, 2*k+1, 2*k+2), (2*k+1, 2*k+3, 2*k+2)] } }
        put(pts, tri, c)
    }
}
func ball(_ r: Double, _ z: Double, _ c: String, n: Int = 24, sx: Double = 1) { lathe((0...12).map { let a = Double($0)/12*Double.pi; return (r*sin(a), z-r*sx*cos(a)) }, c, n: n) }
func ring(_ r: Double, _ w: Double, _ z: Double, _ c: String) { lathe((0...10).map { let a = Double($0)/10*2*Double.pi; return (r+w*sin(a), z-w*cos(a)) }, c, n: 32) }
func move(_ x: Double, _ y: Double, _ z: Double, _ a: Double = 0, _ t: Double = 0, _ f: () -> Void) { let s = (at, yaw, tilt); at = s.0+turn(V(x, y, z)); yaw = s.1+a; tilt = t; f(); (at, yaw, tilt) = s }
func model(_ name: String, _ f: () -> Void) {
    vs = []; ix = []; f()
    var d = Data(); func i32(_ v: Int) { withUnsafeBytes(of: Int32(v)) { d.append(contentsOf: $0) } }; func f32(_ v: Double) { withUnsafeBytes(of: Float(v)) { d.append(contentsOf: $0) } }
    func str(_ s: String, _ n: Int) { var b = Array(s.utf8.prefix(n-1)); b += [UInt8](repeating: 0, count: n-b.count); d.append(contentsOf: b) }
    for v in [0x324c444d, vs.count, ix.count, 1, 1, 1, 1, -1] { i32(v) }
    str("objeto", 32); for v in [0, ix.count, 0, ix.count] { i32(v) }
    str("idle", 24); i32(0); i32(1); f32(30); f32(0)
    for v in vs { for x in [v.p.x, v.p.y, v.p.z, v.n.x, v.n.y, v.n.z, v.t.x, v.t.y, v.t.z, v.s, v.u, v.v] { f32(x) }; d.append(contentsOf: [0, 0, 0, 0, 255, 0, 0, 0]) }
    ix.withUnsafeBytes { d.append(contentsOf: $0) }
    for x in [1.0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0] { f32(x) }
    try! d.write(to: URL(fileURLWithPath: out+"/o_"+name+".mdl")); print(name, ix.count/3, terminator: "  ")
}
func bullet(_ s: Double) { lathe([(0, 0), (1.1*s, 0), (1.1*s, 0.5*s), (0.95*s, 0.7*s), (1.05*s, 0.9*s), (1.05*s, 5*s), (0.8*s, 5.6*s)], "brass", n: 12); lathe([(0.8*s, 5.5*s), (0.78*s, 6.4*s), (0.55*s, 7.6*s), (0, 8.6*s)], "copper", n: 12) }
func shell(_ s: Double) { lathe([(0, 0), (1.75*s, 0), (1.75*s, 0.5*s), (1.55*s, 0.7*s), (1.55*s, 2.2*s)], "brass", n: 14); lathe([(1.5*s, 2.2*s), (1.5*s, 7.6*s), (1.2*s, 8*s), (0, 7.7*s)], "red", n: 14) }
func rocket(_ s: Double) {
    lathe([(0, 0), (1.9*s, 0), (2.4*s, 1.4*s), (2.7*s, 2*s)], "dark", n: 18); lathe([(2.7*s, 2*s), (2.7*s, 17*s)], "rocket", n: 18)
    lathe([(2.7*s, 17*s), (3.3*s, 17.8*s), (3.3*s, 20*s), (2.6*s, 24*s), (1.2*s, 27.4*s), (0.5*s, 28*s), (0.5*s, 29.4*s), (0, 29.6*s)], "warhead", n: 18)
    let o = at, y = yaw, t = tilt
    for k in 0..<4 { let a = Double(k)*Double.pi/2, l = V(cos(a)*3.9*s, sin(a)*3.9*s, 0.6*s); at = o+turn(l); let yy = yaw; yaw = y+(t == 0 ? a : 0); if t == 0 || k%2 == 0 { box((t == 0 ? 3.4 : 3.4)*s, 0.45*s, 5.5*s, "steel", cut: 0.15*s) } else { box(0.45*s, 3.4*s, 5.5*s, "steel", cut: 0.15*s) }; yaw = yy }
    at = o; yaw = y; tilt = t
}
func handle(_ w: Double, _ z: Double, _ c: String = "dark") { for s in [-1.0, 1.0] { let o = at; at = o+turn(V(s*w/2, 0, z)); box(1.6, 1.8, 3, c, cut: 0.4); at = o }; let o = at; at = o+turn(V(0, 0, z+2.4)); box(w+1.6, 2.2, 1.6, c, cut: 0.5); at = o }

model("cargador") { box(4.4, 8.6, 12.5, "dark", cut: 0.7); box(4.9, 9.2, 1.4, "steel", cut: 0.4); for y in [-1.9, 1.2] { move(0, y, 12, 0, 0) { bullet(0.62) } } }
model("balas") { box(27, 13, 14, "bullets", side: "olive", cut: 1.1); box(28.4, 14.4, 2.6, "olive", cut: 0.8, z: 13); handle(12, 15.4); for s in [-1.0, 1.0] { move(s*9, -7.1, 10) { box(3, 1.2, 5, "steel", cut: 0.4) } } }
model("cartuchos") { for i in 0..<4 { move(Double(i)*3.9-5.85, Double(i%2)*1.2, 0) { shell(1.12) } } }
model("cajacartuchos") { box(30, 13, 9.5, "shellbox", side: "shellbox", top: "dark", cut: 0.6); for i in 0..<7 { for j in 0..<3 { move(Double(i)*4-12, Double(j)*3.9-3.9, 5) { shell(1.05) } } } }
model("cohete") { rocket(0.98) }
model("cajacohetes") { box(50, 19, 13, "crate", side: "crate", top: "dark", cut: 0.8); box(51.6, 20.6, 2, "olive", cut: 0.6, z: 0); for i in 0..<5 { move(Double(i)*9.4-18.8, 0, 2) { rocket(0.86) } } }
model("celda") { box(14, 9, 13, "cell", side: "cell", top: "dark", cut: 1); for x in [-3.6, 3.6] { move(x, 0, 12.6) { lathe([(1.7, 0), (1.7, 1.6), (1.1, 2.2), (0, 2.2)], "steel", n: 14) } } }
model("bateria") { box(30, 17, 20, "cell", side: "cell", top: "dark", cut: 1.6); for s in [-1.0, 1.0] { for t in [-1.0, 1.0] { move(s*14, t*7.6, 0) { box(4.4, 4.4, 22.5, "steel", cut: 1) } } }; handle(12, 19.6, "steel") }
model("mochila") { box(20, 10, 23, "canvas", cut: 3); box(21, 11.5, 6, "canvas", cut: 2.4, z: 18.5); move(0, -6.6, 2.5) { box(14, 5, 10, "canvas", cut: 1.6) }; for s in [-1.0, 1.0] { move(s*11.4, 0, 3) { box(4, 7.5, 10, "canvas", cut: 1.4) }; move(s*5, -6, 11) { box(1.8, 1.4, 12.5, "strap", cut: 0.3) }; move(s*5, -6.9, 16) { box(2.8, 0.9, 2, "brass", cut: 0.25) } } }
model("botiquin") { box(27, 11, 19, "medkit", side: "white", cut: 1.8); box(27.8, 2.2, 19.8, "dark", cut: 0.5, z: -0.4); handle(9, 18.6) }
model("estimulante") { box(14, 6.5, 13.5, "medkit", side: "white", cut: 1.3); box(14.5, 1.4, 14, "dark", cut: 0.3, z: -0.25); handle(4.6, 13) }
model("frasco") { lathe([(0, 0), (3.6, 0), (4.2, 0.7), (4.2, 1.8)], "steel"); lathe([(3.7, 1.8), (3.7, 9.4), (3, 11), (1.6, 12)], "vial"); lathe([(2, 11.8), (2.2, 12.2), (2.2, 14.6), (1.7, 15.2), (0, 15.2)], "steel") }
model("casco") { lathe([(6.6, 0.4), (7.2, 0), (7.2, 1.6), (6.7, 4.6), (5.4, 7.6), (3, 9.6), (0, 10.3)], "greenarmor", squash: 0.86); move(0, -5.3, 2) { box(9, 2.4, 3.4, "dark", cut: 0.7) }; move(0, -6.6, 2.7) { box(7.4, 0.8, 1.8, "greenorb", cut: 0.25) } }
for (n, c, g) in [("chaleco", "greenarmor", "greenorb"), ("megachaleco", "bluearmor", "blueorb")] { model(n) {
    for s in [-1.0, 1.0] { move(s*5.7, -4.4, 11.5, s*0.16) { box(11.2, 4, 10.5, c, cut: 1.5) }; move(s*5.7, 4.4, 11.5, -s*0.16) { box(11.2, 3.6, 10.5, c, cut: 1.5) }; move(s*12.2, 0, 17.5, 0, s*0.35) { box(7.4, 10.5, 5.6, c, cut: 1.7) }; move(s*7, 0, 20.6) { box(3.6, 9, 2, "strap", cut: 0.6) } }
    for i in 0..<3 { move(0, -4.2, Double(i)*3.8) { box(17-Double(2-i)*1.4, 3.4, 3.5, c, cut: 0.9) }; move(0, 4.2, Double(i)*3.8) { box(17-Double(2-i)*1.4, 3, 3.5, c, cut: 0.9) } }
    box(16, 6.4, 20, "dark", cut: 1.5); move(0, -6.6, 15.4) { box(4.2, 1.2, 4.2, g, cut: 0.8) } } }
for (n, c) in [("alma", "blueorb"), ("mega", "megaorb"), ("invulnerable", "greenorb"), ("invisible", "redorb")] { model(n) { ball(8.2, 15, c, sx: 1); ring(11, 0.8, 15, "steel"); move(0, 0, 15, 0, 1.5708) { ring(11.8, 0.7, 0, "steel") }; for z in [2.6, 27.4] { lathe([(0, z-1.4), (2.2, z-1.4), (2.6, z), (2.2, z+1.4), (0, z+1.4)], "steel", n: 16) } } }
model("berserker") { box(25, 11, 18, "berserk", side: "dark", cut: 1.8); box(25.8, 2.2, 18.8, "steel", cut: 0.5, z: -0.4); handle(9, 17.6, "steel") }
model("traje") { for s in [-1.0, 1.0] { move(s*5.2, 0, 0) { lathe([(0, 0), (3.6, 0), (4.8, 1.2), (4.8, 21), (3.8, 23.6), (1.6, 25), (1.6, 27), (0, 27)], "tank") } }; for z in [5.0, 17.5] { box(20.6, 10.4, 1.8, "strap", cut: 0.5, z: z) }; move(0, -5.4, 9) { box(7, 3, 7, "dark", cut: 1); }; move(0, -7, 11) { box(4, 0.8, 2.6, "greenorb", cut: 0.2) } }
model("mapa") { move(0, 0, 3, 0, 0) { box(22, 2.4, 16, "screen", side: "dark", cut: 0.6) }; for s in [-1.0, 1.0] { move(s*11.6, 0, 2) { box(3.4, 4, 18, "dark", cut: 1.1) } }; box(24, 5, 3, "steel", cut: 0.8) }
model("visor") { box(20, 5, 5.6, "dark", cut: 1.4, z: 4); for s in [-1.0, 1.0] { move(s*4.8, -2, 6.8, 0) { let t = (at, yaw, tilt); yaw = -1.5708; tilt = 1.5708; lathe([(0, 0), (3.7, 0), (3.7, 4), (3, 4.8)], "steel", n: 18); lathe([(3, 4.4), (2.2, 5.1), (0, 5.5)], "lens", n: 18); (at, yaw, tilt) = t }; move(s*10.6, 2.6, 5) { box(1.8, 8, 3.4, "strap", cut: 0.5) } } }
for c in ["blue", "yellow", "red"] {
    model("tarjeta_"+c) { move(0, 0, 0, 0, 0) { box(10.5, 1.5, 15, c+"card", side: "dark", cut: 0.45, z: 2) } }
    model("calavera_"+c) { move(0, 0.8, 9.6) { ball(5.6, 0, "bone", n: 20) }; move(0, -1.6, 3.4) { box(6.4, 6, 4.4, "bone", cut: 1.2) }; for i in 0..<5 { move(Double(i)*1.2-2.4, -4.7, 3.1) { box(0.95, 0.9, 2, "white", cut: 0.2) } }; for s in [-1.0, 1.0] { move(s*2.2, -3.9, 9.2) { ball(1.5, 0, c+"glow", n: 12) }; move(s*3.7, -2.4, 6.6) { box(3, 3.4, 1.6, "bone", cut: 0.6) } }; lathe([(0, 0), (4.4, 0), (4.4, 1.4), (3.4, 2.4), (2, 3.6)], "steel") }
}
let rib: [(Double, Double)] = [(0, 0), (10.6, 0), (11.4, 0.6), (11.4, 1.8), (10.8, 2.4), (10.8, 11.6), (11.6, 12.4), (11.6, 13.4), (10.8, 14.2), (10.8, 24), (11.6, 24.8), (11.6, 25.8), (10.8, 26.6), (10.8, 35.6), (11.4, 36.2), (11.4, 37.6), (10.4, 38), (9.9, 37.6), (9.9, 35.4)]
model("barril") { lathe(rib, "barrel", n: 28); lathe([(9.9, 35.6), (0, 36)], "slime", n: 28) }
model("barrilfuego") { lathe(rib, "rust", n: 28); lathe([(9.9, 34), (0, 35)], "ember", n: 28) }
model("proyectil") { rocket(0.62) }

// ------------------------------------------------ creatures, plants and stone
func tube(_ a: V, _ b: V, _ r0: Double, _ r1: Double, _ c: String, n: Int = 8, v0: Double = 0, v1: Double = 1) {
    let d = norm(b-a), x = norm(crossp(d, abs(d.z) < 0.9 ? V(0, 0, 1) : V(1, 0, 0))), y = crossp(d, x); var p: [(V, V, Double, Double)] = [], t: [(Int, Int, Int)] = []
    for k in 0...n { let g = Double(k)/Double(n)*2*Double.pi, m = x*cos(g)+y*sin(g); p.append((a+m*r0, m, Double(k)/Double(n), v0)); p.append((b+m*r1, m, Double(k)/Double(n), v1)); if k < n { t += [(2*k, 2*k+1, 2*k+2), (2*k+1, 2*k+3, 2*k+2)] } }
    put(p, t, c)
}
// a curved horn, root or finger
func curl(_ a: V, _ d: V, _ bend: V, _ len: Double, _ r: Double, _ c: String, steps: Int = 6, n: Int = 8) { var p = a, q = norm(d); for i in 0..<steps { let k0 = 1-Double(i)/Double(steps), k1 = 1-Double(i+1)/Double(steps), e = p+q*(len/Double(steps)); tube(p, e, r*k0, max(r*k1, 0.02), c, n: n, v0: 1-k0, v1: 1-k1); p = e; q = norm(q+bend) } }
func leaves(_ o: V, _ r: Double, _ n: Int, _ s: Double) { for _ in 0..<n { let d = norm(V(rnd()*2-1, rnd()*2-1, rnd()*1.7-0.6)), p = o+d*(r*(0.55+0.45*rnd())), m = norm(d+V(rnd()-0.5, rnd()-0.5, rnd()*0.8)*0.9), a = norm(crossp(m, V(rnd(), rnd(), rnd()))), b = crossp(m, a), z = s*(0.7+rnd()*0.7), u = rnd()*0.8, v = rnd()*0.8
    let q = [p-a*z, p+b*z*0.45, p+a*z, p-b*z*0.45], uv = [(u, v), (u+0.1, v+0.15), (u+0.2, v), (u+0.1, v+0.02)]
    for sg in [1.0, -1.0] { put((0..<4).map { (q[$0], m*sg, uv[$0].0, uv[$0].1) }, [(0, 1, 2), (0, 2, 3)], "leaf") } } }
func grow(_ a: V, _ d: V, _ len: Double, _ r: Double, _ deep: Int, _ c: String, _ leaf: Double, _ spread: Double) {
    var p = a, q = norm(d); let steps = 3
    for i in 0..<steps { let e = p+q*(len/Double(steps)), k0 = 1-0.4*Double(i)/3, k1 = 1-0.4*Double(i+1)/3; tube(p, e, r*k0, r*k1, c, n: deep > 2 ? 9 : deep > 0 ? 6 : 4); p = e; q = norm(q+V(rnd()-0.5, rnd()-0.5, rnd()*0.35)*0.5) }
    if deep == 0 { if leaf > 0 { leaves(p, leaf, 95, leaf*0.17) }; return }
    for k in 0..<(deep > 2 ? 3 : 2+Int(rnd()*1.6)) { let g = Double(k)*2.3+rnd()*1.5; grow(p, q*0.75+V(cos(g), sin(g), 0.25+rnd()*0.4)*spread, len*(0.62+rnd()*0.2), r*0.55, deep-1, c, leaf, spread) }
}
func eye(_ p: V, _ d: V, _ r: Double) { // looks along d
    let x = norm(crossp(V(0, 0, 1), d)), y = crossp(d, x); var q: [(V, V, Double, Double)] = [], t: [(Int, Int, Int)] = []
    for j in 0...8 { let a = Double(j)/8*2.1; for k in 0...20 { let g = Double(k)/20*2*Double.pi, m = norm(d*cos(a)+(x*cos(g)+y*sin(g))*sin(a)); q.append((p+m*r, m, 0.5+0.5*cos(g)*min(a/1.6, 1), 0.5-0.5*sin(g)*min(a/1.6, 1))); if j < 8 && k < 20 { let i = j*21+k; t += [(i, i+1, i+21), (i+1, i+22, i+21)] } } }
    put(q, t, "eyeball")
}
func beast(_ r: Double, _ skin: String, _ open: Double, arms: Bool) {
    lathe((0...18).map { let a = Double($0)/18*Double.pi, k = 1+0.035*sin(a*9); return (r*sin(a)*k, r-r*cos(a)*k) }, skin, n: 32)
    let o = V(0, 0, r)
    // mouth: a hollow of glowing flesh with teeth above and below
    let w = r*0.62, h = r*(0.16+0.3*open), mz = -r*0.34
    var q: [(V, V, Double, Double)] = [(o+V(0, -r*0.93, mz), V(0, -1, 0), 0.5, 0.5)], t: [(Int, Int, Int)] = []
    for k in 0...28 { let g = Double(k)/28*2*Double.pi, x = w*cos(g), z = mz+h*sin(g), y = -(max(r*r*1.05-x*x-z*z, 1)).squareRoot(); q.append((o+V(x, y-0.4, z), norm(V(x*0.4, -r, z*0.4)), 0.5+0.5*cos(g), 0.5-0.5*sin(g))); if k < 28 { t.append((0, k+1, k+2)) } }
    put(q, t, "maw")
    for s in [1.0, -1.0] { for i in 0..<9 { let x = (Double(i)-4)/4*w*0.82, k = (1-(x/w)*(x/w)).squareRoot(), z = mz+s*h*k, y = -(max(r*r*1.07-x*x-z*z, 1)).squareRoot(); curl(o+V(x, y-0.2, z), V(0, -0.35, -s), V(0, 0.08, 0), r*(i%2 == 0 ? 0.2 : 0.14), r*0.038, "bone", steps: 3, n: 6) } }
    // lips
    for k in 0..<24 { let a = Double(k)/24*2*Double.pi, b = Double(k+1)/24*2*Double.pi; func e(_ g: Double) -> V { let x = w*1.05*cos(g), z = mz+h*1.12*sin(g); return o+V(x, -(max(r*r*1.04-x*x-z*z, 1)).squareRoot(), z) }; tube(e(a), e(b), r*0.05, r*0.05, skin, n: 6) }
    eye(o+V(0, -r*0.8, r*0.36), norm(V(0, -1, 0.12)), r*0.3)
    for k in 0..<16 { let a = Double(k)/16*2*Double.pi; func e(_ g: Double) -> V { o+V(r*0.31*cos(g), -r*0.88, r*0.38+r*0.27*sin(g)) }; tube(e(a), e(a+0.393), r*0.055, r*0.055, skin, n: 6) }
    for i in 0..<11 { let g = Double(i)*0.62+0.1, up = 0.25+0.7*abs(sin(Double(i)*1.7)), d = norm(V(cos(g), sin(g)*0.6+0.4, up)); curl(o+d*r*0.95, d, V(0, 0.05, 0.14), r*(0.26+0.2*rnd()), r*0.075, "horn", steps: 4) }
    if arms { for s in [-1.0, 1.0] { curl(o+V(s*r*0.93, -r*0.1, 0), V(s, -0.5, 0.1), V(-s*0.16, -0.24, -0.02), r*0.95, r*0.17, skin, steps: 5); for f in 0..<3 { curl(o+V(s*r*1.32, -r*0.85, r*0.02), V(-s*0.2+Double(f-1)*0.35, -1, -0.2), V(0, 0, -0.16), r*0.3, r*0.05, "horn", steps: 3, n: 6) } } }
    else { for i in 0..<5 { let x = Double(i-2)*r*0.24; curl(o+V(x, -r*0.1, -r*0.94), V(x*0.01, 0.1, -1), V(0, -0.12, 0), r*(0.34+0.12*rnd()), r*0.07, skin, steps: 4) } }
}
func skull(_ c: String) {
    move(0, 0.8, 9.6) { ball(5.6, 0, "bone", n: 20) }; move(0, -1.6, 3.4) { box(6.4, 6, 4.4, "bone", cut: 1.2) }
    for i in 0..<5 { move(Double(i)*1.2-2.4, -4.7, 3.1) { box(0.95, 0.9, 2, "white", cut: 0.2) } }
    for s in [-1.0, 1.0] { move(s*2.2, -3.9, 9.2) { ball(1.5, 0, c, n: 12) }; move(s*3.7, -2.4, 6.6) { box(3, 3.4, 1.6, "bone", cut: 0.6) } }
}
func scaled(_ k: Double, _ f: () -> Void) { let b = vs.count; f(); for i in b..<vs.count { vs[i].p = vs[i].p*k } }
model("caco") { beast(31, "cacoskin", 0.15, arms: false) }
model("caco_b") { beast(31, "cacoskin", 1, arms: false) }
model("dolor") { beast(31, "painskin", 0.25, arms: true) }
model("dolor_b") { beast(31, "painskin", 1, arms: true) }
model("alma_perdida") { scaled(1.9) { skull("warmlamp"); for s in [-1.0, 1.0] { curl(V(s*3.6, 0.4, 13), V(s, 0.1, 0.7), V(-s*0.16, -0.05, 0.2), 9, 1.4, "horn", steps: 6) } } }
model("tronco") { seed = 11; tube(V(0, 0, 0), V(1, 0, 22), 14, 10.5, "bark", n: 12); tube(V(1, 0, 22), V(-1, 1, 50), 10.5, 9, "bark", n: 12); tube(V(-1, 1, 50), V(0, 0, 66), 9, 10, "bark", n: 12); for i in 0..<7 { let a = Double(i)*0.9; curl(V(cos(a)*10, sin(a)*10, 6), V(cos(a), sin(a), -0.15), V(0, 0, -0.12), 17, 4.4, "bark", steps: 4) }; for i in 0..<6 { let a = Double(i)*1.05; curl(V(cos(a)*7, sin(a)*7, 63), V(cos(a)*0.5, sin(a)*0.5, 1), V(0, 0, 0), 14+rnd()*8, 3.6, "bark", steps: 3) }; curl(V(8, 0, 42), V(1, 0.2, 0.5), V(0, 0, 0.12), 24, 3.4, "bark", steps: 5) }
for i in 0..<3 {
    model("arbolseco\(i)") { seed = UInt64(31+i*17); for k in 0..<7 { let a = Double(k)*0.9; curl(V(cos(a)*7, sin(a)*7, 7), V(cos(a), sin(a), -0.2), V(0, 0, -0.1), 24, 4.6, "graybark", steps: 4) }; grow(V(0, 0, 0), V(0.12, 0.05, 1), 58, 10.5, 4, "graybark", 0, 0.85) }
    model("arbol\(i)") { seed = UInt64(5+i*23); for k in 0..<6 { let a = Double(k)*1.05; curl(V(cos(a)*3.4, sin(a)*3.4, 4), V(cos(a), sin(a), -0.2), V(0, 0, -0.1), 12, 2.4, "bark", steps: 4) }; grow(V(0, 0, 0), V(0.2, -0.05, 1), 34, 5, 2, "bark", 15, 0.95) }
}
func torch(_ h: Double) { lathe([(0, 0), (9, 0), (9.4, 1.4), (6, 3), (3, 5), (2.1, 7), (2.1, h*0.45), (3.2, h*0.47), (3.2, h*0.5), (2.1, h*0.52), (2.1, h-9), (3.6, h-7), (3, h-6)], "bronze", n: 18); lathe([(3, h-6), (8.4, h-1.5), (9, h), (8.2, h), (7, h-1.6), (0, h-2)], "bronze", n: 18); for k in 0..<4 { let a = Double(k)*1.5708; curl(V(cos(a)*7.6, sin(a)*7.6, h-1), V(cos(a), sin(a), 0.7), V(-cos(a)*0.25, -sin(a)*0.25, 0.2), 8, 0.9, "bronze", steps: 4, n: 6) }; lathe([(7, h-1.8), (0, h-0.6)], "ember", n: 16) }
model("antorcha") { torch(62) }
model("antorcha_b") { torch(34) }
func lamp(_ h: Double) { lathe([(0, 0), (8, 0), (8.6, 1.6), (8.6, 5), (5.4, 8), (4, 9)], "steel", n: 18); lathe([(4, 9), (3.3, 12), (3.3, h*0.62), (4.4, h*0.64), (6.2, h*0.68)], "dark", n: 18); lathe([(5.4, h*0.68), (5.4, h*0.93)], "whitelamp", n: 18); lathe([(6.2, h*0.93), (6.6, h*0.95), (5, h*0.99), (0, h)], "steel", n: 18); for k in 0..<3 { let a = Double(k)*2.0944; tube(V(cos(a)*6.1, sin(a)*6.1, h*0.67), V(cos(a)*6.1, sin(a)*6.1, h*0.94), 0.6, 0.6, "steel", n: 6) } }
model("lampara") { lamp(95) }
model("lampara_b") { lamp(67) }
model("columnaluz") { lathe([(0, 0), (9, 0), (9.4, 2), (9.4, 9), (7.4, 12)], "steel"); lathe([(6.4, 12), (6.4, 42)], "warmlamp"); lathe([(7.4, 42), (9, 45), (8, 52), (4, 57), (0, 57.6)], "steel"); for k in 0..<5 { let a = Double(k)*1.2566; tube(V(cos(a)*7.4, sin(a)*7.4, 11), V(cos(a)*7.4, sin(a)*7.4, 43), 0.8, 0.8, "dark", n: 6) } }
func candle(_ h: Double, _ r: Double) { lathe([(0, 0), (r, 0), (r*0.96, h), (r*0.5, h+0.6), (0, h-0.4)], "wax", n: 12); tube(V(0, 0, h-0.5), V(0.3, 0, h+1.6), 0.25, 0.2, "dark", n: 5) }
model("vela") { lathe([(0, 0), (5.4, 0), (5.8, 1), (4, 1.8), (0, 1.8)], "bronze", n: 14); move(0, 0, 1.6) { candle(10, 2.3) } }
model("candelabro") { lathe([(0, 0), (9.6, 0), (10, 1.6), (5, 4), (2.2, 8), (1.8, 30), (3.2, 32), (1.8, 34), (1.8, 52), (4.6, 54), (4.6, 55), (0, 55)], "bronze", n: 16); move(0, 0, 55) { candle(9, 1.7) }; for k in 0..<4 { let a = Double(k)*1.5708, d = V(cos(a), sin(a), 0); curl(V(0, 0, 42), d+V(0, 0, -0.3), V(0, 0, 0.34), 17, 1.5, "bronze", steps: 6); move(d.x*12.4, d.y*12.4, 47) { lathe([(0, 0), (1.6, 0), (4, 2.4), (4, 3.2), (0, 3.2)], "bronze", n: 12); move(0, 0, 3) { candle(8, 1.6) } } } }
func column(_ h: Double, _ c: String) { var p: [(Double, Double)] = [(0, 0), (19, 0), (19, 4), (17, 6), (16, 9), (13.4, 11)]; let n = Int((h-24)/5); for i in 0..<n { let z = 11+Double(i)*(h-24)/Double(n), s = (h-24)/Double(n); p += [(13, z+s*0.15), (12, z+s*0.5), (13, z+s*0.85)] }; p += [(13.4, h-12), (16, h-9), (18.4, h-7), (18.4, h-2), (17, h), (0, h)]; lathe(p, c, n: 28) }
for (n, h, c) in [("columna1", 67.0, "greenstone"), ("columna2", 49, "greenstone"), ("columna3", 67, "redstone"), ("columna4", 50, "redstone")] { model(n) { column(h, c) } }
model("columna5") { column(38, "graystone"); move(0, 0, 38) { scaled(1) { lathe([(0, 0), (6, 0), (7.4, 3), (7.6, 7), (5.6, 11), (2.6, 13), (2.2, 16), (0, 16.4)], "maw", n: 18) } } }
model("columna6") { column(50, "redstone"); move(0, 0.6, 50) { skull("redglow") } }
model("pilar") { lathe([(0, 0), (15, 0), (15.6, 2), (15.6, 14), (12, 19), (11, 20)], "steel", n: 22); lathe([(10, 20), (10, 60)], "dark", n: 22); lathe([(12, 60), (13, 62), (13, 72), (12, 74)], "steel", n: 22); lathe([(9, 74), (9, 138)], "dark", n: 22); lathe([(11, 138), (14, 142), (14, 152), (11, 154), (0, 154)], "steel", n: 22); box(12, 24, 20, "screen", side: "steel", cut: 1.2, z: 26); for k in 0..<6 { let a = Double(k)*1.0472; tube(V(cos(a)*11.4, sin(a)*11.4, 73), V(cos(a)*11.4, sin(a)*11.4, 140), 1.1, 1.1, "steel", n: 6) }; for i in 0..<5 { ring(10, 0.9, 82+Double(i)*12, "bluecard") } }
model("ojo") { move(0, 0, 0) { ball(13.4, 30, "cacoskin", n: 24); eye(V(0, -1.6, 30), V(0, -1, 0), 13.4); for i in 0..<8 { let a = Double(i)*0.785; curl(V(cos(a)*13, 1, 30+sin(a)*13), V(cos(a), -0.2, sin(a)), V(-cos(a)*0.2, -0.16, -sin(a)*0.2), 13, 2.2, "horn", steps: 5) } } }
model("craneos") { for i in 0..<3 { let a = Double(i)*2.0944-1.5708; move(cos(a)*7.4, sin(a)*7.4, 0, a+1.5708) { skull("warmlamp") } }; move(0, 0, 11) { skull("redglow") } }
print("\ncells", cur)
