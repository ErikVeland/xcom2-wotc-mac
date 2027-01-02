// Checks the battle rules on a small made-up field. Run with: sh build.sh test
import Foundation

private var failures = 0
private func check(_ ok: Bool, _ text: String, line: Int = #line) {
    if !ok { failures += 1; print("FAILED at line \(line): \(text)") }
}

/// A flat square with free-standing walls. Each wall sits between a tile and the next one in x.
/// `gap` is a tile that can be left towards x in spite of a wall, and `extra` adds triangles that only block sight.
private func arena(_ size: Int, walls: [(x: Int, y: Int, height: Float)] = [], gap: Int? = nil, extra: [Point] = []) -> Field {
    let t = Field.tile
    var places: [Place] = [], triangles: [Point] = []
    for x in 0..<size { for y in 0..<size {
        func at(_ i: Int, _ j: Int) -> Int { (0..<size).contains(i) && (0..<size).contains(j) ? i * size + j : -1 }
        places.append(Place(position: Point((Float(x) + 0.5) * t, (Float(y) + 0.5) * t, 0),
                            step: [at(x + 1, y), at(x, y + 1), at(x - 1, y), at(x, y - 1)], cover: [0, 0, 0, 0]))
    } }
    for w in walls {
        let x = Float(w.x + 1) * t, a = Point(x, Float(w.y) * t, 0), b = Point(x, Float(w.y + 1) * t, 0), up = Point(0, 0, w.height)
        triangles += [a, b, b + up, a, b + up, a + up]
        let i = w.x * size + w.y, j = i + size, kind = w.height > 100 ? 2 : 1
        if i != gap { places[i].step[0] = -1; places[j].step[2] = -1 }
        places[i].cover[0] = kind; places[j].cover[2] = kind
    }
    return Field(places: places, triangles: triangles + extra)
}

// Round numbers made up for these checks. The viewer reads the real ones from the game.
private let numbers = Numbers(
    halfCover: 20, fullCover: 40, height: 3, heightBonus: 20, hunkerDefence: 30, hunkerDodge: 50,
    angleNear: 10, angleFar: 40, angleTiles: 11, angleBonus: 0.5, reaction: 0.3, reactionDash: 0.4, graze: 0.5,
    fullSquad: 4, assistFrom: 50, assistMost: 95, missStreak: 10, hitStreak: 0, lostOurs: 10, lostTheirs: -10, assist: 1.1,
    markAim: 10, markCritical: 0, markCooldown: 2, markTurns: 2, forgetAfter: 10, difficulty: 1,
    fall: 2, bleedTurns: 4, bleedHarder: 10, willSight: 0.05, willChance: 0.5, willMost: 0.33, willHurt: 5,
    noCover: -4, midCover: 1, leaderCover: 2.5, goodCover: 1.1, distanceScale: 16, linger: 0.75, spread: 6, spreadLeast: 0.2)

/// A small tree in the style of the game's: run for cover when met, then move once, and shoot or keep watch.
private let minds: Minds = {
    func node(_ type: String, _ children: [String] = [], _ values: [String] = []) -> Minds.Node { Minds.Node(type: type, children: children, values: values) }
    let all: [String: Minds.Node] = [
        "GenericAIRoot": node("Selector", ["Patrol", "::Fight", "SkipMove"]), "GenericScamperRoot": node("Selector", ["Run", "SkipMove"]),
        "Patrol": node("Sequence", ["NotMet", "SelectGreenAlertAction"]), "NotMet": node("Inverter", ["HasRevealed"]), "HasRevealed": node("Condition"),
        "Grunt::Fight": node("Selector", ["First", "Shoot", "Empty", "Watch"]),
        "First": node("Sequence", ["Fresh", "Run"]), "Fresh": node("StatCondition", [], ["ActionPoints", ">", "1"]),
        "Run": node("Sequence", ["FindDestinationWithLoS-Plain", "SelectAbility-StandardMove"]),
        "Shoot": node("Sequence", ["SetTargetStack-StandardShot", "Each", "HasValidTarget-StandardShot", "SelectAbility-StandardShot"]),
        "HasValidTarget-StandardShot": node("Condition"), "Each": node("RepeatUntilFail", ["One"]),
        "One": node("Sequence", ["SetNextTarget", "Rate", "UpdateBestTarget"]), "Rate": node("Selector", ["Likely", "AddToTargetScore_40"]),
        "Likely": node("Sequence", ["TargetHitChanceHigh", "AddToTargetScore_70"]), "TargetHitChanceHigh": node("Condition"),
        "Empty": node("Sequence", ["Dry", "SelectAbility-Reload"]), "Dry": node("Inverter", ["HasAmmo"]), "HasAmmo": node("Condition"),
        "Watch": node("Sequence", ["SelectAbility-Overwatch"])]
    return Minds(trees: Dictionary(uniqueKeysWithValues: all.map { ($0.key.lowercased(), $0.value) }),
                 tastes: ["plain": Minds.Taste(cover: 2, distance: 4, flank: 1, sight: 0, fewInSight: 1, friends: 1, near: 1, far: 1)],
                 jobs: [Minds.Job(name: "Leader", engaged: true, takers: ["Boss", "Grunt"]), Minds.Job(name: "Guard", engaged: false, takers: ["Grunt"])])
}()

