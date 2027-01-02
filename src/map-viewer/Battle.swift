// Turn rules for a small battle. They follow the published XCOM 2 rules in simplified form and are not the game's code.
import Foundation

enum Side: String { case squad, enemy }

struct Kind: Decodable {
    let name: String
    let health, aim, defence, mobility: Int
    let damage: [Int]       // lowest and highest
    let critical, clip: Int
    let flank: Int          // percent chance of a critical hit on a target without cover
    let figure: Int         // which soldier to draw
    let range: [Int]        // change in aim at each distance in tiles
}

struct Unit {
    let kind: Kind, side: Side
    var at: Int, health: Int, ammo: Int
    var actions = 0, watching = false, hunkered = false
    var awake = true  // enemies wait until they notice the squad
    var alive: Bool { health > 0 }
}

struct Odds: Equatable { var hit = 0, critical = 0, cover = 0; var flanked = false }
enum Outcome: Equatable { case miss, hit(Int), critical(Int) }

/// What happened, in order, for the screen to play back.
enum Event: Equatable {
    case walk(Int, [Int]), shot(Int, Int, Outcome, reaction: Bool), fell(Int), note(Int, String)
    case noticed([Int]), turn(Side), over(won: Bool)
}

/// A repeatable stream of random numbers, so a battle can be replayed from its seed.
struct Dice: RandomNumberGenerator {
    var state: UInt64
    mutating func next() -> UInt64 {
        state &+= 0x9E37_79B9_7F4A_7C15
        var z = state
        z = (z ^ (z >> 30)) &* 0xBF58_476D_1CE4_E5B9
        z = (z ^ (z >> 27)) &* 0x94D0_49BB_1331_11EB
        return z ^ (z >> 31)
    }
    mutating func percent() -> Int { Int.random(in: 0..<100, using: &self) }
}

final class Battle {
    static let sight: Float = 18
    let field: Field
    private(set) var units: [Unit], turn = Side.squad, winner: Side?
    private var dice: Dice, events: [Event] = []

    init(field: Field, squad: [(Kind, Int)], enemies: [(Kind, Int)], seed: UInt64) {
        self.field = field
        dice = Dice(state: seed)
        units = squad.map { Unit(kind: $0.0, side: .squad, at: $0.1, health: $0.0.health, ammo: $0.0.clip, actions: 2) }
            + enemies.map { Unit(kind: $0.0, side: .enemy, at: $0.1, health: $0.0.health, ammo: $0.0.clip, awake: false) }
    }

    /// Take everything that happened since the last call.
    func takeEvents() -> [Event] { defer { events = [] }; return events }

    func living(_ side: Side) -> [Int] { units.indices.filter { units[$0].side == side && units[$0].alive } }
    private func foes(of u: Int) -> [Int] { living(units[u].side == .squad ? .enemy : .squad) }
    private func taken(except u: Int) -> Set<Int> { Set(units.indices.filter { $0 != u && units[$0].alive }.map { units[$0].at }) }
    /// Tiles the unit cannot plan to use. The squad does not know about enemies it has not met, so those look free.
    private func known(to u: Int) -> Set<Int> {
        units[u].side == .enemy ? taken(except: u) : Set(units.indices.filter { $0 != u && units[$0].alive && units[$0].awake }.map { units[$0].at })
    }
    private func ready(_ u: Int) -> Bool { winner == nil && units[u].alive && units[u].side == turn && units[u].actions > 0 }

    // MARK: Looking ahead

    func reach(_ u: Int) -> Reach {
        guard ready(u) else { return Reach() }
        return field.reach(from: units[u].at, limit: Float(units[u].kind.mobility * units[u].actions), blocked: known(to: u))
    }

    func targets(_ u: Int) -> [Int] { foes(of: u).filter { field.sees(units[u].at, units[$0].at, within: Self.sight) } }

    func odds(_ u: Int, on t: Int, from place: Int? = nil, reaction: Bool = false) -> Odds {
        let a = units[u], b = units[t], at = place ?? a.at
        let cover = field.cover(at: b.at, from: at), far = Int(field.distance(at, b.at))
        var hit = a.kind.aim - b.kind.defence - [0, 20, 40][cover]
        if !a.kind.range.isEmpty { hit += a.kind.range[min(far, a.kind.range.count - 1)] }
        if field.places[at].position.z - field.places[b.at].position.z > 150 { hit += 20 }
        if b.hunkered, cover > 0 { hit -= 30 }
        if reaction { hit = hit * 7 / 10 }
        return Odds(hit: min(max(hit, 0), 100), critical: reaction || b.hunkered || cover > 0 ? 0 : a.kind.flank, cover: cover, flanked: cover == 0)
    }

    // MARK: Orders. Each returns false, and changes nothing, when it is not allowed.

    @discardableResult func move(_ u: Int, to place: Int) -> Bool {
        let way = reach(u)
        guard let cost = way.cost[place], place != units[u].at else { return false }
        units[u].actions -= cost > Float(units[u].kind.mobility) ? 2 : 1
        walk(u, way.route(to: place))
        return true
    }

    @discardableResult func shoot(_ u: Int, _ t: Int) -> Bool {
        guard ready(u), units[u].ammo > 0, targets(u).contains(t) else { return false }
        units[u].actions = 0
        fire(u, t, reaction: false)
        return true
    }

    @discardableResult func watch(_ u: Int) -> Bool {
        guard ready(u), units[u].ammo > 0 else { return false }
        units[u].actions = 0; units[u].watching = true
        events.append(.note(u, "Overwatch"))
        return true
    }

