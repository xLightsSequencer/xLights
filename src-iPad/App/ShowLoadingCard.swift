import SwiftUI

/// The show-folder loading screen: the desktop startup splash's card, with
/// the logo's bulbs lighting up as the load advances
/// (src-ui-wx/app-shell/SplashDialog.cpp). At full width it has the desktop's
/// 640x340 layout; in a narrow window only the logo shrinks, never the text.
struct ShowLoadingCard: View {
    let status: String
    let percent: Int

    private static let width: CGFloat = 640
    private static let logoAreaHeight: CGFloat = 229
    private static let logoOrigin = CGPoint(x: 56, y: 40)
    private static let logoSize = CGSize(width: 528, height: 189)
    private static let textMargin: CGFloat = 62
    private static let publisherLogoWidth: CGFloat = 260
    private static let iCloudNote = "Large iCloud-backed folders may take a few moments."

    // Where the logo's row of bulbs sits, relative to the logo.
    private static let bulbFirstX: CGFloat = 10.1
    private static let bulbSpacing: CGFloat = 20.68
    private static let bulbY: CGFloat = 154.9

    private struct Bulb {
        let slot: Int // the tail of the "g" takes slots 10 and 13
        let r: Double, g: Double, b: Double
    }

    private static let bulbs: [Bulb] = [
        Bulb(slot: 0, r: 2, g: 164, b: 219), Bulb(slot: 1, r: 13, g: 139, b: 202),
        Bulb(slot: 2, r: 24, g: 114, b: 186), Bulb(slot: 3, r: 35, g: 89, b: 169),
        Bulb(slot: 4, r: 47, g: 63, b: 152), Bulb(slot: 5, r: 72, g: 47, b: 143),
        Bulb(slot: 6, r: 111, g: 41, b: 141), Bulb(slot: 7, r: 149, g: 34, b: 139),
        Bulb(slot: 8, r: 188, g: 27, b: 137), Bulb(slot: 9, r: 227, g: 20, b: 135),
        Bulb(slot: 11, r: 233, g: 29, b: 100), Bulb(slot: 12, r: 233, g: 35, b: 81),
        Bulb(slot: 14, r: 235, g: 53, b: 46), Bulb(slot: 15, r: 239, g: 93, b: 45),
        Bulb(slot: 16, r: 242, g: 133, b: 45), Bulb(slot: 17, r: 246, g: 173, b: 44),
        Bulb(slot: 18, r: 250, g: 214, b: 43), Bulb(slot: 19, r: 223, g: 223, b: 48),
        Bulb(slot: 20, r: 168, g: 207, b: 57), Bulb(slot: 21, r: 114, g: 191, b: 65),
        Bulb(slot: 22, r: 60, g: 175, b: 74), Bulb(slot: 23, r: 6, g: 159, b: 83),
    ]

    private typealias RGB = (r: Double, g: Double, b: Double)

    /// Follows the system appearance; the logo's letters switch with it
    /// (the SplashLogo asset has a dark-appearance variant).
    private struct Palette {
        let backgroundTop: RGB
        let backgroundBottom: RGB
        let border: RGB
        let footerLine: RGB
        let text: RGB
        let secondaryText: RGB
        let unlitFade: Double // how far an unlit bulb fades into the background
    }

    private static let darkPalette = Palette(backgroundTop: (12, 18, 38), backgroundBottom: (27, 33, 64),
                                             border: (58, 68, 104), footerLine: (44, 53, 87),
                                             text: (213, 219, 240), secondaryText: (147, 160, 200), unlitFade: 0.72)
    private static let lightPalette = Palette(backgroundTop: (250, 251, 253), backgroundBottom: (232, 235, 243),
                                              border: (190, 197, 216), footerLine: (212, 217, 230),
                                              text: (33, 40, 68), secondaryText: (84, 96, 138), unlitFade: 0.6)

    @Environment(\.colorScheme) private var colorScheme

    private var palette: Palette { colorScheme == .dark ? Self.darkPalette : Self.lightPalette }

    private static func color(_ c: RGB) -> Color { Color(red: c.r / 255, green: c.g / 255, blue: c.b / 255) }

    private static func blend(_ bulb: Bulb, toward other: RGB,
                              _ amount: Double, opacity: Double = 1) -> Color {
        func mix(_ from: Double, _ to: Double) -> Double { (from + (to - from) * amount) / 255 }
        return Color(red: mix(bulb.r, other.r), green: mix(bulb.g, other.g),
                     blue: mix(bulb.b, other.b), opacity: opacity)
    }

    private static let white: RGB = (255, 255, 255)

    private var litCount: Int {
        Int((Double(Self.bulbs.count) * Double(min(max(percent, 0), 100)) / 100).rounded())
    }