private func kind(_ name: String, health: Int = 5, aim: Int = 65, damage: Int = 4, flank: Int = 40, range: [Int] = [], mind: String? = nil, grenade: Bool = false, mobility: Float = 12, will: Int = 40) -> Kind {
    let harm = Harm(damage: damage, spread: 1, plusOne: 0, critical: 2)
    return Kind(name: name, template: mind ?? "Soldier", health: health, aim: aim, defence: 0, dodge: 0, critical: 0, flank: flank,
                mobility: mobility, sight: 27, detection: 12, noise: 27, ideal: 6, harm: harm, clip: 3, breaks: 5, range: range, figure: 0,
                grenade: grenade ? Grenade(harm: Harm(damage: 3, spread: 0, plusOne: 0, critical: 0), range: 10, radius: 3, noise: 30, breaks: 10) : nil, will: will, willSpread: 0, mind: mind, marks: false)
}
private func grunt(_ name: String, health: Int = 5, mobility: Float = 12) -> Kind { kind(name, health: health, mind: "Grunt", mobility: mobility) }
private func post(_ name: String) -> Kind { grunt(name, mobility: 0) }  // one that stays put
private func battle(_ f: Field, _ squad: [(Kind, Int)], _ pods: [[(Kind, Int)]], zones: [Rules.Zone] = [], goal: Point = .zero, hidden: Bool = false, seed: UInt64 = 1) -> Battle {
    Battle(field: f, numbers: numbers, minds: minds, squad: squad, pods: pods, zones: zones, goal: goal, hidden: hidden, seed: seed)
}

@main enum Tests {
    static func main() {
        ground(); sight(); paths(); cover(); odds(); orders(); reactions(); concealment(); grenades(); thinking(); groups(); unseen(); objective(); breaking(); bleeding(); wholeBattles()
        print(failures == 0 ? "All battle checks passed." : "\(failures) checks failed.")
        exit(failures == 0 ? 0 : 1)
    }

    /// Places worked out from triangles: a floor of five by five tiles with one box on it.
    static func ground() {
        let t = Field.tile
        func quad(_ a: Point, _ b: Point, _ c: Point, _ d: Point) -> [Point] { [a, b, c, a, c, d] }
        func box(_ low: Point, _ high: Point) -> [Point] {
            func p(_ x: Int, _ y: Int, _ z: Int) -> Point { Point(x == 0 ? low.x : high.x, y == 0 ? low.y : high.y, z == 0 ? low.z : high.z) }
            return quad(p(0, 0, 0), p(1, 0, 0), p(1, 1, 0), p(0, 1, 0)) + quad(p(0, 0, 1), p(1, 0, 1), p(1, 1, 1), p(0, 1, 1))
                + quad(p(0, 0, 0), p(1, 0, 0), p(1, 0, 1), p(0, 0, 1)) + quad(p(1, 0, 0), p(1, 1, 0), p(1, 1, 1), p(1, 0, 1))
                + quad(p(1, 1, 0), p(0, 1, 0), p(0, 1, 1), p(1, 1, 1)) + quad(p(0, 1, 0), p(0, 0, 0), p(0, 0, 1), p(0, 1, 1))
        }
        func survey(_ low: Point, _ high: Point) -> Field {
            let floor = quad(Point(0, 0, 0), Point(5 * t, 0, 0), Point(5 * t, 5 * t, 0), Point(0, 5 * t, 0)), b = box(low, high)
            return Field(triangles: floor + b, owner: [0, 0] + Array(repeating: 1, count: b.count / 3), corner: .zero, wide: 5, deep: 5)
        }
        func at(_ f: Field, _ x: Float, _ y: Float, _ z: Float = 0) -> Int? { f.places.indices.first { f.places[$0].open && length(f.places[$0].position - Point((x + 0.5) * t, (y + 0.5) * t, z)) < 1 } }

        for (height, kind) in [(Float(70), 1), (200, 2)] {
            let f = survey(Point(188, 0, 0), Point(196, 5 * t, height)), i = at(f, 1, 2)!, j = at(f, 2, 2)!
            check(f.places[i].cover[0] == kind && f.places[i].step[0] < 0 && f.places[j].cover[2] == kind, "a wall gives cover on both sides")
            check((f.reach(from: i, limit: 1).cost[j] != nil) == (kind == 1), "only a low wall can be climbed over")
            check(f.remove(1) && !f.remove(1), "an object can be destroyed once")
            check(f.places[i].cover == [0, 0, 0, 0] && f.places[i].step[0] == j, "destroyed cover leaves open ground")
        }
        let crate = survey(Point(2 * t, 2 * t, 0), Point(3 * t, 3 * t, 64)), top = at(crate, 2, 2, 64)!, beside = at(crate, 1, 2)!
        check(at(crate, 2, 2) == nil, "there is no place inside a crate")
        check(crate.reach(from: beside, limit: 1).cost[top] != nil, "a soldier can climb onto a crate")
        crate.remove(1)
        check(!crate.places[top].open && crate.below(top) == at(crate, 2, 2), "someone on a destroyed crate lands on the ground")
        check(crate.reach(from: beside, limit: 1).cost[crate.below(top)!] != nil, "the ground under it can be walked on")
        let deck = survey(Point(2 * t, 2 * t, 300), Point(5 * t, 5 * t, 310)), edge = at(deck, 2, 2, 310)!, under = at(deck, 1, 2)!
        check(deck.reach(from: edge, limit: 1).cost[under] == 1, "a drop costs one step")
        check(deck.reach(from: under, limit: 99).cost[edge] == nil, "nobody climbs a storey without a ladder")
        let kerb = survey(Point(2 * t, 0, -1), Point(5 * t, 5 * t, 16))
        check(kerb.places[at(kerb, 1, 1)!].step[0] == at(kerb, 2, 1, 16), "a kerb is a step")
        let roof = survey(Point(0, 0, 180), Point(2 * t, 5 * t, 192))
        check(at(roof, 0, 0) != nil && at(roof, 0, 0, 192) != nil && roof.reach(from: at(roof, 1, 1)!, limit: 99).cost[at(roof, 1, 1, 192)!] == nil, "storeys are separate")
        let house = box(Point(2 * t, 2 * t, 0), Point(5 * t, 5 * t, 512)), yard = quad(Point(0, 0, 0), Point(5 * t, 0, 0), Point(5 * t, 5 * t, 0), Point(0, 5 * t, 0))
        let tall = Field(triangles: yard + house, owner: [0, 0] + Array(repeating: 1, count: house.count / 3), ladders: [Ladder(foot: Point(1.5 * t, 2.5 * t, 0), head: Point(2.5 * t, 2.5 * t, 520))], corner: .zero, wide: 5, deep: 5)
        let base = at(tall, 1, 2)!, ridge = at(tall, 2, 2, 512)!
        check(tall.reach(from: base, limit: 9).cost[ridge] == 2 && tall.reach(from: ridge, limit: 2).cost[base] == 1, "a ladder costs one step for each storey up, and one down")
        let up = tall.path([base, ridge])
        check(up.count == 4 && up[1].x == up[2].x && up[2].z == 512, "a climber goes straight up the ladder")
        tall.remove(1)
        check(tall.rungs.isEmpty && tall.reach(from: base, limit: 9).cost[ridge] == nil, "a ladder to a destroyed roof leads nowhere")
        check(at(survey(Point(0, 0, 90), Point(t, t, 100)), 0, 0) == nil, "a low ceiling leaves no room to stand")
    }

