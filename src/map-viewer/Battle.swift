// The rules of a battle. They follow what XCOM 2: War of the Chosen does, and every number comes from the player's own copy of it.
import Foundation

enum Side: String { case squad, enemy }

struct Harm: Decodable {
    let damage, spread, plusOne, critical: Int  // plusOne is the percent chance of one more point
    var least: Int { damage - spread }
}
/// Distances are in the game's metres, of which a tile has one and a half.
struct Grenade: Decodable { let harm: Harm; let range, radius, noise: Float; let breaks: Int }

struct Kind: Decodable {
    let name, template: String
    let health, aim, defence, dodge, critical, flank: Int  // the last two are percent chances of a critical hit
    let mobility, sight, detection, noise, ideal: Float     // metres
    let harm: Harm, clip: Int
    let breaks: Int         // the damage that a missed shot does to what it lands on
    let range: [Int]        // change in aim at each distance in tiles
    let figure: Int         // which soldier to draw
    let grenade: Grenade?
    let will, willSpread: Int  // the least will at the start, and the number of values it may take from there
    let mind: String?       // whose decision tree it follows
    let marks: Bool         // can mark a target for the others
    var steps: Float { mobility / Battle.metres }
}

/// Settings that hold for everyone, by the names that pack.py gives them.
struct Numbers: Decodable {
    let halfCover, fullCover, height, heightBonus, hunkerDefence, hunkerDodge: Int
    let angleNear, angleFar, angleTiles, angleBonus: Float
    let reaction, reactionDash, graze: Float
    let fullSquad, assistFrom, assistMost, missStreak, hitStreak, lostOurs, lostTheirs: Int
    let assist: Float
    let markAim, markCritical, markCooldown, markTurns: Int
    let forgetAfter, difficulty: Int
    let fall: Int                     // damage for each storey
    let bleedTurns, bleedHarder: Int  // how long someone bleeds out, and what is taken from will for the chance of it
    let willSight, willChance, willMost, willHurt: Float  // losses: share for each enemy first seen, its chance, the most of those in all, and points for a wound
    let noCover, midCover, leaderCover, goodCover, distanceScale, linger, spread, spreadLeast: Float
}

struct Rules: Decodable {
    struct Zone: Decodable { let along, width, depth: Float }  // tiles: towards the squad from the objective, and its size
    let squad: [Kind], pods: [[Kind]], zones: [Zone], start: Float
    let numbers: Numbers, minds: Minds
}

enum Alert: Int { case calm, wary, fighting }

/// Something an enemy knows, such as where it last saw a soldier.
struct Clue {
    enum Cause: String { case saw = "SeesSpottedUnit", hurt = "TookDamage", shotAt = "TakingFire", mateHurt = "DetectedAllyTakingDamage", corpse = "DetectedNewCorpse", noise = "DetectedSound" }
    enum Sort { case seen, lost, guess }  // in sight now, seen before, or only worked out
    var cause: Cause, sort: Sort, place: Int, source: Int, turn: Int
    var provokes: Bool { cause == .saw || cause == .hurt || cause == .shotAt }
}

struct Unit {
    let kind: Kind, side: Side, pod: Int
    var at: Int, health: Int, ammo: Int, grenades: Int
    var actions = 0, hunkered = false, dashed = false
    var watching = false, ambush = false  // an ambush is an overwatch set while hidden
    var hidden = false                    // the squad starts out concealed
    var alert = Alert.calm, clues: [Clue] = []
    var marked = 0, markReady = 0         // turns left of each
    var will = 0, calm = 0, shaken = 0    // now, at the start, and the part of the loss that came from meeting enemies
    var bleeding = 0                      // turns left to live, or 0
    var alive: Bool { health > 0 && bleeding == 0 }  // able to act
}

struct Odds: Equatable { var hit = 0, critical = 0, graze = 0, cover = 0; var flanked = false }
/// The explosive that the squad has come to plant.
struct Charge {
    let at: Point
    var planted = false
    /// Whether someone at this place can plant it. The game's own tile is not known, so this takes the ones beside it.
    func within(_ p: Place) -> Bool { let gap = p.position - at; return p.open && length(Point(gap.x, gap.y, 0)) < Field.tile * 0.75 && abs(gap.z) < 90 }
}

