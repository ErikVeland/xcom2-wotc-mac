// Puts a battle on screen: plays its events back, draws its units and overlays, and turns clicks and keys into orders.
import Foundation

struct Mark { var corner, along, up, colour: SIMD4<Float> }

final class Stage {
    static let squadStart = SIMD2<Float>(-384, -2688), enemyStart = SIMD2<Float>(768, 400), speed: Float = 520
    private(set) var battle: Battle
    private let field: Field
    private(set) var chosen = 0, aimed: Int?, hover: Int?
    private var shown: [Point], standing: [Bool], awake: [Bool]  // as the screen has them, which lags behind the rules
    private var waiting: [Event] = [], walk: [Point] = [], clock: Float = 0, tracer: (Point, Point, SIMD4<Float>)?
    private var way = Reach(), message = ""
    private var focus: Point?  // where the camera should look, when it changes

    struct Rules: Decodable { let squad, enemies: [Kind] }

    init(field: Field, rules: Rules, seed: UInt64) {
        self.field = field
        battle = Self.newBattle(field, rules, seed)
        shown = battle.units.map { field.places[$0.at].position }
        standing = battle.units.map(\.alive)
        awake = battle.units.map(\.awake)
        choose(0)
    }

    private static func newBattle(_ field: Field, _ rules: Rules, _ seed: UInt64) -> Battle {
        func spots(_ start: SIMD2<Float>, _ count: Int) -> [Int] {
            let open = field.places.indices.filter { !field.links[$0].isEmpty }
            func far(_ i: Int) -> Float { let p = field.places[i].position; return length(Point(p.x - start.x, p.y - start.y, p.z * 3)) }
            // The start must be part of the main ground, not a shut-off corner.
            let near = open.sorted { far($0) < far($1) }.prefix(60)
            guard let first = near.first(where: { field.reach(from: $0, limit: 15).cost.count > 120 }) ?? near.first else { return [] }
            return Array(field.reach(from: first, limit: 5).cost.sorted { ($0.value, $0.key) < ($1.value, $1.key) }.map(\.key)
                .filter { i in let p = field.places[i].position; return (Int(p.x / Field.tile) + Int(p.y / Field.tile)) % 2 == 0 }.prefix(count))
        }
        return Battle(field: field, squad: Array(zip(rules.squad, spots(squadStart, rules.squad.count))),
                      enemies: Array(zip(rules.enemies, spots(enemyStart, rules.enemies.count))), seed: seed)
    }

    func takeFocus() -> Point? { defer { focus = nil }; return focus }
    var busy: Bool { !waiting.isEmpty || !walk.isEmpty || clock > 0 }
    private var mine: Bool { !busy && battle.winner == nil && battle.turn == .squad }

    // MARK: Orders from the player

    private func choose(_ u: Int) {
        (chosen, aimed) = (u, nil)
        way = battle.reach(u)
        focus = shown[u]
    }

    private func nextSoldier() {
        let squad = battle.living(.squad), after = squad.filter { $0 > chosen } + squad.filter { $0 <= chosen }
        if let next = after.first(where: { battle.units[$0].actions > 0 }) ?? after.first { choose(next) }
    }

    func click() {
        guard mine, let hover else { return }
        if let u = battle.units.indices.first(where: { standing[$0] && battle.units[$0].at == hover }) {
            if battle.units[u].side == .squad { choose(u) } else if awake[u] { aim(u) }
        } else if battle.move(chosen, to: hover) { ordered() }
    }

    private func aim(_ t: Int) {
        if battle.targets(chosen).contains(t) { aimed = t; message = "" } else { message = "No line of sight." }
    }

    /// Returns false for keys the battle does not use.
    func press(_ key: String) -> Bool {
        guard ["\t", "1", "2", "3", "4", "\r", "f"].contains(key) else { return false }
        guard mine else { return true }
        switch key {
        case "\t": nextSoldier()
        case "f":
            let seen = battle.targets(chosen)
            if let next = seen.first(where: { $0 > aimed ?? -1 }) ?? seen.first { aimed = next; message = "" } else { message = "No enemy in sight." }
        case "1":
            if let aimed, battle.shoot(chosen, aimed) { ordered() } else { message = battle.units[chosen].ammo == 0 ? "Out of ammunition. Press 3 to reload." : "Pick an enemy first: click one or press F." }
        case "2": if battle.watch(chosen) { ordered() }
        case "3": if battle.reload(chosen) { ordered() }
        case "4": if battle.hunker(chosen) { ordered() } else { message = "Hunkering down needs cover." }
        default: battle.endTurn(); ordered()
        }
        return true
    }