    static func sight() {
        let wall = (0..<9).map { (x: 4, y: $0, height: Float(200)) }
        let f = arena(9, walls: wall), low = arena(9, walls: [(4, 4, 64)])
        check(!f.sees(2 * 9 + 4, 7 * 9 + 4, within: 18), "a full wall hides what is behind it")
        check(low.sees(2 * 9 + 4, 7 * 9 + 4, within: 18), "a low wall does not")
        check(!low.sees(2 * 9 + 4, 7 * 9 + 4, within: 4), "sight has a limit")
        let pillar = arena(9, walls: [(4, 4, 200)])
        check(pillar.sees(4 * 9 + 4, 8 * 9 + 4, within: 18), "a soldier can lean out from a pillar")
        for i in stride(from: 0, to: 81, by: 7) { for j in stride(from: 3, to: 81, by: 5) {
            check(pillar.clear(pillar.places[i].position + Point(0, 0, 90), pillar.places[j].position + Point(0, 0, 90))
                == pillar.clear(pillar.places[j].position + Point(0, 0, 90), pillar.places[i].position + Point(0, 0, 90)), "lines work both ways")
        } }
    }

    static func paths() {
        let f = arena(9, walls: (0..<8).map { (x: 4, y: $0, height: Float(64)) })
        let way = f.reach(from: 4 * 9, limit: 30)
        check(way.route(to: 5 * 9).contains(4 * 9 + 8), "the route goes round the wall")
        check(f.reach(from: 0, limit: 3).cost.values.allSatisfy { $0 <= 3 }, "nothing beyond the limit")
        check(f.reach(from: 0, limit: 20, blocked: [1]).cost[1] == nil, "occupied places are closed")
    }

    static func cover() {
        let f = arena(12, walls: [(8, 5, 64), (8, 6, 64), (8, 9, 200)]), low = 9 * 12 + 5
        check(f.shelter(at: low, from: 2 * 12 + 5).cover == 1 && f.shelter(at: low, from: 2 * 12 + 5).angle > 89, "a wall shelters from straight ahead")
        check(f.shelter(at: low, from: 8 * 12 + 11).cover == 1, "and from anyone beyond it, however far to the side")
        check(f.shelter(at: low, from: 9 * 12 + 11).cover == 0 && f.shelter(at: low, from: 11 * 12 + 5).cover == 0, "but not from beside or behind")
        check(f.extends(low, side: 2, towards: 2 * 12 + 11) && !f.extends(low, side: 2, towards: 2 * 12), "a low wall can go on past the next tile")
    }

