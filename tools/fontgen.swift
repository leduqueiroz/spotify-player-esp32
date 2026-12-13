// Gera uma fonte suave da TFT_eSPI (formato .vlw) como array em PROGMEM.
// Usa só CoreText/CoreGraphics do macOS (nada para instalar).
//
// Uso: swift tools/fontgen.swift <fonte.ttf> <tamanho_px> <full|clock> <NOME_ARRAY> <saida.h>
//
// Formato .vlw (inteiros de 32 bits, big-endian):
//   cabeçalho: nGlifos, versão(11), tamanho, 0, ascent, descent
//   por glifo: unicode, altura, largura, xAdvance, dY (topo acima da linha de base), dX, 0
//   depois: os bitmaps, 1 byte de alfa por pixel, na ordem dos glifos.
import CoreGraphics
import CoreText
import Foundation

func die(_ msg: String) -> Never {
    FileHandle.standardError.write((msg + "\n").data(using: .utf8)!)
    exit(1)
}

let args = CommandLine.arguments
if args.count != 6 { die("uso: fontgen.swift <ttf> <px> <full|clock> <NOME> <saida.h>") }
let ttfURL = URL(fileURLWithPath: args[1])
guard let px = Double(args[2]), px > 0 else { die("tamanho inválido") }
let charsetName = args[3]
let arrayName = args[4]
let outPath = args[5]

guard let descs = CTFontManagerCreateFontDescriptorsFromURL(ttfURL as CFURL) as? [CTFontDescriptor],
      let desc = descs.first else { die("não consegui ler \(args[1])") }
let font = CTFontCreateWithFontDescriptor(desc, CGFloat(px), nil)

var codepoints: [UInt16] = []
switch charsetName {
case "full":
    codepoints += Array(0x20...0x7E).map { UInt16($0) }
    codepoints += Array(0xA1...0xFF).map { UInt16($0) }
    codepoints += [0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2026]
case "clock":
    codepoints = Array(" 0123456789:".utf16)
default:
    die("charset desconhecido: \(charsetName)")
}
codepoints = Array(Set(codepoints)).sorted()

struct Glyph { var cp: UInt16; var w: Int; var h: Int; var adv: Int; var dY: Int; var dX: Int; var bits: [UInt8] }
var glyphs: [Glyph] = []
var missing: [UInt16] = []

for cp in codepoints {
    var ch = cp
    var g: CGGlyph = 0
    if !CTFontGetGlyphsForCharacters(font, &ch, &g, 1) || g == 0 { missing.append(cp); continue }
    var rect = CGRect.zero
    CTFontGetBoundingRectsForGlyphs(font, .horizontal, &g, &rect, 1)
    var advSize = CGSize.zero
    CTFontGetAdvancesForGlyphs(font, .horizontal, &g, &advSize, 1)
    let adv = Int(advSize.width.rounded())

    if rect.isEmpty || rect.width < 0.01 {
        glyphs.append(Glyph(cp: cp, w: 0, h: 0, adv: adv, dY: 0, dX: 0, bits: []))
        continue
    }
    let x0 = Int(floor(rect.minX)), x1 = Int(ceil(rect.maxX))
    let y0 = Int(floor(rect.minY)), y1 = Int(ceil(rect.maxY))
    let w = max(1, x1 - x0), h = max(1, y1 - y0)
    if w > 255 || h > 255 { die("glifo grande demais") }

    var buf = [UInt8](repeating: 0, count: w * h)
    buf.withUnsafeMutableBytes { raw in
        guard let ctx = CGContext(data: raw.baseAddress, width: w, height: h, bitsPerComponent: 8,
                                  bytesPerRow: w, space: CGColorSpaceCreateDeviceGray(),
                                  bitmapInfo: CGImageAlphaInfo.none.rawValue) else { die("CGContext") }
        ctx.setAllowsAntialiasing(true)
        ctx.setShouldAntialias(true)
        ctx.setAllowsFontSmoothing(false)
        ctx.setShouldSmoothFonts(false)
        ctx.setAllowsFontSubpixelPositioning(false)
        ctx.setShouldSubpixelPositionFonts(false)
        ctx.setFillColor(gray: 1, alpha: 1)
        var pos = CGPoint(x: -CGFloat(x0), y: -CGFloat(y0))
        CTFontDrawGlyphs(font, &g, &pos, 1, ctx)
    }
    // A memória do CGBitmapContext já vem de cima para baixo.
    glyphs.append(Glyph(cp: cp, w: w, h: h, adv: adv, dY: y1, dX: x0, bits: buf))
}

var out = [UInt8]()
func put32(_ v: Int) {
    let u = UInt32(bitPattern: Int32(truncatingIfNeeded: v))
    out += [UInt8(u >> 24 & 0xFF), UInt8(u >> 16 & 0xFF), UInt8(u >> 8 & 0xFF), UInt8(u & 0xFF)]
}
put32(glyphs.count); put32(11); put32(Int(px)); put32(0)
put32(Int(CTFontGetAscent(font).rounded())); put32(Int(CTFontGetDescent(font).rounded()))
for g in glyphs { put32(Int(g.cp)); put32(g.h); put32(g.w); put32(g.adv); put32(g.dY); put32(g.dX); put32(0) }
for g in glyphs { out += g.bits }

var s = "// Gerado por tools/fontgen.swift a partir de \(ttfURL.lastPathComponent) (SIL OFL 1.1).\n"
s += "// \(Int(px)) px, charset \(charsetName), \(glyphs.count) glifos, \(out.count) bytes. Não edite à mão.\n"
s += "#pragma once\n#include <pgmspace.h>\n\nconst uint8_t \(arrayName)[] PROGMEM = {\n"
var line = ""
for (i, b) in out.enumerated() {
    line += String(format: "0x%02X,", b)
    if i % 24 == 23 { s += line + "\n"; line = "" }
}
if !line.isEmpty { s += line + "\n" }
s += "};\n"
do { try s.write(toFile: outPath, atomically: true, encoding: .utf8) } catch { die("não consegui gravar \(outPath)") }
let miss = missing.map { String(format: "U+%04X", $0) }.joined(separator: " ")
print("\(arrayName): \(glyphs.count) glifos, \(out.count) bytes" + (missing.isEmpty ? "" : " (sem glifo: \(miss))"))