    @discardableResult func hunker(_ u: Int) -> Bool {
        guard ready(u), field.places[units[u].at].cover.contains(where: { $0 > 0 }) else { return false }
        units[u].actions = 0; units[u].hunkered = true
        events.append(.note(u, "Hunkered down"))
        return true
    }

    @discardableResult func reload(_ u: Int) -> Bool {
        guard ready(u), units[u].ammo < units[u].kind.clip else { return false }
        units[u].actions -= 1; units[u].ammo = units[u].kind.clip
        events.append(.note(u, "Reloaded"))
        return true
    }

    /// Finish the squad's turn. The enemy then takes its whole turn.
    func endTurn() {
        guard winner == nil, turn == .squad else { return }
        begin(.enemy)
        for u in living(.enemy) where winner == nil && units[u].awake { think(u) }
        if winner == nil { begin(.squad) }
    }

    // MARK: How things play out

    private func begin(_ side: Side) {
        turn = side
        for u in units.indices {
            units[u].actions = units[u].side == side && units[u].alive ? 2 : 0
            if units[u].side == side { units[u].watching = false; units[u].hunkered = false }
        }
        events.append(.turn(side))
    }

    private func walk(_ u: Int, _ route: [Int]) {
        var done = [units[u].at]
        for next in route.dropFirst() {
            if taken(except: u).contains(next) {  // someone unseen, or who ran there just now, so stop short
                if done.count > 1 { events.append(.walk(u, done)) }
                if units[u].side == .squad { notice(always: units.contains { $0.at == next && !$0.awake }) }
                return
            }
            units[u].at = next
            done.append(next)
            let watchers = foes(of: u).filter { units[$0].watching && field.sees(units[$0].at, next, within: Self.sight) }
            let seen = units[u].side == .squad && wouldNotice()
            if watchers.isEmpty && !seen { continue }
            events.append(.walk(u, done))
            done = [next]
            for w in watchers where units[u].alive {
                units[w].watching = false
                fire(w, u, reaction: true)
            }
            if !units[u].alive { return }
            notice()
        }
        if done.count > 1 { events.append(.walk(u, done)) }
    }

    private func fire(_ u: Int, _ t: Int, reaction: Bool) {
        let odds = odds(u, on: t, reaction: reaction), kind = units[u].kind
        units[u].ammo -= 1
        var outcome = Outcome.miss
        if dice.percent() < odds.hit {
            let damage = Int.random(in: kind.damage[0]...kind.damage[1], using: &dice)
            outcome = dice.percent() < odds.critical ? .critical(damage + kind.critical) : .hit(damage)
        }
        events.append(.shot(u, t, outcome, reaction: reaction))
        switch outcome {
        case .miss: break
        case .hit(let n), .critical(let n): units[t].health = max(units[t].health - n, 0)
        }
        if !units[t].alive {
            events.append(.fell(t))
            if foes(of: u).isEmpty { winner = units[u].side; events.append(.over(won: winner == .squad)) }
        }
        if units[t].side == .enemy { notice(always: true) }
    }

    private func wouldNotice() -> Bool {
        living(.enemy).contains { e in !units[e].awake && !targets(e).isEmpty }
    }

    /// Wake the enemy group once any of them sees the squad. Each then runs to cover.
    private func notice(always: Bool = false) {
        let asleep = living(.enemy).filter { !units[$0].awake }
        guard winner == nil, !asleep.isEmpty, always || wouldNotice() else { return }
        for e in asleep { units[e].awake = true }
        events.append(.noticed(asleep))
        for e in asleep where units[e].alive {
            let way = field.reach(from: units[e].at, limit: Float(units[e].kind.mobility), blocked: taken(except: e))
            if let best = bestPlace(e, way), best != units[e].at { walk(e, way.route(to: best)) }
        }
    }

    /// The place that gives the best mix of safety and a good shot.
    private func bestPlace(_ e: Int, _ way: Reach) -> Int? {
        let squad = foes(of: e)
        guard !squad.isEmpty else { return nil }
        func safety(_ p: Int) -> Float {
            squad.map { Float([-35, 15, 35][field.cover(at: p, from: units[$0].at)]) }.reduce(0, +) / Float(squad.count)
        }
        func far(_ p: Int) -> Float { squad.map { field.distance(p, units[$0].at) }.min()! }
        // Sight is the slow part, so only test the safest places.
        let rough = way.cost.keys.map { ($0, safety($0) - abs(far($0) - 9) * 2.5) }.sorted { ($0.1, $0.0) > ($1.1, $1.0) }.prefix(40)
        return rough.map { p, score -> (Int, Float) in
            let shots = squad.filter { field.sees(p, units[$0].at, within: Self.sight) }.map { odds(e, on: $0, from: p).hit }
            return (p, score + Float(shots.max() ?? -30) * 0.7)
        }.max { ($0.1, $0.0) < ($1.1, $1.0) }?.0
    }

    private func think(_ e: Int) {
        if units[e].ammo == 0 { reload(e) }
        // Keep one action back for a shot, unless nobody is near enough.
        let near = field.reach(from: units[e].at, limit: Float(units[e].kind.mobility), blocked: taken(except: e))
        if let best = bestPlace(e, near), best != units[e].at, units[e].actions > 1 || targets(e).isEmpty { move(e, to: best) }
        guard ready(e) else { return }
        let choices = targets(e).map { ($0, odds(e, on: $0).hit) }
        if let best = choices.max(by: { ($0.1, -$0.0) < ($1.1, -$1.0) }), best.1 >= 20 { shoot(e, best.0) } else { watch(e) }
    }
}