    static func odds() {
        let f = arena(20, walls: [(8, 5, 64), (8, 7, 200), (8, 14, 64)])
        func at(_ x: Int, _ y: Int) -> Int { x * 20 + y }
        let b = battle(f, [(kind("A"), at(1, 5))], [[(post("B"), at(9, 5)), (post("C"), at(9, 7)), (post("D"), at(9, 2)), (post("E"), at(9, 14))]])
        check(b.odds(0, on: 1) == Odds(hit: 45, critical: 0, graze: 0, cover: 1, flanked: false), "half cover takes 20")
        check(b.odds(0, on: 2, from: at(1, 7)).hit == 25, "full cover takes 40")
        check(b.odds(0, on: 3) == Odds(hit: 65, critical: 40, graze: 0, cover: 0, flanked: true), "no cover means a flank, and the shooter's chance of a critical hit")
        check(b.odds(0, on: 1, from: at(14, 5)).flanked, "cover only helps on its own side")
        // The line at 9.5 degrees to the wall is as good as the angle gets: half of the cover.
        check(b.odds(0, on: 4, from: at(8, 8)).hit == 55, "a shot nearly along the wall gets half of the cover back")
        check(b.odds(1, on: 0, from: at(8, 9)).hit == 65, "the squad stands in the open here")
        let near = battle(f, [(kind("A", range: [0, 20, 15, 10]), at(9, 5))], [[(post("B"), at(12, 5))]])
        check(near.odds(0, on: 1).hit == 75 && near.odds(0, on: 1, from: at(2, 5)).hit == 75, "the last step of the range table goes on for ever")
        let run = near.odds(0, on: 1, reaction: true)
        check(run.hit == 53 && run.critical == 0, "a reaction shot loses three tenths and is never critical")
        check(!battle(f, [(kind("A"), at(1, 5))], []).hunker(0), "hunkering needs cover")
        let low = battle(f, [(kind("A"), at(9, 5))], [[(post("B"), at(2, 5))]])
        check(low.hunker(0) && low.odds(1, on: 0) == Odds(hit: 15, critical: 0, graze: 8, cover: 1, flanked: false), "hunkering down takes 30 and grazes half of the hits")
        // Distances count in whole tiles, so a little over eleven is still eleven.
        check(b.odds(0, on: 4, from: at(8, 3)).hit == 55, "the good angle holds until the twelfth tile")
        // What goes above 100 is only cut off at the end.
        let sharp = battle(f, [(kind("A", aim: 130), at(1, 2))], [[(post("B"), at(9, 2))]])
        check(sharp.odds(0, on: 1).hit == 100 && sharp.odds(0, on: 1, reaction: true).hit == 91, "a reaction shot loses three tenths of the whole chance")
        // Ground that lies a hair below its level belongs to that level.
        func raised(_ z: Float) -> Int { battle(Field(places: f.places.indices.map { i in var p = f.places[i]; p.position.z = i == at(1, 2) ? z : -1e-6; return p }, triangles: []), [(kind("A"), at(1, 2))], [[(post("B"), at(9, 2))]]).odds(0, on: 1).hit }
        check(raised(191.9999) == 85 && raised(192) == 85 && raised(128) == 65, "three levels up is higher ground")
        // Each side has its own run of hits and misses.
        b.count(.squad, hit: false); b.count(.squad, hit: false); b.count(.squad, hit: false, fair: false); b.count(.enemy, hit: true)
        check(b.streaks[.squad]! == (2, 0) && b.streaks[.enemy]! == (0, 1), "an enemy's hit leaves the squad's run alone")
        b.count(.squad, hit: true)
        check(b.streaks[.squad]! == (0, 1), "a hit ends a run of misses")
    }

    static func orders() {
        let f = arena(30)
        let b = battle(f, [(kind("A"), 0)], [[(grunt("B"), 29 * 30 + 29)]], seed: 2)
        check(!b.shoot(0, 1), "cannot shoot what is out of sight")
        check(!b.reload(0), "a full clip needs no reload")
        check(b.reach(0).cost.values.max()! <= 16 && b.reach(0, moves: 1).cost[8] != nil && b.reach(0, moves: 1).cost[9] == nil, "twelve metres are eight tiles")
        check(b.move(0, to: 5) && b.units[0].actions == 1 && !b.units[0].dashed, "a short walk costs one action")
        check(!b.move(0, to: 25), "the second walk is a single one")
        check(b.watch(0) && !b.move(0, to: 6), "overwatch ends the turn")
        b.endTurn()
        check(b.turn == .squad && b.units[0].actions == 2 && !b.units[0].watching, "the next turn starts fresh")
        check(b.move(0, to: 16) && b.units[0].actions == 0 && b.units[0].dashed, "a dash costs both")
        let close = battle(f, [(kind("A", aim: 0), 0)], [[(grunt("B", health: 99), 9)]])
        check(close.shoot(0, 1) && close.units[0].actions == 0, "a shot ends the turn")
        close.endTurn()
        check(close.units[0].ammo == 2 && close.reload(0) && close.units[0].actions == 1 && close.units[0].ammo == 3, "a reload costs one action and does not end the turn")
    }

