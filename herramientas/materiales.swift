// materiales.swift <ambientCG folders> <out>: packs each material into three pictures:
// color, normal + roughness, height.
import Foundation
import CoreGraphics
import ImageIO
let src = CommandLine.arguments[1], out = CommandLine.arguments[2], N = 1024
let ids = ["MetalPlates006", "MetalPlates013", "MetalPlates001", "DiamondPlate008C", "Marble012", "Concrete034", "Concrete042A", "Bricks059", "Bricks076C", "Rock030", "Ground054", "Planks012"]
func load(_ p: String) -> [UInt8]? {
    guard let s = CGImageSourceCreateWithURL(URL(fileURLWithPath: p) as CFURL, nil), let im = CGImageSourceCreateImageAtIndex(s, 0, nil) else { return nil }
    var b = [UInt8](repeating: 0, count: N*N*4)
    let sp = im.colorSpace?.model == .rgb ? im.colorSpace! : CGColorSpaceCreateDeviceRGB()
    b.withUnsafeMutableBytes { let c = CGContext(data: $0.baseAddress, width: N, height: N, bitsPerComponent: 8, bytesPerRow: N*4, space: sp, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!; c.interpolationQuality = .high; c.draw(im, in: CGRect(x: 0, y: 0, width: N, height: N)) }
    return b
}
func save(_ b: [UInt8], _ p: String) {
    var b = b
    b.withUnsafeMutableBytes { let c = CGContext(data: $0.baseAddress, width: N, height: N, bitsPerComponent: 8, bytesPerRow: N*4, space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!
        let d = CGImageDestinationCreateWithURL(URL(fileURLWithPath: p) as CFURL, "public.jpeg" as CFString, 1, nil)!; CGImageDestinationAddImage(d, c.makeImage()!, [kCGImageDestinationLossyCompressionQuality: 0.88] as CFDictionary); CGImageDestinationFinalize(d) }
}
for (k, id) in ids.enumerated() {
    let base = "\(src)/\(id)/\(id)_1K-JPG_"
    guard let c = load(base+"Color.jpg"), var n = load(base+"NormalDX.jpg"), let r = load(base+"Roughness.jpg"), var h = load(base+"Displacement.jpg") else { print("falta", id); exit(1) }
    let ao = load(base+"AmbientOcclusion.jpg")
    var lo = 255, hi = 0
    for i in 0..<N*N { lo = min(lo, Int(h[i*4])); hi = max(hi, Int(h[i*4])) }
    var c2 = c
    for i in 0..<N*N { n[i*4+2] = r[i*4]; let v = UInt8((Int(h[i*4])-lo)*255/max(hi-lo, 1)); h[i*4] = v; h[i*4+1] = v; h[i*4+2] = v
        if let a = ao { let f = 0.45+0.55*Double(a[i*4])/255; for q in 0..<3 { c2[i*4+q] = UInt8(Double(c[i*4+q])*f) } } }
    let f = String(format: "%@/mat_%02d_", out, k)
    save(c2, f+"c.jpg"); save(n, f+"n.jpg"); save(h, f+"h.jpg"); print(id, hi-lo)
}
