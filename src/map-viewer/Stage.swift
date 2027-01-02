// Puts a battle on screen: plays its events back, draws its units and overlays, and turns clicks and keys into orders.
import Foundation

struct Mark { var corner, along, up, colour: SIMD4<Float> }

final class Stage {
    private(set) var battle: Battle
    private let looks: [Look]
    private var field: Field { battle.field }
    private(set) var broken: Set<Int> = []  // objects that the screen no longer shows
    private var stray: Point?
    private(set) var chosen = 0, aimed: Int?, hover: Int?
    private(set) var shown: [Point], standing: [Bool], seen: [Bool], health: [Int]  // as the screen has them, which lags behind the rules
    private var motions: [Motion]
    private var waiting: [Event] = [], walk: [Point] = [], clock: Float = 0, pending: Event?
    private(set) var tracer: (from: Point, to: Point, colour: SIMD4<Float>)?, shooter = 0
    private(set) var blast: (at: Point, size: Float)?
    private var way = Reach(), risky: Set<Int> = []
    private(set) var message = ""
    private var lobs: [Int] = []  // where the chosen soldier can throw, while the player picks a place
    private var focus: Point?  // where the camera should look, when it changes

    /// The rules and the soldiers' looks, which the pack keeps together.
    struct Script: Decodable {
        let rules: Rules, looks: [Look]
        private enum Keys: CodingKey { case looks }
        init(from decoder: Decoder) throws {
            rules = try Rules(from: decoder)
            looks = try decoder.container(keyedBy: Keys.self).decode([Look].self, forKey: .looks)
        }
    }

    init(field: Field, script: Script, seed: UInt64) {
        looks = script.looks
        battle = Battle(field: field, rules: script.rules, seed: seed)
        _ = battle.takeEvents()
        let ground = battle.field
        shown = battle.units.map { ground.places[$0.at].position }
        standing = battle.units.map(\.alive)
        seen = battle.units.indices.map { [battle] in battle.units[$0].side == .squad || battle.inView.contains($0) }
        health = battle.units.map(\.health)
        // Both sides start out facing each other. Each breathes at its own moment.
        let way = Battle.objective - Battle.approach, ahead = atan2(way.y, way.x)
        motions = battle.units.enumerated().map { i, u in Motion(heading: u.side == .squad ? ahead : ahead + .pi, time: Float(i) * 0.37) }
        choose(0)
    }

    func takeFocus() -> Point? { defer { focus = nil }; return focus }
    var busy: Bool { !waiting.isEmpty || !walk.isEmpty || clock > 0 || pending != nil }
    private var mine: Bool { !busy && battle.winner == nil && battle.turn == .squad }

    // MARK: Orders from the player

    private func choose(_ u: Int) {
        (chosen, aimed) = (u, nil)
        plan()
        focus = shown[u]
    }

    /// Work out what the chosen soldier can do from here.
    private func plan() {
        way = battle.reach(chosen)
        risky = battle.units[chosen].hidden ? Set(way.cost.keys.filter(battle.exposes)) : []
        lobs = []
    }

    private func nextSoldier() {
        let squad = battle.living(.squad), after = squad.filter { $0 > chosen } + squad.filter { $0 <= chosen }
        if let next = after.first(where: { battle.units[$0].actions > 0 }) ?? after.first { choose(next) }
    }

    func click() {
        guard mine else { return }
        guard let hover else { message = aimed == nil ? "Nothing to do there." : "That click missed the enemy. Press 1 to fire."; return }
        if !lobs.isEmpty {
            if battle.toss(chosen, at: hover) { ordered() } else { message = "Too far to throw." }
            return
        }
        if let u = battle.units.indices.first(where: { standing[$0] && seen[$0] && battle.units[$0].at == hover }) {
            if battle.units[u].side == .squad { choose(u) } else if aimed == u { fire() } else { aim(u) }
        } else if aimed != nil {  // a click that just misses the enemy must not send the soldier walking
            aimed = nil
            message = "No longer aiming. Click again to move there."
        } else if battle.move(chosen, to: hover) { ordered() } else { message = "\(battle.units[chosen].kind.name) cannot move there." }
    }

    private func aim(_ t: Int) {
        if battle.targets(chosen).contains(t) { take(t) } else { message = "\(battle.units[chosen].kind.name) has no line of sight to that enemy. Move closer, or press Tab for another soldier." }
    }