    static func reactions() {
        // A tall screen hides the enemy, who walks out from behind it on patrol.
        let n = 20, f = arena(n, walls: (6..<n).map { (x: 9, y: $0, height: Float(200)) })
        func start(hidden: Bool) -> Battle {
            let b = battle(f, [(kind("A", health: 50, aim: 300, damage: 9), 4 * n + 5)], [[(grunt("B"), 14 * n + 10)]], zones: [Rules.Zone(along: 0, width: 0, depth: 0)], goal: f.places[14 * n + 3].position, hidden: hidden, seed: 3)
            b.watch(0)
            _ = b.takeEvents()
            b.endTurn()
            return b
        }
        let b = start(hidden: false), events = b.takeEvents()
        check(b.revealed[0] && events.contains(.noticed([1])) || !b.units[1].alive, "a patrol that walks into view meets the squad")
        check(events.filter { if case .shot(0, 1, _, reaction: true) = $0 { true } else { false } }.count == 1, "overwatch fires once")
        let quiet = start(hidden: true)
        check(!quiet.takeEvents().contains { if case .shot = $0 { true } else { false } } && quiet.units[0].hidden, "nobody fires from hiding")
    }

    static func concealment() {
        let n = 20, f = arena(n, walls: [(9, 5, 64)])
        func at(_ x: Int, _ y: Int) -> Int { x * n + y }
        let squad = [(kind("A"), at(0, 5)), (kind("B"), at(0, 7))], pods = [[(grunt("C", health: 50), at(14, 5)), (grunt("D", health: 50), at(14, 8))]]
        let b = battle(f, squad, pods, hidden: true)
        check(b.inView == [2, 3] && !b.revealed[0], "a hidden squad sees the group before it is seen")
        check(b.move(0, to: at(5, 5)) && b.units[0].hidden && !b.exposes(at(5, 5)), "walking up in the open is safe from afar")
        check(b.exposes(at(8, 5)) && !b.exposes(at(9, 5)), "up close only cover hides")
        check(b.move(0, to: at(9, 5)) || b.move(0, to: at(8, 5)), "it can go on")
        let found = b.takeEvents()
        check(found.contains(.exposed(0)) == !b.units[0].hidden && b.units[0].hidden == b.units[1].hidden, "the squad is found out together")
        let c = battle(f, squad, pods, hidden: true)
        check(c.shoot(0, 2) && !c.units[1].hidden && c.revealed[0], "a shot gives everyone away")
        let log = c.takeEvents(), run = log.firstIndex(of: .noticed([2, 3]))
        check(run != nil && log[run!...].contains { if case .walk(2, _) = $0 { true } else { false } }, "and the group runs for cover at once")
        check(c.units[2].actions == 0 && c.turn == .squad, "which costs it no turn of its own")
    }

    static func grenades() {
        let n = 20, f = arena(n, walls: [(5, 5, 200), (5, 4, 200), (5, 6, 200)])
        func at(_ x: Int, _ y: Int) -> Int { x * n + y }
        let b = battle(f, [(kind("A", grenade: true), at(0, 10)), (kind("B"), at(6, 12))], [[(grunt("C"), at(6, 10)), (grunt("D"), at(9, 10))]])
        // They have run for cover by now, so aim at where they stand.
        check(b.canThrow(0, to: at(6, 10)) && !b.canThrow(0, to: at(7, 10)), "ten metres are six tiles and a bit")
        check(!b.canThrow(1, to: at(6, 10)), "only with a grenade in hand")
        let caught = b.caught(by: b.units[0].kind.grenade!, at: at(6, 11))
        check(caught.contains(1) && caught.allSatisfy { f.distance(b.units[$0].at, at(6, 11)) <= 2 }, "it reaches two tiles, friends included")
        let before = b.units.map(\.health)
        check(b.toss(0, at: at(6, 11)) && b.units[0].grenades == 0 && b.units[0].actions == 0, "one throw each")
        check(b.units.indices.allSatisfy { b.units[$0].health == before[$0] - (caught.contains($0) ? 3 : 0) }, "and it never misses")
        let wall = battle(f, [(kind("A"), at(6, 5))], [[(grunt("C"), at(19, 19))]])
        check(wall.caught(by: b.units[0].kind.grenade!, at: at(5, 5)).isEmpty, "a wall stops the blast")
    }

    static func thinking() {
        let f = arena(20, walls: [(12, 5, 200), (12, 12, 64)])
        func at(_ x: Int, _ y: Int) -> Int { x * 20 + y }
        let b = battle(f, [(kind("A"), at(8, 5)), (kind("B"), at(8, 9))], [[(grunt("C"), at(16, 9))]])
        check(b.revealed[0] && b.unknown.isEmpty, "the trees ask nothing that has no answer: \(b.unknown)")
        let sheltered = b.living(.squad).filter { b.sees(2, $0) }.map { f.shelter(at: b.units[2].at, from: b.units[$0].at).cover }
        check(!sheltered.isEmpty && !sheltered.contains(0), "it runs to where a wall is between it and everyone it sees")
        b.endTurn()
        check(b.takeEvents().contains { if case .shot(2, _, _, reaction: false) = $0 { true } else { false } } || b.units[2].watching, "then it fights")
    }