    private var version: String {
        let v = XLSequenceDocument.appVersion()
        return v.isEmpty ? (Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? "") : v
    }

    var body: some View {
        GeometryReader { geo in
            ScrollView {
                VStack(spacing: 32) {
                    card(width: min(Self.width, max(geo.size.width - 32, 64)))
                    Image("KulpLightsLogo")
                        .resizable()
                        .scaledToFit()
                        .frame(maxWidth: Self.publisherLogoWidth)
                }
                .padding(16)
                .frame(maxWidth: .infinity, minHeight: geo.size.height)
            }
            .scrollBounceBehavior(.basedOnSize)
        }
        .accessibilityElement(children: .ignore)
        .accessibilityLabel(status)
        .accessibilityValue("\(min(max(percent, 0), 100)) percent")
        .accessibilityHint(Self.iCloudNote)
    }

    private func card(width: CGFloat) -> some View {
        let palette = self.palette
        let scale = width / Self.width
        return VStack(spacing: 0) {
            logo(palette: palette)
                .scaleEffect(scale, anchor: .topLeading)
                .frame(width: width, height: Self.logoAreaHeight * scale, alignment: .topLeading)
            Text(status)
                .font(.subheadline)
                .foregroundStyle(Self.color(palette.text))
                .fixedSize(horizontal: false, vertical: true)
                .padding(.vertical, 8)
                .frame(maxWidth: .infinity, minHeight: 56, alignment: .leading)
                .padding(.horizontal, Self.textMargin * scale)
                .padding(.bottom, 7)
            footer(palette: palette)
                .font(.caption)
                .padding(.vertical, 10)
                .frame(maxWidth: .infinity, minHeight: 48, alignment: .leading)
                .padding(.horizontal, Self.textMargin * scale)
                .overlay(alignment: .top) {
                    Rectangle()
                        .fill(Self.color(palette.footerLine))
                        .frame(height: 1)
                }
        }
        .frame(width: width)
        .background(LinearGradient(colors: [Self.color(palette.backgroundTop), Self.color(palette.backgroundBottom)],
                                   startPoint: .top, endPoint: .bottom))
        .clipShape(RoundedRectangle(cornerRadius: 14, style: .continuous))
        .overlay(RoundedRectangle(cornerRadius: 14, style: .continuous).strokeBorder(Self.color(palette.border), lineWidth: 1))
        .shadow(color: .black.opacity(colorScheme == .dark ? 0.25 : 0.12), radius: 18, y: 8)
        .animation(.easeOut(duration: 0.3), value: litCount)
    }

    private func logo(palette: Palette) -> some View {
        ZStack(alignment: .topLeading) {
            Image("SplashLogo")
                .resizable()
                .frame(width: Self.logoSize.width, height: Self.logoSize.height)
                .offset(x: Self.logoOrigin.x, y: Self.logoOrigin.y)
            ForEach(Self.bulbs.indices, id: \.self) { i in
                bulb(Self.bulbs[i], lit: i < litCount, palette: palette)
                    .position(x: Self.logoOrigin.x + Self.bulbFirstX + CGFloat(Self.bulbs[i].slot) * Self.bulbSpacing,
                              y: Self.logoOrigin.y + Self.bulbY)
            }
        }
        .frame(width: Self.width, height: Self.logoAreaHeight, alignment: .topLeading)
    }

    private func footer(palette: Palette) -> some View {
        let note = Text(Self.iCloudNote)
            .foregroundStyle(Self.color(palette.secondaryText))
        let versionText = Text(version)
            .foregroundStyle(Self.color(palette.text))
        return ViewThatFits(in: .horizontal) {
            HStack {
                note
                Spacer(minLength: 12)
                versionText
            }
            VStack(alignment: .leading, spacing: 4) {
                note
                versionText
            }
            .fixedSize(horizontal: false, vertical: true)
        }
    }

    private func bulb(_ bulb: Bulb, lit: Bool, palette: Palette) -> some View {
        ZStack {
            Circle()
                .fill(RadialGradient(colors: [Self.blend(bulb, toward: Self.white, 0.2, opacity: 190 / 255),
                                              Self.blend(bulb, toward: Self.white, 0.2, opacity: 0)],
                                     center: .center, startRadius: 0, endRadius: 15))
                .frame(width: 30, height: 30)
                .opacity(lit ? 1 : 0)
            Circle()
                .fill(lit ? Self.blend(bulb, toward: Self.white, 0.25)
                          : Self.blend(bulb, toward: palette.backgroundTop, palette.unlitFade))
                .frame(width: 9.2, height: 9.2)
            Circle()
                .fill(Color.white.opacity(215 / 255))
                .frame(width: 3.2, height: 3.2)
                .offset(x: -1.2, y: -1.2)
                .opacity(lit ? 1 : 0)
        }
    }
}