    /// Fire at the enemy in aim. With none, aim at the one that is easiest to hit, or say why that cannot be.
    private func fire() {
        let u = battle.units[chosen], seen = battle.targets(chosen)
        lobs = []
        if u.actions == 0 { message = "\(u.kind.name) has no actions left. Press Tab for another soldier, or Return to end your turn." }
        else if u.ammo == 0 { message = "Out of ammunition. Press 3 to reload." }
        else if let aimed {
            if battle.shoot(chosen, aimed) { ordered() } else { self.aimed = nil; message = "\(u.kind.name) can no longer see that enemy. Press 1 to pick another." }
        }
        else if let best = seen.max(by: { battle.odds(chosen, on: $0).hit < battle.odds(chosen, on: $1).hit }) { take(best) }
        else { message = battle.inView.isEmpty ? "No enemy in sight yet. Move towards the statue to find them." : "\(u.kind.name) cannot see an enemy from here. Move, or press Tab for another soldier." }
    }

    private func take(_ t: Int) { aimed = t; message = ""; motions[chosen].face(shown[t] - shown[chosen]) }

    /// Returns false for keys the battle does not use.
    func press(_ key: String) -> Bool {
        guard ["\t", "1", "2", "3", "4", "5", "6", "\r", "f"].contains(key) else { return false }
        guard mine else { return true }
        switch key {
        case "\t": nextSoldier()
        case "f":
            let seen = battle.targets(chosen)
            if let next = seen.first(where: { $0 > aimed ?? -1 }) ?? seen.first { take(next) } else { message = "No enemy in sight." }
        case "5":
            if !lobs.isEmpty { lobs = []; message = ""; break }
            lobs = field.places.indices.filter { battle.canThrow(chosen, to: $0) }
            aimed = nil
            message = lobs.isEmpty ? "No grenade left." : "Click where the grenade should land, or press 5 to keep it."
        case "1": fire()
        case "2": if battle.watch(chosen) { ordered() } else { message = "Overwatch needs an action and ammunition." }
        case "3": if battle.reload(chosen) { ordered() } else { message = battle.units[chosen].actions == 0 ? "Reloading needs an action." : "The magazine is full." }
        case "4": if battle.hunker(chosen) { ordered() } else { message = "Hunkering down needs cover." }
        case "6": if battle.plant(chosen) { ordered() } else { message = battle.charge?.planted == true ? "The charge is already planted." : "Stand at the foot of the statue to plant the charge." }
        default: battle.endTurn(); ordered()
        }
        return true
    }

    private func ordered() { aimed = nil; message = ""; way = Reach(); risky = []; lobs = []; waiting += battle.takeEvents() }

    // MARK: Playing events back

    func advance(_ dt: Float) {
        for u in motions.indices { motions[u].advance(dt, look(u)) }
        guard busy else { return }
        play(dt)
        guard !busy, battle.winner == nil else { return }
        // Everything has been shown, so hand control back to the player.
        if !battle.units[chosen].alive || battle.units[chosen].actions == 0 { nextSoldier() } else { plan() }
    }

    private func look(_ u: Int) -> Look { looks[battle.units[u].kind.figure] }

    private func play(_ dt: Float) {
        clock = max(clock - dt, 0)
        if clock == 0 {
            (tracer, blast) = (nil, nil)
            if let shot = pending { pending = nil; land(shot); return }
        }
        if !walk.isEmpty, case .walk(let u, _)? = waiting.first {
            var left = dt * look(u).speed  // the run clip's own, so that feet stay where they land
            while left > 0, let next = walk.first {
                let gap = next - shown[u], far = length(gap)
                motions[u].face(gap)
                if far > left { shown[u] += gap / far * left; return }
                shown[u] = next; left -= far
                walk.removeFirst()
            }
            if walk.isEmpty { waiting.removeFirst(); motions[u].play(.idle) }
            return
        }
        if clock == 0, let event = waiting.first { start(event) }
    }