    private func ordered() { aimed = nil; message = ""; way = Reach(); waiting += battle.takeEvents() }

    // MARK: Playing events back

    func advance(_ dt: Float) {
        guard busy else { return }
        clock = max(clock - dt, 0)
        if clock == 0 { tracer = nil }
        if !walk.isEmpty, case .walk(let u, _)? = waiting.first {
            var left = dt * Self.speed
            while left > 0, let next = walk.first {
                let gap = next - shown[u], far = length(gap)
                if far > left { shown[u] += gap / far * left; return }
                shown[u] = next; left -= far
                walk.removeFirst()
            }
            if walk.isEmpty { finish() }
            return
        }
        if clock == 0, let event = waiting.first { start(event) }
    }

    private func finish() {
        waiting.removeFirst()
        guard waiting.isEmpty, clock == 0, battle.winner == nil else { return }
        if !battle.units[chosen].alive || battle.units[chosen].actions == 0 { nextSoldier() } else { way = battle.reach(chosen) }
    }

    private func start(_ event: Event) {
        func name(_ u: Int) -> String { battle.units[u].kind.name }
        switch event {
        case .walk(let u, let route):
            walk = route.map { field.places[$0].position }
            if battle.units[u].side == .enemy { focus = walk.last }
            return
        case .shot(let u, let t, let outcome, let reaction):
            let way = shown[t] - shown[u], chest = Point(0, 0, Field.chest), lead = reaction ? "Overwatch: " : ""
            var end = shown[t] + chest
            switch outcome {
            case .miss: end += way * 0.4 + Point(0, 0, 40); message = "\(lead)\(name(u)) missed \(name(t))."
            case .hit(let n): message = "\(lead)\(name(u)) hit \(name(t)) for \(n)."
            case .critical(let n): message = "\(lead)Critical! \(name(u)) hit \(name(t)) for \(n)."
            }
            tracer = (shown[u] + chest, end, outcome == .miss ? SIMD4(1, 1, 1, 0.8) : SIMD4(1, 0.35, 0.1, 1))
            clock = 0.9
        case .fell(let u): standing[u] = false; message += " \(name(u)) is down."; clock = 0.6
        case .note(let u, let text): message = "\(name(u)): \(text)."; clock = 0.5
        case .noticed(let group): for u in group { awake[u] = true }; focus = shown[group[0]]; message = "You have been spotted."; clock = 1
        case .turn(let side): message = side == .squad ? "Your turn." : "Enemy turn."; clock = 0.5
        case .over(let won): message = won ? "You won. Press R for another battle." : "Your squad is lost. Press R to try again."
        }
        finish()
    }

    // MARK: Drawing

    /// The line of text at the bottom of the window.
    func status() -> String {
        guard battle.winner == nil, battle.units.indices.contains(chosen) else { return message }
        let u = battle.units[chosen]
        var text = "\(u.kind.name)   Health \(u.health)/\(u.kind.health)   Ammo \(u.ammo)/\(u.kind.clip)   Actions \(u.actions)"
        if let aimed {
            let o = battle.odds(chosen, on: aimed), t = battle.units[aimed]
            text += "\n\(t.kind.name): \(o.hit)% to hit, \(o.critical)% critical, \(["no", "half", "full"][o.cover]) cover, health \(t.health)/\(t.kind.health). Press 1 to fire."
        } else if !message.isEmpty { text += "\n" + message }
        return text
    }