    static func groups() {
        let n = 40, f = arena(n, walls: (0..<n).map { (x: 19, y: $0, height: Float(200)) }.filter { $0.y != 39 })
        func at(_ x: Int, _ y: Int) -> Int { x * n + y }
        let b = battle(f, [(kind("A", aim: 0), at(5, 5))], [[(grunt("B", health: 90), at(10, 5))], [(grunt("C"), at(21, 5)), (grunt("D"), at(21, 7))], [(grunt("E"), at(38, 20))]])
        check(b.revealed == [true, false, false], "only the group in view joins in")
        b.shoot(0, 1)
        check(b.units[2].alert == .wary && b.units[3].alert == .wary && b.units[4].alert == .calm, "a shot is heard through a wall, but not from afar")
        b.endTurn()
        check(b.job(1) == "Leader" && b.job(2) == "Guard" && b.job(3) == "Guard" && b.job(4) == nil, "jobs go to the first that fit, or to a whole group that waits")
    }

    /// An enemy that nobody has seen must not show up as a hole in the tiles, and must not be walked through.
    static func unseen() {
        // Tall walls with one gap, and a box around the tile behind it.
        let n = 17, dark = arena(n, walls: (0..<n).map { (x: 7, y: $0, height: Float(200)) }, gap: 7 * n + 8, extra: lid(8 * n + 8))
        let b = battle(dark, [(kind("A"), 2 * n + 8)], [[(grunt("B"), 8 * n + 8)]], seed: 5)
        check(b.targets(0).isEmpty && b.targets(1).isEmpty, "neither sees the other")
        check(b.reach(0).cost[8 * n + 8] != nil && b.move(0, to: 8 * n + 8), "the tile of an unseen enemy looks free")
        check(b.units[0].at == 7 * n + 8, "the walker stops on the last free tile")
        check(b.reach(0).cost[8 * n + 8] == nil, "and has learnt that it is taken")
    }

    /// Four tall walls around one tile.
    private static func lid(_ i: Int) -> [Point] {
        let p = Point(Float(i / 17) * 96, Float(i % 17) * 96, 0), up = Point(0, 0, 200)
        let c = [p, p + Point(96, 0, 0), p + Point(96, 96, 0), p + Point(0, 96, 0)]
        return (0..<4).flatMap { k in let a = c[k], b = c[(k + 1) % 4]; return [a, b, b + up, a, b + up, a + up] }
    }

    /// Both sides play themselves for many seeds. The rules must hold at every step, and every battle must end.
    static func objective() {
        let f = arena(12)
        func start(_ enemy: Int, hidden: Bool = false) -> Battle {
            Battle(field: f, numbers: numbers, minds: minds, squad: [(kind("A", aim: 200), 0), (kind("B"), 1)], pods: [[(kind("C", health: 1, mind: "Grunt", mobility: 0), enemy)]],
                   charge: Charge(at: f.places[0].position), hidden: hidden, seed: 3)
        }
        let first = start(60)
        check(!first.plant(1), "the charge needs the right place")
        check(first.plant(0) && first.units[0].actions == 2, "planting costs nothing")
        check(!first.plant(0), "there is one charge")
        check(first.winner == nil, "enemies are left")
        check(first.shoot(0, 2) && first.winner == .squad, "the last kill wins")
        let last = start(60)
        check(last.shoot(0, 2) && last.winner == nil, "the charge is left")
        last.endTurn()
        check(last.plant(0) && last.winner == .squad, "planting last wins")
        let quiet = start(143, hidden: true)
        check(quiet.units[1].hidden, "the squad starts hidden")
        check(quiet.plant(0) && !quiet.units[1].hidden, "planting gives the squad away")
    }