    private func start(_ event: Event) {
        func name(_ u: Int) -> String { battle.units[u].kind.name }
        /// What the player cannot see takes no time and is not told.
        func unseen(_ u: Int) -> Bool { !seen[u] }
        switch event {
        case .walk(let u, let route) where unseen(u):
            shown[u] = field.places[route.last!].position
        case .walk(let u, let route):
            walk = route.map { field.places[$0].position }
            motions[u].play(.run)
            if battle.units[u].side == .enemy { focus = walk.last }
            return
        case .shot(let u, let t, _, _):  // the weapon goes off a little way into the clip
            motions[u].face(shown[t] - shown[u])
            motions[u].play(.fire)
            (pending, clock) = (event, look(u).shots.first ?? 0)
        case .bleeds(let u): (standing[u], health[u]) = (false, 1); motions[u].play(.fall); message += " \(name(u)) is bleeding out."; clock = 1
        case .fell(let u) where !standing[u]: health[u] = 0; message = "\(name(u)) has died."; clock = 1  // someone who was bleeding out
        case .fell(let u): standing[u] = false; motions[u].play(.fall); message += " \(name(u)) is down."; clock = 1
        case .note(let u, _) where unseen(u): break
        case .note(let u, let text): message = "\(name(u)): \(text)."; clock = 0.5
        case .thrown(let u, let place, _):
            let end = field.places[place].position
            motions[u].face(end - shown[u])
            shooter = u
            tracer = (shown[u] + Point(0, 0, Field.eye), end + Point(0, 0, 8), SIMD4(1, 0.75, 0.2, 0.9))
            (pending, clock) = (event, 0.6)
        case .planted(let u): message = "\(name(u)) planted the charge on the statue."; clock = 1
        case .stray(let p): stray = p
        case .broke(let objects): broken.formUnion(objects)
        case .dropped(let u, let place): shown[u] = field.places[place].position
        case .hurt(let u, let n): health[u] = max(health[u] - n, 0); message += " \(name(u)) fell for \(n)."; clock = 0.7
        case .inView(let now): for u in seen.indices where battle.units[u].side == .enemy && standing[u] { seen[u] = now.contains(u) }
        case .exposed(let u): focus = shown[u]; message = "\(name(u)) has been found out. The squad is no longer hidden."; clock = 1
        case .noticed(let group):
            if let first = group.first(where: { seen[$0] }) { focus = shown[first] }
            message = "The enemy has seen you and runs for cover."; clock = 1
        case .turn(let side): message = side == .squad ? "Your turn." : "Enemy turn."; clock = 0.5
        case .over(let won): message = won ? "The statue is rigged and the enemy is gone. You won. Press R for another battle." : "Your squad is lost. Press R to try again."
        }
        waiting.removeFirst()
    }

    /// The moment a shot leaves the barrel.
    private func land(_ event: Event) {
        if case .thrown(let u, let place, let blows) = event {
            for blow in blows { health[blow.unit] = max(health[blow.unit] - blow.damage, 0) }
            let hits = blows.map { "\(battle.units[$0.unit].kind.name) for \($0.damage)" }
            message = hits.isEmpty ? "The grenade hit nobody." : "The grenade hit \(hits.joined(separator: ", "))."
            blast = (field.places[place].position, (battle.units[u].kind.grenade?.radius ?? 0) * Battle.metre * 2)
            clock = 0.7
            return
        }
        guard case .shot(let u, let t, let outcome, let reaction) = event else { return }
        let way = shown[t] - shown[u], chest = Point(0, 0, Field.chest), lead = reaction ? "Overwatch: " : ""
        let muzzle = look(u).muzzle, from = battle.units[u].kind.name, to = battle.units[t].kind.name
        var end = shown[t] + chest
        switch outcome {
        case .miss: end = stray ?? end + way * 0.4 + Point(0, 0, 40); stray = nil; message = "\(lead)\(from) missed \(to)."
        case .graze(let n): health[t] = max(health[t] - n, 0); message = "\(lead)\(from) grazed \(to) for \(n)."
        case .hit(let n): health[t] = max(health[t] - n, 0); message = "\(lead)\(from) hit \(to) for \(n)."
        case .critical(let n): health[t] = max(health[t] - n, 0); message = "\(lead)Critical! \(from) hit \(to) for \(n)."
        }
        shooter = u
        tracer = (shown[u] + Figure.turned(Point(muzzle[0], muzzle[1], muzzle[2]), motions[u].heading), end, outcome == .miss ? SIMD4(1, 1, 1, 0.8) : SIMD4(1, 0.35, 0.1, 1))
        clock = 0.9
    }

    // MARK: Drawing

    /// The line of text at the bottom of the window.
    func status() -> String {
        guard battle.winner == nil, battle.units.indices.contains(chosen) else { return message }
        let u = battle.units[chosen]
        var text = "\(u.kind.name)   Health \(u.health)/\(u.kind.health)   Ammo \(u.ammo)/\(u.kind.clip)   Actions \(u.actions)   Will \(u.will)/\(u.calm)"
        if u.grenades > 0 { text += "   Grenade" }
        if u.hidden { text += "   Hidden" }
        if u.marked > 0 { text += "   Marked" }
        for b in battle.units where b.bleeding > 0 { text += "   \(b.kind.name) dies in \(b.bleeding) turn\(b.bleeding == 1 ? "" : "s")" }
        if let c = battle.charge {
            text += c.planted ? "\nCharge planted. Kill every enemy." : battle.canPlant(chosen) ? "\nPress 6 to plant the charge." : "\nPlant the charge on the statue, and kill every enemy."
        }
        if let aimed {
            let o = battle.odds(chosen, on: aimed), t = battle.units[aimed]
            text += "\n\(t.kind.name): \(o.hit)% to hit, \(min(o.critical, o.hit))% critical\(o.graze > 0 ? ", \(o.graze)% graze" : ""), \(["no", "half", "full"][o.cover]) cover, health \(t.health)/\(t.kind.health). Press 1 or click again to fire."
        }
        if !message.isEmpty { text += "\n" + message }
        return text
    }