    /// Find what a ray from the eye points at: a unit first, or else a place.
    func point(from eye: Point, along ray: Point, below cut: Float) {
        hover = nil
        guard !busy else { return }
        var best = Float.infinity
        for u in battle.units.indices where standing[u] {
            let middle = shown[u] + Point(0, 0, 64), t = dot(middle - eye, ray), off = eye + ray * t - middle
            if t > 0, t < best, abs(off.z) < 75, length(Point(off.x, off.y, 0)) < 32 { best = t; hover = battle.units[u].at }
        }
        if hover != nil { return }
        for i in way.cost.keys {
            let p = field.places[i].position, t = (p.z - eye.z) / ray.z
            guard p.z < cut, t > 0, t < best else { continue }
            let off = eye + ray * t - p
            if max(abs(off.x), abs(off.y)) <= Field.tile / 2 { best = t; hover = i }
        }
    }

    func marks() -> [Mark] {
        var out: [Mark] = []
        func shape(_ middle: Point, _ x: Point, _ y: Point, _ colour: SIMD4<Float>) {
            out.append(Mark(corner: SIMD4(middle - (x + y) / 2, 0), along: SIMD4(x, 0), up: SIMD4(y, 0), colour: colour))
        }
        func line(_ a: Point, _ b: Point, _ width: Float, _ colour: SIMD4<Float>) {
            let gap = b - a, side = cross(gap, Point(0, 0, 1)), far = length(side)
            shape((a + b) / 2, gap, far > 0.01 ? side / far * width : Point(width, 0, 0), colour)
        }
        for u in battle.units.indices where standing[u] && (battle.units[u].side == .squad || awake[u]) { figure(u, shape) }
        if let tracer { line(tracer.0, tracer.1, 5, tracer.2) }
        guard mine else { return out }

        let lift = Point(0, 0, 3), one = Float(battle.units[chosen].kind.mobility)
        for (i, cost) in way.cost {
            shape(field.places[i].position + lift, Point(88, 0, 0), Point(0, 88, 0), cost <= one && battle.units[chosen].actions > 1 || battle.units[chosen].actions == 1
                ? SIMD4(0.1, 0.6, 1, 0.20) : SIMD4(1, 0.75, 0.1, 0.16))
        }
        if let aimed { line(shown[chosen] + Point(0, 0, Field.eye), shown[aimed] + Point(0, 0, Field.chest), 3, SIMD4(1, 0.2, 0.1, 0.8)) }
        guard let hover, way.cost[hover] != nil else { return out }
        let route = way.route(to: hover).map { field.places[$0].position + lift * 2 }
        for (a, b) in zip(route, route.dropFirst()) { line(a, b, 10, SIMD4(1, 1, 1, 0.9)) }
        // Shields stand at the edges of the tile: short for half cover, tall for full cover.
        for (side, cover) in field.places[hover].cover.enumerated() where cover > 0 {
            let way = Field.sides[side], tall = Float(cover) * 50
            shape(field.places[hover].position + way * 42 + Point(0, 0, tall / 2 + 6), Point(-way.y, way.x, 0) * 60, Point(0, 0, tall), SIMD4(0.2, 0.85, 1, 0.75))
        }
        return out
    }

    /// A plain figure until real soldiers are loaded: a box with a health bar over it.
    private func figure(_ u: Int, _ shape: (Point, Point, Point, SIMD4<Float>) -> Void) {
        let unit = battle.units[u], wide: Float = 36, tall: Float = unit.hunkered ? 84 : 124, base = shown[u] + Point(0, 0, 2)
        let tint = unit.side == .squad ? Point(0.2, 0.55, 1) : Point(0.95, 0.2, 0.15)
        for (i, out) in Field.sides.enumerated() {
            shape(base + out * wide / 2 + Point(0, 0, tall / 2), Point(-out.y, out.x, 0) * wide, Point(0, 0, tall), SIMD4(tint * (0.5 + Float(i % 2) * 0.25), 1))
        }
        shape(base + Point(0, 0, tall), Point(wide, 0, 0), Point(0, wide, 0), SIMD4(tint, 1))
        if u == chosen, unit.side == .squad { shape(base + Point(0, 0, 3), Point(70, 0, 0), Point(0, 70, 0), SIMD4(1, 1, 1, 0.6)) }
        for k in 0..<unit.kind.health {
            let x = (Float(k) - Float(unit.kind.health - 1) / 2) * 11
            shape(base + Point(x, 0, tall + 22), Point(8, 0, 0), Point(0, 0, 8), k < unit.health ? SIMD4(tint, 1) : SIMD4(0.1, 0.1, 0.1, 0.8))
        }
    }
}
