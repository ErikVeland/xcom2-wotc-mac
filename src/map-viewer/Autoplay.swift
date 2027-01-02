// Plays whole battles without a window, by the same pointing, clicking and key presses a person uses, and reports what goes wrong.
import Foundation

enum Order { case press(String), click(Int), shoot(Int), toss(Int) }

/// What a simple player does next: throw at a crowd, take a good shot, or else move up from cover to cover and keep watch. The charge comes last.
func decide(_ stage: Stage) -> Order {
    let battle = stage.battle, field = battle.field, u = stage.chosen, unit = battle.units[u]
    guard unit.alive, unit.actions > 0 else { return .press("\r") }
    if battle.canPlant(u) { return .press("6") }
    if unit.ammo == 0 { return .press("3") }
    let seen = battle.inView, best = battle.targets(u).max { battle.odds(u, on: $0).hit < battle.odds(u, on: $1).hit }
    if let g = unit.kind.grenade, let crowd = seen.map({ battle.units[$0].at }).first(where: { p in
        let caught = battle.caught(by: g, at: p)
        return battle.canThrow(u, to: p) && caught.count > 1 && !caught.contains { battle.units[$0].side == .squad }
    }) { return .toss(crowd) }
    if let best, unit.actions == 1 || battle.odds(u, on: best).hit >= 50 { return .shoot(best) }
    let enemy = seen.first ?? battle.living(.enemy).first
    if enemy == nil, let charge = battle.charge {
        let way = field.reach(from: unit.at, limit: .infinity), near = battle.reach(u).cost
        if let end = field.places.indices.filter({ charge.within(field.places[$0]) }).min(by: { (way.cost[$0] ?? .infinity, $0) < (way.cost[$1] ?? .infinity, $1) }),
           let next = way.route(to: end).last(where: { near[$0] != nil }), next != unit.at { return .click(next) }
        return .press("2")
    }
    let goal = battle.units[enemy!].at
    func worth(_ p: Int) -> Float {
        let cover = seen.isEmpty ? [field.places[p].cover.max()!] : seen.map { field.shelter(at: p, from: battle.units[$0].at).cover }
        return cover.map { [-7.5, 3, 6][$0] }.reduce(0, +) / Float(cover.count) - abs(field.distance(p, goal) - 7)
    }
    let near = battle.reach(u, moves: 1).cost
    var next = near.keys.max { (worth($0), $0) < (worth($1), $1) }
    // Going by the distance through walls can go back and forth for ever, so a long search takes the shortest way.
    if seen.isEmpty, battle.round > 20 { next = field.reach(from: unit.at, limit: .infinity).route(to: goal).last { near[$0] != nil } }
    if unit.actions > 1, let next, next != unit.at { return .click(next) }
    return best.map { .shoot($0) } ?? .press("2")
}

func autoplay(field: Field, script: Stage.Script, first: UInt64, battles: Int) {
    func now() -> Double { Double(DispatchTime.now().uptimeNanoseconds) / 1e6 }
    var wins = 0, rounds: [Int] = [], faults: [String] = [], turns: [Double] = [], orders: [Double] = [], longest: Float = 0, unknown: Set<String> = []

    for seed in first..<first + UInt64(battles) {
        let stage = Stage(field: field, script: script, seed: seed), battle = stage.battle, field = battle.field
        var round = 1, steps = 0
        func fault(_ text: String) { faults.append("seed \(seed), round \(round): \(text)") }

        /// Let the screen catch up, then compare it with the rules.
        func settle() {
            var time: Float = 0
            while stage.busy, time < 120 { stage.advance(1 / 30); time += 1 / 30 }
            longest = max(longest, time)
            if stage.busy { fault("still busy after two minutes") }
            if !battle.units.allSatisfy({ !$0.alive || field.places[$0.at].open }) { fault("a unit stands on a floor that has gone") }
            let alive = battle.units.filter(\.alive).map(\.at)
            if Set(alive).count != alive.count { fault("two units share a tile") }
            for (u, unit) in battle.units.enumerated() {
                if stage.standing[u] != unit.alive { fault("\(unit.kind.name) is shown \(unit.alive ? "down" : "standing")") }
                if stage.seen[u] != (unit.side == .squad || battle.inView.contains(u)), unit.alive { fault("\(unit.kind.name) is \(stage.seen[u] ? "shown though unseen" : "seen but not shown")") }
                if stage.health[u] != unit.health { fault("\(unit.kind.name) is shown with the wrong health") }
                if unit.alive, length(stage.shown[u] - field.places[unit.at].position) > 1 { fault("\(unit.kind.name) is shown in the wrong place") }
            }
        }
        func press(_ key: String) {
            let start = now(), before = stage.screen()
            _ = stage.press(key)
            if !stage.busy, stage.screen() == before, stage.message.isEmpty { fault("key \(key) gave no answer") }
            if key == "\r" { turns.append(now() - start) } else { orders.append(now() - start) }
            settle()
        }
        func click(_ place: Int) {
            let p = field.places[place].position, start = now()
            stage.point(from: p + Point(0, 0, 50), along: Point(0, 0, -1), below: p.z + 1)
            if stage.hover != place { fault("pointing at a tile finds another one") }
            stage.click()
            orders.append(now() - start)
            settle()
        }

        settle()
        while battle.winner == nil, round <= 60, steps < 1000, faults.count < 200 {
            steps += 1
            if stage.aimed == nil, steps % 2 == 0 { press("1") }  // it must aim, or say why not
            if battle.units[stage.chosen].ammo == 0 { press("f"); press("1") }
            switch decide(stage) {
            case .press(let key): press(key); if key == "\r" { round += 1 }
            case .click(let place): click(place)
            case .toss(let place):
                let left = battle.units[stage.chosen].grenades, u = stage.chosen
                press("5"); click(place)
                if battle.units[u].grenades == left { fault("a throw was refused") }
            case .shoot(let t):
                let u = stage.chosen
                for _ in battle.units where stage.aimed != t { press("f") }
                press("1")
                if battle.units[u].actions > 0 { fault("a shot was refused") }
            }
        }
        if battle.winner == nil { fault("no end") }
        if battle.winner == .squad { wins += 1 }
        rounds.append(round)
        unknown.formUnion(battle.unknown)
    }

    var dice = Dice(state: 1)
    let pairs = (0..<20_000).map { _ -> (Int, Int) in
        let a = Int.random(in: field.places.indices, using: &dice)
        return (a, field.reach(from: a, limit: 12).cost.keys.sorted().randomElement(using: &dice)!)
    }
    let start = now(), seen = pairs.filter { field.sees($0.0, $0.1, within: script.rules.squad[0].sight / Battle.metres) }.count
    let each = (now() - start) * 1000 / Double(pairs.count)
    func spread(_ t: [Double]) -> String { let s = t.sorted(); return String(format: "median %.1f ms, slowest %.1f ms", s[s.count / 2], s.last!) }
    print("\(battles) battles: \(wins) won. Rounds: \(rounds.map(String.init).joined(separator: " "))")
    print("Enemy turn: \(spread(turns)). Squad order: \(spread(orders)). Longest playback: \(Int(longest)) s")
    print(String(format: "Sight query: %.1f microseconds, %d of %d clear", each, seen, pairs.count))
    if !unknown.isEmpty { print("The decision trees ask for things that have no answer here: \(unknown.sorted())") }
    print(faults.isEmpty ? "No faults." : "\(faults.count) faults:\n" + faults.prefix(20).joined(separator: "\n"))
}