    /// Find what a ray from the eye points at: a unit first, or else a place.
    func point(from eye: Point, along ray: Point, below cut: Float) {
        hover = nil
        guard !busy else { return }
        var best = Float.infinity
        for u in battle.units.indices where standing[u] && seen[u] {
            let middle = shown[u] + Point(0, 0, 64), t = dot(middle - eye, ray), off = eye + ray * t - middle
            if t > 0, t < best, abs(off.z) < 75, length(Point(off.x, off.y, 0)) < (u == aimed ? 48 : 36) { best = t; hover = battle.units[u].at }
        }
        if hover != nil { return }
        for i in lobs.isEmpty ? Array(way.cost.keys) : lobs {
            let p = field.places[i].position, t = (p.z - eye.z) / ray.z
            guard p.z < cut, t > 0, t < best else { continue }
            let off = eye + ray * t - p
            if max(abs(off.x), abs(off.y)) <= Field.tile / 2 { best = t; hover = i }
        }
    }

    /// `plan` adds what helps the player decide: the move tiles, the route and the line of fire.
    func marks(plan: Bool = true) -> [Mark] {
        var out: [Mark] = []
        func shape(_ middle: Point, _ x: Point, _ y: Point, _ colour: SIMD4<Float>) {
            out.append(Mark(corner: SIMD4(middle - (x + y) / 2, 0), along: SIMD4(x, 0), up: SIMD4(y, 0), colour: colour))
        }
        func line(_ a: Point, _ b: Point, _ width: Float, _ colour: SIMD4<Float>) {
            let gap = b - a, side = cross(gap, Point(0, 0, 1)), far = length(side)
            shape((a + b) / 2, gap, far > 0.01 ? side / far * width : Point(width, 0, 0), colour)
        }
        for u in battle.units.indices where standing[u] && seen[u] { badge(u, shape) }
        if let tracer { line(tracer.from, tracer.to, 4, tracer.colour) }
        if let blast { shape(blast.at + Point(0, 0, 6), Point(blast.size, 0, 0), Point(0, blast.size, 0), SIMD4(1, 0.45, 0.1, 0.6)) }
        if let c = battle.charge {  // blue until the real charge is there
            shape(c.at, Point(0, 22, 0), Point(0, 0, 30), c.planted ? SIMD4(1, 0.25, 0.1, 1) : SIMD4(0.2, 0.6, 1, 0.8))
            shape(c.at, Point(22, 0, 0), Point(0, 0, 30), c.planted ? SIMD4(1, 0.25, 0.1, 1) : SIMD4(0.2, 0.6, 1, 0.8))
        }
        guard mine, plan else { return out }

        let lift = Point(0, 0, 3), one = battle.units[chosen].kind.steps
        if !lobs.isEmpty {
            for i in lobs { shape(field.places[i].position + lift, Point(88, 0, 0), Point(0, 88, 0), SIMD4(1, 0.55, 0.1, 0.15)) }
            if let hover, let g = battle.units[chosen].kind.grenade {
                for i in field.places.indices where field.distance(i, hover) * Battle.metres <= g.radius { shape(field.places[i].position + lift * 2, Point(88, 0, 0), Point(0, 88, 0), SIMD4(1, 0.25, 0.05, 0.45)) }
            }
            return out
        }
        for (i, cost) in way.cost {
            let colour = risky.contains(i) ? SIMD4<Float>(1, 0.1, 0.1, 0.3) : cost <= one ? SIMD4(0.1, 0.6, 1, 0.20) : SIMD4(1, 0.75, 0.1, 0.16)
            shape(field.places[i].position + lift, Point(88, 0, 0), Point(0, 88, 0), colour)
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

    /// The soldiers that the player knows about, the fallen ones too.
    func figures() -> [Figure] {
        battle.units.indices.filter { seen[$0] }.map { Figure(look: battle.units[$0].kind.figure, at: shown[$0], motion: motions[$0]) }
    }

    func motion(_ u: Int) -> Motion { motions[u] }

    /// The square under the chosen soldier, and the health bar over every head.
    private func badge(_ u: Int, _ shape: (Point, Point, Point, SIMD4<Float>) -> Void) {
        let unit = battle.units[u], tint = unit.side == .squad ? Point(0.2, 0.55, 1) : Point(0.95, 0.2, 0.15)
        if u == chosen, unit.side == .squad { shape(shown[u] + Point(0, 0, 2), Point(70, 0, 0), Point(0, 70, 0), SIMD4(1, 1, 1, 0.35)) }
        for k in 0..<unit.kind.health {
            let x = (Float(k) - Float(unit.kind.health - 1) / 2) * 11
            shape(shown[u] + Point(x, 0, 136), Point(8, 0, 0), Point(0, 0, 8), k < health[u] ? SIMD4(tint, 1) : SIMD4(0.1, 0.1, 0.1, 0.8))
        }
    }
}