    /// A low wall between two sides, made of one object for each tile.
    static func breaking() {
        let t = Field.tile, side = 12
        func rows(toughness: Int) -> Field {
            func sheet(_ a: Point, _ b: Point, _ c: Point, _ d: Point) -> [Point] { [a, b, c, a, c, d] }
            let end = Float(side) * t, x = 6 * t
            var triangles = sheet(.zero, Point(end, 0, 0), Point(end, end, 0), Point(0, end, 0)), owner: [Int32] = [0, 0]
            for k in 0..<side {
                let y = Float(k) * t
                triangles += sheet(Point(x, y, 0), Point(x, y + t, 0), Point(x, y + t, 70), Point(x, y, 70))
                owner += [Int32(k + 1), Int32(k + 1)]
            }
            return Field(triangles: triangles, owner: owner, health: [0] + Array(repeating: toughness, count: side), corner: .zero, wide: side, deep: side)
        }
        func start(_ toughness: Int, _ squad: [Kind], enemy: Kind, seed: UInt64 = 1) -> Battle {
            battle(rows(toughness: toughness), squad.enumerated().map { ($0.element, 2 * side + 5 + $0.offset) }, [[(enemy, 6 * side + 5)]], seed: seed)
        }
        func broken(_ b: Battle) -> [Int] { b.takeEvents().flatMap { if case .broke(let all) = $0 { all } else { [Int]() } } }
        let still = kind("E", health: 50, aim: 0, mind: "Grunt", mobility: 0)
        for (toughness, falls) in [(10, true), (20, false)] {
            let b = start(toughness, [kind("A", grenade: true)], enemy: still), f = b.field
            check(f.places[6 * side + 5].cover[2] == 1, "the wall is cover")
            check(b.toss(0, at: 6 * side + 5), "the wall is in reach")
            check(broken(b).contains(6) == falls && (f.places[6 * side + 5].cover[2] == 0) == falls, "a grenade breaks what is weak enough")
        }
        // A platform one storey up, over open ground. Object 1 is the platform.
        func raised(_ squad: [(Kind, Bool)], bleeding: Int? = nil, dead: Int? = nil, walls: Int = 0) -> (Battle, Int, Int) {
            let end = Float(side) * t, low = 6 * t, high = 7 * t, z: Float = 300
            func sheet(_ a: Point, _ b: Point, _ c: Point, _ d: Point) -> [Point] { [a, b, c, a, c, d] }
            let ground = sheet(.zero, Point(end, 0, 0), Point(end, end, 0), Point(0, end, 0)), deck = sheet(Point(low, low, z), Point(high, low, z), Point(high, high, z), Point(low, high, z))
            let roof = sheet(Point(t, low, z), Point(2 * t, low, z), Point(2 * t, high, z), Point(t, high, z))  // where the thrower stands
            let edges = [(Point(low, low, 0), Point(low, high, 0)), (Point(high, low, 0), Point(high, high, 0)), (Point(low, low, 0), Point(high, low, 0)), (Point(low, high, 0), Point(high, high, 0))]
            let round = edges.prefix(walls).flatMap { sheet($0.0, $0.1, $0.1 + Point(0, 0, 270), $0.0 + Point(0, 0, 270)) }  // these cannot break
            let f = Field(triangles: ground + deck + roof + round, owner: [0, 0, 1, 1, 2, 2] + Array(repeating: 3, count: walls * 2), health: [0, 5, 99, 0], corner: .zero, wide: side, deep: side)
            func at(_ z: Float) -> Int { f.places.indices.first { length(f.places[$0].position - Point(6.5 * t, 6.5 * t, z)) < 1 }! }
            let far = f.places.indices.first { length(f.places[$0].position - Point(1.5 * t, 6.5 * t, z)) < 1 }!, away = f.places.indices.first { length(f.places[$0].position - Point(Float(side) * t - 0.5 * t, 0.5 * t, 0)) < 1 }!
            let (up, down) = (at(z), at(0))
            let b = battle(f, [(kind("Thrower", grenade: true), far)] + squad.map { ($0.0, $0.1 ? up : down) }, [[(post("E"), away)]])
            if let bleeding { (b.units[bleeding].health, b.units[bleeding].bleeding) = (1, 3) }
            if let dead { b.units[dead].health = 0 }
            return (b, up, down)
        }
        func falls(_ b: Battle) -> [Int] { b.takeEvents().compactMap { if case .dropped(let u, _) = $0 { u } else { nil } } }
        for state in ["able", "bleeding", "dead"] {
            let (b, up, down) = raised([(kind("A", health: 30), true)], bleeding: state == "bleeding" ? 1 : nil, dead: state == "dead" ? 1 : nil)
            check(b.units[1].at == up && b.toss(0, at: up) && !b.field.places[up].open, "the platform can be destroyed, \(state)")
            check(falls(b) == [1] && b.units[1].at == down, "somebody \(state) goes down with the floor")
            check(state == "able" ? b.units[1].health == 30 - 3 - 2 : b.units[1].health == 0, "the blast and the fall hurt as in the game, \(state): \(b.units[1].health)")
        }
        do {
            let (b, up, down) = raised([(kind("A", health: 30), true), (kind("B", health: 30), false)])
            check(b.toss(0, at: up) && falls(b) == [1], "only the one on the platform falls")
            check(b.units[2].at == down && b.units[1].at != down && b.field.places[b.units[1].at].open && b.field.distance(b.units[1].at, down) < 2, "who falls on somebody lands beside them")
            check(b.units[1].health <= 30 - 3 - 2 && b.units[2].health <= 30 - 2, "both are hurt: \(b.units[1].health), \(b.units[2].health)")
        }
        for walls in 1...4 {
            let (b, up, down) = raised([(kind("A", health: 30), true), (kind("B", health: 30), false)], walls: walls)
            check(b.toss(0, at: up) && falls(b) == [1] && b.units[1].at != down && b.units[2].at == down, "with \(walls) walls, who falls on somebody still lands elsewhere")
            check(b.units[1].health <= 30 - 3 - 2 && b.units[2].health <= 30 - 2, "and both are hurt")
            guard walls < 4 else { continue }
            let from = b.field.places[up].position, to = b.field.places[b.units[1].at].position
            let way = (0...61).map { k -> Point in let t = Float(k) / 61; return Point(from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t, from.z + (to.z - from.z) * t * t) }
            check([Float(24), 90].allSatisfy { h in zip(way, way.dropFirst()).allSatisfy { b.field.clear($0 + Point(0, 0, h), $1 + Point(0, 0, h)) } }, "nobody falls through a wall, \(walls) of 4 sides closed")
        }
        var hits = 0
        for seed in 1...40 {
            let b = start(5, [kind("A", aim: 0)], enemy: still, seed: UInt64(seed))
            b.shoot(0, 1)
            hits += broken(b).count
        }
        check(hits > 20, "most misses break something nearby, but only \(hits) of 40 did")
        for seed in 1...40 {
            let f = rows(toughness: 5), b = battle(f, [(kind("A", health: 50), 5 * side + 5)], [[(kind("E", aim: 0, mind: "Grunt", mobility: 0), 9 * side + 5)]], seed: UInt64(seed))
            b.endTurn()
            check(!broken(b).contains(6), "a miss spares the squad's own cover")
            check(f.places[5 * side + 5].cover[0] == 1, "a battle leaves the ground it was given alone")
        }
    }