enum Outcome: Equatable {
    case miss, graze(Int), hit(Int), critical(Int)
    var damage: Int { switch self { case .miss: 0; case .graze(let n), .hit(let n), .critical(let n): n } }
}
struct Blow: Equatable { let unit, damage: Int }

/// What happened, in order, for the screen to play back.
enum Event: Equatable {
    case stray(Point)  // where the shot that comes next lands, when it misses
    case walk(Int, [Int]), shot(Int, Int, Outcome, reaction: Bool), thrown(Int, Int, [Blow]), planted(Int), broke([Int]), dropped(Int, Int), hurt(Int, Int), bleeds(Int), fell(Int), note(Int, String)
    case exposed(Int), noticed([Int]), inView([Int]), turn(Side), over(won: Bool)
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
    static let metres: Float = 1.5, metre: Float = 64, storey: Float = 256  // metres in a tile, and the map's units in a metre and a storey
    let field: Field, numbers: Numbers, minds: Minds
    private(set) var units: [Unit], turn = Side.squad, round = 1, winner: Side?
    private(set) var charge: Charge?
    private(set) var inView: [Int] = []           // enemies that the squad sees now
    private(set) var revealed: [Bool]             // for each group: whether it has met the squad
    private(set) var culprit = -1, uncovered: Set<Int> = []  // who set off the group that is running for cover, and who was hidden until then
    private(set) var unknown: Set<String> = []    // parts of the decision trees that nothing here answers
    private let grounds: [Set<Int>]               // where each group patrols
    private var met: Set<Int> = []                // groups that the squad has seen
    private var dice: Dice, events: [Event] = [], alarmed: [Int] = [], bumped: Set<Int> = []
    private var missStreak = 0, hitStreak = 0, posts: Posts, running = false

    init(field: Field, numbers: Numbers, minds: Minds, squad: [(Kind, Int)], pods: [[(Kind, Int)]], grounds: [Set<Int>] = [], charge: Charge? = nil, hidden: Bool = true, seed: UInt64) {
        (self.field, self.numbers, self.minds) = (Field(copying: field), numbers, minds)  // a battle changes its ground
        dice = Dice(state: seed)
        revealed = pods.map { _ in false }
        (self.grounds, self.charge) = (grounds, charge)
        posts = Posts(slots: minds.jobs.count)
        func unit(_ k: Kind, _ at: Int, _ side: Side, _ pod: Int) -> Unit {
            Unit(kind: k, side: side, pod: pod, at: at, health: k.health, ammo: k.clip, grenades: k.grenade == nil ? 0 : 1)
        }
        units = squad.map { unit($0.0, $0.1, .squad, -1) } + pods.enumerated().flatMap { n, pod in pod.map { unit($0.0, $0.1, .enemy, n) } }
        for u in squad.indices { 
            (units[u].actions, units[u].hidden) = (2, hidden)
            units[u].calm = units[u].kind.will + roll(max(units[u].kind.willSpread, 1))
            units[u].will = units[u].calm
        }
        look()
        settle()
    }

    /// Take everything that happened since the last call.
    func takeEvents() -> [Event] { defer { events = [] }; return events }

    func living(_ side: Side) -> [Int] { units.indices.filter { units[$0].side == side && units[$0].alive } }
    func living(pod: Int) -> [Int] { units.indices.filter { units[$0].pod == pod && units[$0].alive } }
    private func foes(of u: Int) -> [Int] { living(units[u].side == .squad ? .enemy : .squad) }
    private func taken(except u: Int) -> Set<Int> { Set(units.indices.filter { $0 != u && units[$0].alive }.map { units[$0].at }) }
    /// Tiles the unit cannot plan to use. The squad does not know about enemies out of sight, so those look free.
    private func known(to u: Int) -> Set<Int> {
        units[u].side == .enemy ? taken(except: u) : Set((living(.squad) + inView + bumped).filter { $0 != u && units[$0].alive }.map { units[$0].at })
    }
    private func ready(_ u: Int) -> Bool { winner == nil && units[u].alive && units[u].side == turn && units[u].actions > 0 }
    func roll(_ sides: Int) -> Int { Int.random(in: 0..<sides, using: &dice) }
    func apart(_ a: Int, _ b: Int) -> Float { field.distance(a, b) * Self.metres }

