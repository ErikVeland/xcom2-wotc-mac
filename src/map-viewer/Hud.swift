// Draws the panels over the picture: aims, enemies in sight, the soldier, the shot and the buttons. The look is this viewer's own.
import AppKit

final class Hud: NSView {
    var screen = Screen() { didSet { if screen != oldValue { needsDisplay = true } } }
    var press: (String) -> Void = { _ in }, pick: (Int) -> Void = { _ in }
    private var spots: [(rect: NSRect, act: () -> Void)] = []  // what can be clicked, as it was last drawn

    private static let back = NSColor(calibratedWhite: 0.07, alpha: 0.9), ink = NSColor(calibratedWhite: 0.96, alpha: 1), faint = NSColor(calibratedWhite: 0.76, alpha: 1)
    private static let ours = NSColor.systemTeal, theirs = NSColor.systemRed, good = NSColor.systemGreen, warm = NSColor.systemOrange

    override var isFlipped: Bool { true }
    /// Only the buttons take clicks. Everything else goes through to the map.
    override func hitTest(_ point: NSPoint) -> NSView? { spots.contains { $0.rect.contains(convert(point, from: superview)) } ? self : nil }
    override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }
    override func mouseDown(with event: NSEvent) { spots.first { $0.rect.contains(convert(event.locationInWindow, from: nil)) }?.act() }

    override func draw(_ dirty: NSRect) {
        spots = []
        heading()
        goals()
        enemies()
        soldier()
        buttons()
        shot()
    }

    // MARK: Pieces

    private func line(_ text: String, _ size: CGFloat = 13, _ colour: NSColor = Hud.ink, _ weight: NSFont.Weight = .regular) -> NSAttributedString {
        NSAttributedString(string: text, attributes: [.font: NSFont.systemFont(ofSize: size, weight: weight), .foregroundColor: colour])
    }
    private func panel(_ r: NSRect, _ colour: NSColor = Hud.back, edge: NSColor? = nil) {
        let path = NSBezierPath(roundedRect: r, xRadius: 10, yRadius: 10)
        colour.setFill(); path.fill()
        if let edge { edge.setStroke(); path.lineWidth = 2; path.stroke() }
    }
    private func centred(_ text: NSAttributedString, x: CGFloat, y: CGFloat) { text.draw(at: NSPoint(x: x - text.size().width / 2, y: y)) }
    private func symbol(_ name: String, _ size: CGFloat, _ colour: NSColor, in r: NSRect) {
        let style = NSImage.SymbolConfiguration(pointSize: size, weight: .medium).applying(.init(paletteColors: [colour]))
        guard let image = NSImage(systemSymbolName: name, accessibilityDescription: nil)?.withSymbolConfiguration(style) else { return }
        let s = image.size
        image.draw(in: NSRect(x: r.midX - s.width / 2, y: r.midY - s.height / 2, width: s.width, height: s.height), from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: true, hints: nil)
    }
    private func pips(_ full: Int, of most: Int, at p: NSPoint, _ colour: NSColor, width: CGFloat = 14) {
        for k in 0..<most {
            (k < full ? colour : NSColor(calibratedWhite: 1, alpha: 0.16)).setFill()
            NSBezierPath(roundedRect: NSRect(x: p.x + CGFloat(k) * (width + 3), y: p.y, width: width, height: 9), xRadius: 2, yRadius: 2).fill()
        }
    }

    // MARK: Panels

    private func heading() {
        let text = line(screen.title, 15, Hud.ink, .semibold), w = text.size().width + 32
        panel(NSRect(x: bounds.midX - w / 2, y: 14, width: w, height: 32))
        centred(text, x: bounds.midX, y: 21)
        guard !screen.message.isEmpty else { return }
        let message = line(screen.message, 14), m = message.size().width + 28
        panel(NSRect(x: bounds.midX - m / 2, y: 54, width: m, height: 30))
        centred(message, x: bounds.midX, y: 60)
    }

    private func goals() {
        guard !screen.goals.isEmpty else { return }
        panel(NSRect(x: 16, y: 14, width: 270, height: CGFloat(screen.goals.count) * 24 + 16))
        for (k, goal) in screen.goals.enumerated() {
            let y = 22 + CGFloat(k) * 24
            symbol(goal.done ? "checkmark.circle.fill" : "circle", 13, goal.done ? Hud.good : Hud.faint, in: NSRect(x: 26, y: y, width: 18, height: 18))
            line(goal.text, 13, goal.done ? Hud.faint : Hud.ink, .medium).draw(at: NSPoint(x: 52, y: y))
        }
    }

    private func enemies() {
        for (k, e) in screen.enemies.enumerated() {
            let r = NSRect(x: bounds.maxX - 176, y: 14 + CGFloat(k) * 40, width: 160, height: 34)
            panel(r, edge: e.chosen ? Hud.theirs : nil)
            symbol(e.open ? "exclamationmark.triangle.fill" : "shield.lefthalf.filled", 13, e.open ? Hud.warm : Hud.faint, in: NSRect(x: r.minX + 8, y: r.minY + 8, width: 18, height: 18))
            line(e.name, 13, e.inReach ? Hud.ink : Hud.faint, .medium).draw(at: NSPoint(x: r.minX + 34, y: r.minY + 9))
            spots.append((r, { [weak self] in self?.pick(e.unit) }))
        }
    }

    private func soldier() {
        guard let s = screen.soldier else { return }
        let tall: CGFloat = 112 + CGFloat(s.notes.count) * 18, r = NSRect(x: 16, y: bounds.maxY - tall - 16, width: 250, height: tall), x = r.minX + 14
        panel(r)
        line(s.name, 17, Hud.ink, .semibold).draw(at: NSPoint(x: x, y: r.minY + 10))
        for k in 0..<2 {  // the actions that are left
            (k < s.actions ? Hud.ours : NSColor(calibratedWhite: 1, alpha: 0.16)).setFill()
            NSBezierPath(ovalIn: NSRect(x: r.maxX - 44 + CGFloat(k) * 16, y: r.minY + 15, width: 11, height: 11)).fill()
        }
        let rows = [("Health", s.health, s.most, Hud.ours), ("Ammo", s.ammo, s.clip, s.ammo == 0 ? Hud.warm : Hud.ink)]
        for (k, row) in rows.enumerated() {
            let y = r.minY + 40 + CGFloat(k) * 22
            line(row.0, 12, row.0 == "Ammo" && s.ammo == 0 ? Hud.warm : Hud.faint).draw(at: NSPoint(x: x, y: y))
            pips(row.1, of: row.2, at: NSPoint(x: x + 60, y: y + 4), row.3)
        }
        line("Will", 12, Hud.faint).draw(at: NSPoint(x: x, y: r.minY + 84))
        line("\(s.will) of \(s.calm)", 12).draw(at: NSPoint(x: x + 60, y: r.minY + 84))
        for (k, note) in s.notes.enumerated() { line(note, 12, note == "Hidden" ? Hud.ours : Hud.warm, .medium).draw(at: NSPoint(x: x, y: r.minY + 104 + CGFloat(k) * 18)) }
    }

    private func buttons() {
        let wide: CGFloat = 84, gap: CGFloat = 8, left = bounds.midX - (CGFloat(screen.buttons.count) * (wide + gap) - gap) / 2
        for (k, b) in screen.buttons.enumerated() {
            let r = NSRect(x: left + CGFloat(k) * (wide + gap), y: bounds.maxY - 80, width: wide, height: 64), colour = b.ready ? Hud.ink : NSColor(calibratedWhite: 0.45, alpha: 1)
            panel(r, edge: b.chosen ? Hud.ours : nil)
            symbol(b.symbol, 19, b.ready ? (b.chosen ? Hud.ours : Hud.ink) : colour, in: NSRect(x: r.minX, y: r.minY + 7, width: wide, height: 28))
            centred(line(b.name, 11, colour, .medium), x: r.midX, y: r.minY + 42)
            line(b.key == "\r" ? "\u{21A9}" : b.key, 10, Hud.faint, .semibold).draw(at: NSPoint(x: r.minX + 7, y: r.minY + 5))
            spots.append((r, { [weak self] in self?.press(b.key) }))  // a button that is not ready says why
        }
    }

    private func shot() {
        guard let s = screen.shot else { return }
        let rows = max(s.why.filter { !$0.critical }.count, s.why.filter(\.critical).count), tall = 92 + CGFloat(rows) * 18
        let r = NSRect(x: bounds.midX - 260, y: bounds.maxY - 96 - tall, width: 520, height: tall)
        panel(r)
        centred(line(s.target, 15, Hud.theirs, .semibold), x: r.midX, y: r.minY + 10)
        pips(s.health, of: s.most, at: NSPoint(x: r.midX - CGFloat(s.most) * 13 / 2, y: r.minY + 33), Hud.theirs, width: 10)
        centred(line("\(s.damage.lowerBound) to \(s.damage.upperBound) damage", 13), x: r.midX, y: r.minY + 48)
        if s.odds.graze > 0 { centred(line("\(s.odds.graze)% graze", 12, Hud.faint), x: r.midX, y: r.minY + 66) }
        for (critical, x, name, value) in [(false, r.minX + 90, "to hit", s.odds.hit), (true, r.maxX - 90, "critical", min(s.odds.critical, s.odds.hit))] {
            centred(line("\(value)%", 30, critical ? Hud.warm : Hud.ink, .bold), x: x, y: r.minY + 10)
            centred(line(name, 12, Hud.faint), x: x, y: r.minY + 48)
            if critical, value == 0 { centred(line("The target has cover", 12, Hud.faint), x: x, y: r.minY + 78) }
            for (k, reason) in s.why.filter({ $0.critical == critical }).enumerated() {
                let y = r.minY + 78 + CGFloat(k) * 18, number = line(reason.value > 0 ? "+\(reason.value)" : "\(reason.value)", 12, reason.value > 0 ? Hud.good : Hud.theirs, .semibold)
                line(reason.name, 12, Hud.faint).draw(at: NSPoint(x: x - 76, y: y))
                number.draw(at: NSPoint(x: x + 82 - number.size().width, y: y))
            }
        }
    }
}
