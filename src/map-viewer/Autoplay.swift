// Plays whole battles without a window, by the same pointing, clicking and key presses a person uses, and reports what goes wrong.
import Foundation

enum Order { case press(String), click(Int), shoot(Int) }

/// What a simple player does next: shoot if it can, or else walk towards the enemy and keep watch.
func decide(_ stage: Stage, _ field: Field) -> Order {
    let battle = stage.battle, u = stage.chosen, unit = battle.units[u]
    guard unit.alive, unit.actions > 0 else { return .press("\r") }
    if unit.ammo == 0 { return .press("3") }
    if let best = battle.targets(u).max(by: { battle.odds(u, on: $0).hit < battle.odds(u, on: $1).hit }) { return .shoot(best) }
    let goal = field.places[battle.units[battle.living(.enemy)[0]].at].position, way = battle.reach(u)
    func far(_ p: Int) -> Float { length(field.places[p].position - goal) }
    let next = way.cost.filter { $0.value <= Float(unit.kind.mobility) }.keys.min { (far($0), $0) < (far($1), $1) }
    if unit.actions > 1, let next, next != unit.at { return .click(next) }
    return .press("2")
}

func autoplay(field: Field, rules: Stage.Rules, first: UInt64, battles: Int) {
    func now() -> Double { Double(DispatchTime.now().uptimeNanoseconds) / 1e6 }
    var wins = 0, rounds: [Int] = [], faults: [String] = [], turns: [Double] = [], orders: [Double] = [], longest: Float = 0

    for seed in first..<first + UInt64(battles) {
        let stage = Stage(field: field, rules: rules, seed: seed), battle = stage.battle
        var round = 1, steps = 0
        func fault(_ text: String) { faults.append("seed \(seed), round \(round): \(text)") }

        /// Let the screen catch up, then compare it with the rules.
        func settle() {
            var time: Float = 0
            while stage.busy, time < 120 { stage.advance(1 / 30); time += 1 / 30 }
            longest = max(longest, time)
            if stage.busy { fault("still busy after two minutes") }
            let alive = battle.units.filter(\.alive).map(\.at)
            if Set(alive).count != alive.count { fault("two units share a tile") }
            for (u, unit) in battle.units.enumerated() {
                if stage.standing[u] != unit.alive { fault("\(unit.kind.name) is shown \(unit.alive ? "down" : "standing")") }
                if stage.health[u] != unit.health { fault("\(unit.kind.name) is shown with the wrong health") }
                if unit.alive, length(stage.shown[u] - field.places[unit.at].position) > 1 { fault("\(unit.kind.name) is shown in the wrong place") }
            }
        }
        func press(_ key: String) {
            let start = now()
            _ = stage.press(key)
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
            switch decide(stage, field) {
            case .press(let key): press(key); if key == "\r" { round += 1 }
            case .click(let place): click(place)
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
    }

    var dice = Dice(state: 1)
    let pairs = (0..<20_000).map { _ -> (Int, Int) in
        let a = Int.random(in: field.places.indices, using: &dice)
        return (a, field.reach(from: a, limit: 12).cost.keys.sorted().randomElement(using: &dice)!)
    }
    let start = now(), seen = pairs.filter { field.sees($0.0, $0.1, within: Battle.sight) }.count
    let each = (now() - start) * 1000 / Double(pairs.count)
    func spread(_ t: [Double]) -> String { let s = t.sorted(); return String(format: "median %.1f ms, slowest %.1f ms", s[s.count / 2], s.last!) }
    print("\(battles) battles: \(wins) won. Rounds: \(rounds.map(String.init).joined(separator: " "))")
    print("Enemy turn: \(spread(turns)). Squad order: \(spread(orders)). Longest playback: \(Int(longest)) s")
    print(String(format: "Sight query: %.1f microseconds, %d of %d clear", each, seen, pairs.count))
    print(faults.isEmpty ? "No faults." : "\(faults.count) faults:\n" + faults.prefix(20).joined(separator: "\n"))
}