    // MARK: Looking ahead

    func sees(_ u: Int, _ t: Int, running: Bool = false) -> Bool {
        field.sees(units[u].at, units[t].at, within: units[u].kind.sight / Self.metres, running: running)
    }

    /// `moves` is how many actions may be spent, or all of them.
    func reach(_ u: Int, moves: Int? = nil) -> Reach {
        guard ready(u) else { return Reach() }
        let limit = units[u].kind.steps * Float(moves ?? units[u].actions), taken = known(to: u)
        var out = field.reach(from: units[u].at, limit: limit, blocked: taken)
        guard units[u].hidden else { return out }
        // A hidden soldier goes around the places where it would be noticed, if there is a way.
        let risky = Set(out.cost.keys.filter(exposes))
        if !risky.isEmpty {
            let shortest = out
            out.prefer(field.reach(from: units[u].at, limit: limit, blocked: taken.union(risky))) { !shortest.route(to: $0).contains(where: risky.contains) }
        }
        return out
    }

    func targets(_ u: Int) -> [Int] { foes(of: u).filter { !units[$0].hidden && sees(u, $0) } }

    func odds(_ u: Int, on t: Int, from place: Int? = nil, reaction: Bool = false) -> Odds {
        let a = units[u], b = units[t], at = place ?? a.at, n = numbers
        let (cover, angle, side) = field.shelter(at: b.at, from: at), far = Int(field.distance(at, b.at))
        let worth = [0, n.halfCover, n.fullCover][cover]
        var hit = a.kind.aim - b.kind.defence - worth, critical = a.kind.critical
        if !a.kind.range.isEmpty { hit += a.kind.range[min(far, a.kind.range.count - 1)] }
        if cover > 0, a.side == .squad, angle < n.angleFar, field.distance(at, b.at) <= n.angleTiles, cover == 2 || !field.extends(b.at, side: side, towards: at) {
            let close = 1 - min(max((angle - n.angleNear) / (n.angleFar - n.angleNear), 0), 1)
            hit += Int((Float(worth) * n.angleBonus * close).rounded())
        }
        func level(_ p: Int) -> Int { Int((field.places[p].position.z / Self.metre).rounded(.down)) }
        if level(at) >= level(b.at) + n.height { hit += n.heightBonus }
        if b.hunkered { hit -= n.hunkerDefence }
        if b.marked > 0 { hit += n.markAim; critical += n.markCritical }
        if cover == 0 { critical += a.kind.flank }
        hit = min(max(hit, 0), 100)
        if reaction {
            critical = 0
            if !a.ambush { hit -= Int(Float(hit) * (b.dashed ? n.reactionDash : n.reaction)) }
        }
        let dodge = a.hidden ? 0 : b.kind.dodge + (b.hunkered ? n.hunkerDodge : 0)
        return Odds(hit: hit, critical: max(critical, 0), graze: hit < 100 ? Int((Float(dodge * hit) / 100).rounded()) : 0, cover: cover, flanked: cover == 0)
    }

    /// Whether a hidden soldier would be found at a place by an enemy in view.
    func exposes(_ place: Int) -> Bool { inView.contains { notices($0, place) } }
    private func notices(_ e: Int, _ place: Int) -> Bool {
        let near = units[e].kind.detection / Self.metres
        return field.distance(units[e].at, place) <= near && field.shelter(at: place, from: units[e].at).cover == 0 && field.sees(units[e].at, place, within: near)
    }

    func canThrow(_ u: Int, to place: Int) -> Bool {
        guard ready(u), units[u].grenades > 0, field.places[place].open, let g = units[u].kind.grenade else { return false }
        return field.sees(units[u].at, place, within: g.range / Self.metres)
    }
    func caught(by g: Grenade, at place: Int) -> [Int] {
        let up = Point(0, 0, 32)
        return units.indices.filter { u in
            units[u].health > 0 && field.distance(units[u].at, place) * Self.metres <= g.radius
                && (units[u].at == place || field.clear(field.places[place].position + up, field.places[units[u].at].position + Point(0, 0, Field.chest)))
        }
    }

    // MARK: Orders. Each returns false, and changes nothing, when it is not allowed.