    static func bleeding() {
        let f = arena(12), killer = kind("E", health: 50, aim: 300, damage: 20, mind: "Grunt", mobility: 0)
        func start(will: Int, seed: Int = 1, mates: Int = 1, foe: Kind? = nil) -> Battle {
            battle(f, (0...mates).map { (kind("S\($0)", aim: 200, will: will), $0 == 0 ? 60 : 130 + $0) }, [[(foe ?? killer, 64)]], seed: UInt64(seed))
        }
        var saved = 0
        for seed in 1...200 {
            let b = start(will: 40, seed: seed, mates: 0)
            b.endTurn()
            check((b.winner == .enemy) != b.units[0].alive, "nobody left who can act is a defeat")
            if b.units[0].bleeding > 0 { saved += 1 }
        }
        check((35...90).contains(saved), "about three in ten bleed out, not \(saved) of 200")
        let b = start(will: 200, mates: 3, foe: kind("E", health: 500, aim: 300, damage: 20, mind: "Grunt", mobility: 0))
        b.endTurn()
        let down = b.units.firstIndex { $0.bleeding > 0 }
        check(down != nil && b.units[down!].health == 1 && !b.move(down!, to: 0), "someone bleeding out cannot act")
        var lost = 0
        for seed in 1...100 { let b = start(will: 40, seed: seed); check([38, 40].contains(b.units[0].will), "one enemy costs two points or nothing"); lost += b.units[0].will == 38 ? 1 : 0 }
        check((30...70).contains(lost), "half of them lose nerve")
        let calm = start(will: 40, mates: 0), will = calm.units[0].will
        calm.shake(0, 0)
        check(calm.units[0].will == will, "a wound that costs less than a point can cost nothing")
        calm.shake(0, 5, least: 1, floor: 36)
        check(calm.units[0].will == max(will - 5, 36), "a loss stops at its limit")
        calm.shake(0, 5, least: 1, floor: 39)
        check(calm.units[0].will == max(will - 5, 36), "and someone below the limit loses nothing, and gains nothing")
    }

    static func wholeBattles() {
        var wins = 0
        for seed in 1...100 {
            let walls = (0..<40).map { k in (x: (k * 7 + seed) % 23, y: (k * 11 + seed * 3) % 24, height: Float(k % 2 == 0 ? 64 : 200)) }
            let f = arena(24, walls: walls)
            func fight(aside: Bool = false) -> ([Event], Side?) {
                let b = battle(f, (0..<4).map { (kind("S\($0)", grenade: true), $0) }, [(0..<2).map { (grunt("T\($0)", health: 6), 12 * 24 + 20 + $0) }, (0..<3).map { (grunt("U\($0)"), 23 * 24 + 20 + $0) }],
                               zones: [Rules.Zone(along: 3, width: 16, depth: 6), Rules.Zone(along: -4, width: 16, depth: 4)], goal: f.places[16 * 24 + 12].position, hidden: true, seed: UInt64(seed))
                var log: [Event] = []
                for _ in 0..<80 where b.winner == nil {
                    for u in b.living(.squad) where b.winner == nil && b.units[u].alive {
                        if b.units[u].ammo == 0 { b.reload(u) }
                        if let t = b.targets(u).max(by: { b.odds(u, on: $0).hit < b.odds(u, on: $1).hit }) {
                            if !b.toss(u, at: b.units[t].at) { b.shoot(u, t) }
                            continue
                        }
                        let goal = f.places[b.units[b.living(.enemy)[0]].at].position
                        if let next = b.reach(u, moves: 1).cost.keys.min(by: { (length(f.places[$0].position - goal), $0) < (length(f.places[$1].position - goal), $1) }) { b.move(u, to: next) }
                        b.watch(u)
                    }
                    if aside {  // a copy takes the enemy's turn on another thread, and the battle becomes what that copy has become
                        let copy = Battle(copying: b), done = DispatchSemaphore(value: 0)
                        DispatchQueue.global().async { copy.endTurn(); done.signal() }
                        done.wait(); b.take(copy)
                    } else { b.endTurn() }
                    log += b.takeEvents()
                    let spots = b.units.filter(\.alive).map(\.at)
                    check(Set(spots).count == spots.count, "two units share a tile, seed \(seed)")
                    check(b.units.allSatisfy { $0.health >= 0 && $0.ammo >= 0 && $0.ammo <= $0.kind.clip && $0.actions >= 0 && $0.grenades >= 0 }, "impossible unit, seed \(seed)")
                }
                check(b.unknown.isEmpty, "the trees ask for \(b.unknown)")
                return (log, b.winner)
            }
            let one = fight()
            check(one.1 != nil, "battle \(seed) never ends")
            if one.1 == .squad { wins += 1 }
            if seed <= 10 { check(fight() == one, "battle \(seed) does not replay the same") }
            check(fight(aside: true) == one, "battle \(seed) goes another way when a copy takes the enemy's turns")
        }
        print("The squad won \(wins) of 100 automatic battles.")
        check((5...97).contains(wins), "neither side should always win")
    }
}