    @discardableResult func move(_ u: Int, to place: Int) -> Bool {
        let way = reach(u)
        guard let cost = way.cost[place], place != units[u].at else { return false }
        let dash = cost > units[u].kind.steps
        units[u].dashed = dash
        units[u].actions -= dash ? 2 : 1
        walk(u, way.route(to: place))
        settle()
        return true
    }

    @discardableResult func shoot(_ u: Int, _ t: Int) -> Bool {
        guard ready(u), units[u].ammo > 0, targets(u).contains(t) else { return false }
        units[u].actions = 0
        fire(u, t, reaction: false)
        settle()
        return true
    }

    @discardableResult func toss(_ u: Int, at place: Int) -> Bool {
        guard canThrow(u, to: place), let g = units[u].kind.grenade else { return false }
        units[u].actions = 0
        units[u].grenades -= 1
        let blows = caught(by: g, at: place).map { Blow(unit: $0, damage: harm(g.harm)) }
        events.append(.thrown(u, place, blows))
        if units[u].hidden { expose(u) }
        for blow in blows { hurt(blow.unit, blow.damage, by: u) }
        destroy(field.objects(near: field.places[place].position + Point(0, 0, 8), within: g.radius * Self.metre), g.breaks, by: u)
        hear(u, at: place, g.noise)
        look()
        settle()
        return true
    }

    @discardableResult func watch(_ u: Int) -> Bool {
        guard ready(u), units[u].ammo > 0 else { return false }
        (units[u].actions, units[u].watching, units[u].ambush) = (0, true, units[u].hidden)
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

    /// Planting needs an action left, but does not use it up. Everyone hidden is found out.
    func canPlant(_ u: Int) -> Bool { ready(u) && units[u].side == .squad && charge.map { !$0.planted && $0.within(field.places[units[u].at]) } == true }
    @discardableResult func plant(_ u: Int) -> Bool {
        guard canPlant(u) else { return false }
        charge!.planted = true
        events.append(.planted(u))
        if units[u].hidden { expose(u) }
        look()
        settle()
        finish()
        return true
    }

    func canMark(_ u: Int) -> [Int] {
        units[u].kind.marks && units[u].markReady == 0 && ready(u) ? targets(u).filter { units[$0].marked == 0 } : []
    }
    @discardableResult func mark(_ u: Int, _ t: Int) -> Bool {
        guard canMark(u).contains(t) else { return false }
        units[u].actions -= 1
        units[u].markReady = numbers.markCooldown
        units[t].marked = numbers.markTurns
        events.append(.note(u, "Marked \(units[t].kind.name)"))
        return true
    }

    /// Finish the squad's turn. The enemy then takes its whole turn.
    func endTurn() {
        guard winner == nil, turn == .squad else { return }
        begin(.enemy)
        // A group that has lost the squad calms down a little.
        for e in living(.enemy) where units[e].alert == .fighting && !units[e].clues.contains(where: { $0.sort == .seen }) { units[e].alert = .wary }
        posts.fill(self)
        for pod in revealed.indices where winner == nil {
            if revealed[pod] { for e in living(pod: pod) where winner == nil && units[e].alive { act(e) } } else { stroll(pod) }
        }
        if winner == nil { round += 1; begin(.squad) }
    }

    // MARK: How things play out

    private func begin(_ side: Side) {
        turn = side
        (missStreak, hitStreak) = (0, 0)
        for u in units.indices {
            units[u].actions = units[u].side == side && units[u].alive ? 2 : 0
            guard units[u].side == side else {
                if units[u].marked > 0 { units[u].marked -= 1 }  // a mark wears off as its maker's turns come round
                continue
            }
            (units[u].watching, units[u].ambush, units[u].hunkered, units[u].dashed) = (false, false, false, false)
            units[u].markReady = max(units[u].markReady - 1, 0)
            if units[u].bleeding > 0 {
                units[u].bleeding -= 1
                if units[u].bleeding == 0 { units[u].health = 0; events.append(.fell(u)) }
            }
        }
        events.append(.turn(side))
    }

    private func walk(_ u: Int, _ route: [Int]) {
        var done = [units[u].at]
        func show() { if done.count > 1 { events.append(.walk(u, done)) }; done = [units[u].at] }
        for next in route.dropFirst() {
            if let other = units.indices.first(where: { $0 != u && units[$0].alive && units[$0].at == next }) {  // someone unseen, or who ran there just now, so stop short
                bumped.insert(other)
                break
            }
            units[u].at = next
            done.append(next)
            let watchers = foes(of: u).filter { units[$0].watching && !units[$0].hidden && !units[u].hidden && units[$0].ammo > 0 && sees($0, u, running: true) }
            if !watchers.isEmpty { show() }
            look { show() }
            for w in watchers where units[u].alive {
                units[w].watching = false
                fire(w, u, reaction: true)
                units[w].ambush = false
            }
            if !units[u].alive || winner != nil { return }
            if units[u].at != next { done = [units[u].at]; break }  // the floor was shot away
            if units[u].side == .enemy, !alarmed.isEmpty { break }  // a patrol that meets the squad stops there
        }
        show()
    }

    private func harm(_ h: Harm) -> Int {
        h.damage + (h.spread > 0 ? h.spread - roll(2 * h.spread + 1) : 0) + (h.plusOne > 0 && dice.percent() < h.plusOne ? 1 : 0)
    }

    private func fire(_ u: Int, _ t: Int, reaction: Bool) {
        let o = odds(u, on: t, reaction: reaction), kind = units[u].kind, roll = dice.percent()
        units[u].ammo -= 1
        // One roll picks a plain hit, a critical one, a graze or a miss, in that order.
        var outcome = Outcome.miss
        let plain = o.hit - o.critical - o.graze
        if roll < plain { outcome = .hit(0) } else if roll < o.hit - o.graze { outcome = .critical(0) } else if roll < o.hit { outcome = .graze(0) }
        if !reaction {  // the game helps a struggling squad without saying so
            let lost = max(0, numbers.fullSquad - living(.squad).count)
            var helped = Float(o.hit)
            if units[u].side == .squad {
                helped *= numbers.assist
                if o.hit >= numbers.assistFrom { helped += Float(missStreak * numbers.missStreak + lost * numbers.lostOurs) }
            } else { helped += Float(hitStreak * numbers.hitStreak + lost * numbers.lostTheirs) }
            let limit = min(max(Int(helped), 0), numbers.assistMost)
            if outcome == .miss { if units[u].side == .squad, roll < limit { outcome = .hit(0) } } else if units[u].side == .enemy, roll >= limit { outcome = .miss }
        }
        if outcome == .miss { if o.hit >= numbers.assistFrom { missStreak += 1 }; hitStreak = 0 } else { missStreak = 0; hitStreak += 1 }
        switch outcome {
        case .miss: break
        case .graze: outcome = .graze(Int(Float(harm(kind.harm)) * numbers.graze))
        case .hit: outcome = .hit(harm(kind.harm))
        case .critical: outcome = .critical(harm(kind.harm) + kind.harm.critical)
        }
        let lands = outcome == .miss ? stray(u, t) : nil
        if let lands { events.append(.stray(lands.at)) }
        events.append(.shot(u, t, outcome, reaction: reaction))
        if units[u].hidden { expose(u) }
        if outcome.damage > 0 { hurt(t, outcome.damage, by: u) }
        if units[t].alive { tell(t, Clue(cause: .shotAt, sort: .guess, place: units[u].at, source: u, turn: round)) }
        if let lands { destroy([lands.object], kind.breaks, by: u) }
        hear(u, at: units[u].at, kind.noise, except: t)
        look()
    }

    private func hurt(_ t: Int, _ damage: Int, by u: Int) {
        let downed = units[t].bleeding > 0
        units[t].health = max(units[t].health - damage, 0)
        if units[t].side == .squad, damage > 0, !downed {
            if units[t].health == 0 {  // a soldier may bleed out instead of dying at once
                if dice.percent() <= units[t].will - numbers.bleedHarder { (units[t].health, units[t].bleeding) = (1, numbers.bleedTurns) }
            } else { _ = shake(t, numbers.willHurt * Float(units[t].health) / Float(units[t].kind.health)) }
        } else if downed { (units[t].health, units[t].bleeding) = (0, 0) }
        func clue(_ cause: Clue.Cause) -> Clue { Clue(cause: cause, sort: .guess, place: units[u].at, source: u, turn: round) }
        if units[t].alive { tell(t, clue(.hurt)) } else { events.append(units[t].bleeding > 0 ? .bleeds(t) : .fell(t)) }
        if units[t].side == .enemy {
            for e in living(.enemy) where e != t && units[u].side == .squad && sees(e, t) {
                tell(e, clue(units[t].alive ? .mateHurt : units[e].pod == units[t].pod ? .shotAt : .corpse))
            }
        }
        finish()
    }

    /// Lose will. The part after the point is the chance of losing one more.
    private func shake(_ u: Int, _ loss: Float) -> Int {
        let lost = min(max(Int(loss) + (Float.random(in: 0..<1, using: &dice) < loss - loss.rounded(.down) ? 1 : 0), 1), units[u].will)
        units[u].will -= lost
        return lost
    }

    /// The squad wins when no enemy is left and the charge is planted, in either order.
    private func finish() {
        guard winner == nil else { return }
        if living(.squad).isEmpty { winner = .enemy } else if living(.enemy).isEmpty, charge?.planted != false { winner = .squad } else { return }
        events.append(.over(won: winner == .squad))
    }

    // MARK: What breaks

    /// Where a missed shot lands. The game tries lines around the target and likes one that breaks something, but it spares the squad's own cover.
    private func stray(_ u: Int, _ t: Int) -> (at: Point, object: Int)? {
        let from = field.places[units[u].at].position + Point(0, 0, Field.eye), aim = field.places[units[t].at].position + Point(0, 0, Field.chest)
        let way = aim - from, far = length(way), side = cross(way, Point(0, 0, 1)) / max(length(cross(way, Point(0, 0, 1))), 1), up = cross(side, way) / far
        let spared = living(.squad).reduce(into: Set<Int>()) { $0.formUnion(field.covering(units[$1].at)) }
        let widest = 1.2 + 0.8 * min(far / (units[u].kind.sight * Self.metre), 1)
        var best: (at: Point, object: Int, likes: Bool, off: Float)?
        for _ in 0..<50 {
            let off = Float.random(in: 0.8...widest, using: &dice), turn = Float.random(in: -160...160, using: &dice) * .pi / 180
            let goal = aim + (up * cos(turn) + side * sin(turn)) * off * Self.metre, line = (goal - from) / length(goal - from) * 6000
            guard let hit = field.struck(from, from + line) else { continue }
            let gone = hit.at * 6000, hard = field.toughness(hit.object)
            guard gone >= max(2 * Field.tile, far / 2), !spared.contains(hit.object) else { continue }
            let likes = hard > 1 && hard <= units[u].kind.breaks
            if best == nil || (likes && !best!.likes) || (likes == best!.likes && off < best!.off) { best = (from + line * hit.at, hit.object, likes, off) }
        }
        return best.map { ($0.at, $0.object) }
    }

    /// One blow has to be strong enough by itself, because damage to objects does not add up.
    private func destroy(_ objects: Set<Int>, _ damage: Int, by culprit: Int) {
        let broken = objects.filter { field.toughness($0) > 0 && field.toughness($0) <= damage && field.remove($0) }.sorted()
        guard !broken.isEmpty else { return }
        events.append(.broke(broken))
        var falls: [(Int, Int)] = []
        for u in units.indices where units[u].alive && !field.places[units[u].at].open {
            guard let floor = field.below(units[u].at) else { continue }
            let storeys = Int((field.places[units[u].at].position.z - field.places[floor].position.z) / Self.storey)
            units[u].at = floor
            events.append(.dropped(u, floor))
            if storeys > 0 { falls.append((u, storeys * numbers.fall)) }
        }
        for (u, damage) in falls { events.append(.hurt(u, damage)); hurt(u, damage, by: culprit) }
    }

    // MARK: What the enemy knows

    /// Everyone in the group learns it. Trouble brings a group that the squad can see into the fight.
    private func tell(_ e: Int, _ clue: Clue) {
        guard units[e].side == .enemy, units[e].alive, units[clue.source].side == .squad else { return }
        let pod = units[e].pod
        for m in living(pod: pod) {
            if let k = units[m].clues.firstIndex(where: { $0.source == clue.source && ($0.cause == .saw || $0.cause == clue.cause) }) {
                if clue.cause == .saw || units[m].clues[k].cause == clue.cause { units[m].clues[k] = clue }
            } else { units[m].clues.append(clue) }
            units[m].alert = Alert(rawValue: max(units[m].alert.rawValue, clue.provokes ? 2 : 1))!
        }
        if clue.provokes, !revealed[pod], !alarmed.contains(pod), living(pod: pod).contains(where: { e in living(.squad).contains { sees($0, e) } }) {
            alarmed.append(pod)
            culprit = clue.source
        }
    }

    private func hear(_ u: Int, at place: Int, _ noise: Float, except t: Int? = nil) {
        guard units[u].side == .squad else { return }
        for e in living(.enemy) where e != t && apart(units[e].at, place) <= noise && !sees(e, u) {
            tell(e, Clue(cause: .noise, sort: .guess, place: place, source: u, turn: round))
        }
    }

    /// The squad is found out, all of it at once.
    private func expose(_ u: Int) {
        uncovered = Set(living(.squad).filter { units[$0].hidden })
        for s in uncovered { units[s].hidden = false }
        culprit = u
        events.append(.exposed(u))
    }

    /// Work out who sees whom after something has moved. `show` first plays the steps that led here.
    private func look(_ show: () -> Void = {}) {
        let squad = living(.squad), enemies = living(.enemy)
        var sight = enemies.map { e in squad.filter { sees(e, $0) } }
        if let found = squad.first(where: { s in units[s].hidden && enemies.contains { notices($0, units[s].at) } }) { show(); expose(found) }
        for k in sight.indices { sight[k] = sight[k].filter { !units[$0].hidden } }
        for pod in revealed.indices {
            let mine = enemies.indices.filter { units[enemies[$0]].pod == pod }
            for s in squad {
                if let k = mine.first(where: { sight[$0].contains(s) }) {
                    if !revealed[pod], !alarmed.contains(pod) { show() }
                    tell(enemies[k], Clue(cause: .saw, sort: .seen, place: units[s].at, source: s, turn: round))
                } else {
                    for k in mine { for c in units[enemies[k]].clues.indices where units[enemies[k]].clues[c].source == s && units[enemies[k]].clues[c].sort == .seen { units[enemies[k]].clues[c].sort = .lost } }
                }
            }
        }
        let now = enemies.filter { e in squad.contains { field.sees(units[$0].at, units[e].at, within: units[$0].kind.sight / Self.metres) } }
        if now != inView { show(); inView = now; bumped.subtract(now); events.append(.inView(now)) }
        for pod in Set(now.map { units[$0].pod }).subtracting(met).sorted() {  // meeting a group for the first time costs nerve
            met.insert(pod)
            for s in squad { for _ in living(pod: pod) where Float(dice.percent()) < numbers.willChance * 100 {
                let most = Int(Float(units[s].calm) * numbers.willMost)
                if units[s].shaken < most { units[s].shaken += shake(s, Float(units[s].calm) * numbers.willSight) }
            } }
        }
    }

    /// Groups that have just met the squad each run for cover, once.
    private func settle() {
        guard !running else { return }
        running = true
        defer { running = false; uncovered = [] }
        while winner == nil, let pod = alarmed.first {
            alarmed.removeFirst()
            revealed[pod] = true
            events.append(.noticed(living(pod: pod)))
            for e in living(pod: pod) where units[e].alive && winner == nil {
                let active = turn
                turn = .enemy  // running for cover happens out of turn
                units[e].actions = 1
                var mind = Mind(self, e, mover: active)
                let choice = mind.decide(from: "GenericScamperRoot")
                unknown.formUnion(mind.unknown)
                _ = perform(e, choice)
                turn = active
                units[e].actions = 0
            }
        }
    }

    func forget(_ e: Int, _ k: Int) { units[e].clues.remove(at: k) }
    func forgetOld(_ e: Int) { units[e].clues.removeAll { round - $0.turn > numbers.forgetAfter } }
    func job(_ e: Int) -> String? { posts.job(of: e, minds.jobs) }

    /// One enemy's turn: it decides again after each thing it does.
    private func act(_ e: Int) {
        var mind = Mind(self, e)
        for _ in 0..<4 where ready(e) {
            let choice = mind.decide()
            unknown.formUnion(mind.unknown)
            if !perform(e, choice) { return }
            settle()
        }
    }

    private func perform(_ e: Int, _ choice: Choice) -> Bool {
        switch choice {
        case .move(let place):
            let way = field.reach(from: units[e].at, limit: units[e].kind.steps * Float(units[e].actions), blocked: taken(except: e))
            guard let cost = way.cost[place], place != units[e].at else { return false }
            units[e].dashed = cost > units[e].kind.steps
            units[e].actions -= units[e].dashed ? 2 : 1
            walk(e, way.route(to: place))
            return true
        case .shoot(let t): return shoot(e, t)
        case .watch: return watch(e)
        case .reload: return reload(e)
        case .mark(let t): return mark(e, t)
        case .patrol, .skip: return false
        }
    }

    /// A group that has not met the squad walks together, its leader first.
    private func stroll(_ pod: Int) {
        guard let leader = living(pod: pod).first else { return }
        var mind = Mind(self, leader)
        let choice = mind.decide(), way = reach(leader, moves: 1)
        unknown.formUnion(mind.unknown)
        var goal = -1
        switch choice {
        case .move(let place): goal = place
        case .patrol:
            let ground = pod < grounds.count ? grounds[pod] : []
            let open = way.cost.keys.filter { ground.contains($0) && way.cost[$0]! >= 3 }.sorted()
            if !open.isEmpty { goal = open[roll(open.count)] }
        default: break
        }
        guard goal >= 0, goal != units[leader].at else { return }
        for e in living(pod: pod) where alarmed.isEmpty && units[e].alive && winner == nil {
            let way = reach(e, moves: 1)
            let near = e == leader ? goal : way.cost.keys.min { (field.distance($0, goal), $0) < (field.distance($1, goal), $1) } ?? units[e].at
            walk(e, way.route(to: near))
            units[e].actions = 0
        }
        settle()
    }
}

extension Battle {
    /// The statue, where the charge goes at its foot, and the side the squad comes from.
    static let objective = Point(768, 0, 16), monument = Point(672, 96, 80), approach = Point(-384, -2688, 0)

    /// Gatecrasher as the game lays it out: the squad on one side, and each group somewhere in its own strip of ground around the statue.
    convenience init(field: Field, rules: Rules, seed: UInt64) {
        var dice = Dice(state: seed ^ 0x5EED)
        let gap = Self.approach - Self.objective, way = Point(gap.x, gap.y, 0) / length(Point(gap.x, gap.y, 0)), side = Point(-way.y, way.x, 0)
        func far(_ i: Int, _ p: Point) -> Float { let q = field.places[i].position - p; return length(Point(q.x, q.y, q.z * 3)) }
        let start = Self.objective + way * rules.start * Field.tile
        // The start must be part of the main ground, not a shut-off corner.
        let near = field.places.indices.sorted { far($0, start) < far($1, start) }.prefix(60)
        let first = near.first { field.reach(from: $0, limit: 15).cost.count > 120 } ?? near.first!
        let ground = field.reach(from: first, limit: .infinity).cost.keys.sorted()
        func spots(_ middle: Int, _ count: Int) -> [Int] {
            field.reach(from: middle, limit: 5).cost.sorted { ($0.value, $0.key) < ($1.value, $1.key) }.map(\.key)
                .filter { i in let p = field.places[i].position; return (Int(p.x / Field.tile) + Int(p.y / Field.tile)) % 2 == 0 }.prefix(count).map { $0 }
        }
        let grounds = rules.zones.map { zone in
            ground.filter { i in
                let p = (field.places[i].position - Self.objective) / Field.tile
                return abs(dot(p, way) - zone.along) <= zone.depth / 2 && abs(dot(p, side)) <= zone.width / 2
            }
        }
        let pods = zip(rules.pods, grounds).map { pod, ground in
            Array(zip(pod, spots(ground.filter { field.reach(from: $0, limit: 4).cost.count > 20 }.randomElement(using: &dice) ?? first, pod.count)))
        }
        self.init(field: field, numbers: rules.numbers, minds: rules.minds, squad: Array(zip(rules.squad, spots(first, rules.squad.count))), pods: pods,
                  grounds: grounds.map(Set.init), charge: Charge(at: Self.monument), seed: seed)
    }
}
