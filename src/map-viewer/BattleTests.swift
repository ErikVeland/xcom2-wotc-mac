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
private func kind(_ name: String, health: Int = 5, aim: Int = 65, damage: [Int] = [3, 5], flank: Int = 40) -> Kind {
    Kind(name: name, health: health, aim: aim, defence: 0, mobility: 12, damage: damage, critical: 2, clip: 3, flank: flank, figure: 0, range: [])
}

@main enum Tests {
    static func main() {
        sight(); paths(); odds(); orders(); reactions(); unseen(); wholeBattles()
        print(failures == 0 ? "All battle checks passed." : "\(failures) checks failed.")
        exit(failures == 0 ? 0 : 1)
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

    static func odds() {
        let f = arena(12, walls: [(8, 5, 64), (8, 7, 200)])
        let b = Battle(field: f, squad: [(kind("A"), 2 * 12 + 5)], enemies: [(kind("B"), 9 * 12 + 5), (kind("C"), 9 * 12 + 7), (kind("D"), 9 * 12 + 2)], seed: 1)
        check(b.odds(0, on: 1) == Odds(hit: 45, critical: 0, cover: 1, flanked: false), "half cover takes 20")
        check(b.odds(0, on: 2).hit == 25, "full cover takes 40")
        check(b.odds(0, on: 3) == Odds(hit: 65, critical: 40, cover: 0, flanked: true), "no cover means a flank")
        check(b.odds(0, on: 1, from: 11 * 12 + 5).flanked, "cover only helps on its own side")
        let c = Battle(field: f, squad: [(kind("A", flank: 33), 2 * 12 + 5)], enemies: [(kind("D"), 9 * 12 + 2)], seed: 1)
        check(c.odds(0, on: 1).critical == 33, "the chance of a critical hit on a flank belongs to the shooter")
    }

    static func orders() {
        let f = arena(30)
        let b = Battle(field: f, squad: [(kind("A"), 0)], enemies: [(kind("B"), 29 * 30 + 29)], seed: 2)
        check(!b.shoot(0, 1), "cannot shoot what is out of sight")
        check(!b.hunker(0), "cannot hunker in the open")
        check(!b.reload(0), "a full clip needs no reload")
        check(b.move(0, to: 5) && b.units[0].actions == 1, "a short walk costs one action")
        check(!b.move(0, to: 25), "the second walk is a single one")
        check(b.watch(0) && !b.move(0, to: 6), "overwatch ends the turn")
        b.endTurn()
        check(b.turn == .squad && b.units[0].actions == 2 && !b.units[0].watching, "the next turn starts fresh")
        check(b.units[1].at == 29 * 30 + 29, "a group that saw nothing stays put")
        check(b.move(0, to: 20) && b.units[0].actions == 0, "a dash costs both")
    }

    static func reactions() {
        let f = arena(20)
        let b = Battle(field: f, squad: [(kind("A", health: 50, aim: 200, damage: [9, 9]), 0)], enemies: [(kind("B"), 19 * 20 + 12)], seed: 3)
        b.watch(0)
        _ = b.takeEvents()
        b.endTurn()
        check(!b.units[1].awake, "still unnoticed at this distance")
        b.move(0, to: 10 * 20 + 6)
        check(b.units[1].awake, "walking into view wakes the group")
        let events = b.takeEvents()
        check(events.contains(.noticed([1])), "and says so")
        b.watch(0)
        b.endTurn()
        let shots = b.takeEvents().filter { if case .shot(0, 1, _, reaction: true) = $0 { true } else { false } }
        check(shots.count <= 1, "overwatch fires once at most")
        check(b.units[1].alive || shots.isEmpty, "a sure reaction shot fells its target")
    }

    /// An enemy that nobody has seen must not show up as a hole in the tiles, and must not be walked through.
    static func unseen() {
        // A closed box of tall walls hides the enemy. Only its far side, at y = 8, is open to walk in.
        let n = 17, f = arena(n, walls: (0..<n).map { (x: 7, y: $0, height: Float(200)) }.filter { $0.y != 8 })
        func start() -> Battle { Battle(field: f, squad: [(kind("A"), 2)], enemies: [(kind("B"), 8 * n + 8)], seed: 4) }
        for goal in [8 * n + 8, 9 * n + 8] {  // onto the enemy, and past it
            let b = start()
            check(!b.units[1].awake && b.reach(0).cost[goal] != nil, "the tile of an unseen enemy looks free")
            check(b.move(0, to: goal), "and can be ordered")
            check(b.units[1].awake, "the walk finds the enemy")
            let steps = b.takeEvents().compactMap { if case .walk(0, let way) = $0 { way } else { nil } }.flatMap { $0 }
            check(!steps.isEmpty && b.units[0].at == steps.last!, "the walk ends where it stopped")
            check(b.units[0].at != b.units[1].at, "two units never share a tile")
        }
        // In the dark, where sight never helps, only the bump itself can wake the group.
        let dark = arena(n, walls: (0..<n).map { (x: 7, y: $0, height: Float(200)) }, gap: 7 * n + 8, extra: lid(8 * n + 8))
        let b = Battle(field: dark, squad: [(kind("A"), 2 * n + 8)], enemies: [(kind("B"), 8 * n + 8)], seed: 5)
        check(b.targets(0).isEmpty && b.targets(1).isEmpty, "neither sees the other")
        check(b.move(0, to: 8 * n + 8), "the hidden tile can be ordered")
        check(b.units[0].at == 7 * n + 8, "the walker stops on the last free tile")
        check(b.units[1].awake && b.takeEvents().contains(.noticed([1])), "the bump wakes the group")
    }

    /// Four tall walls around one tile.
    private static func lid(_ i: Int) -> [Point] {
        let p = Point(Float(i / 17) * 96, Float(i % 17) * 96, 0), up = Point(0, 0, 200)
        let c = [p, p + Point(96, 0, 0), p + Point(96, 96, 0), p + Point(0, 96, 0)]
        return (0..<4).flatMap { k in let a = c[k], b = c[(k + 1) % 4]; return [a, b, b + up, a, b + up, a + up] }
    }

    /// Both sides play themselves for many seeds. The rules must hold at every step, and every battle must end.
    static func wholeBattles() {
        var wins = 0
        for seed in 1...200 {
            let walls = (0..<40).map { k in (x: (k * 7 + seed) % 23, y: (k * 11 + seed * 3) % 24, height: Float(k % 2 == 0 ? 64 : 200)) }
            let f = arena(24, walls: walls)
            func fight() -> ([Event], Side?) {
                let b = Battle(field: f, squad: (0..<4).map { (kind("S\($0)"), $0) }, enemies: (0..<3).map { (kind("T\($0)", health: 4), 23 * 24 + 20 + $0) }, seed: UInt64(seed))
                var log: [Event] = []
                for _ in 0..<80 where b.winner == nil {
                    for u in b.living(.squad) where b.winner == nil && b.units[u].alive {
                        if b.units[u].ammo == 0 { b.reload(u) }
                        if let t = b.targets(u).max(by: { b.odds(u, on: $0).hit < b.odds(u, on: $1).hit }) { b.shoot(u, t); continue }
                        let goal = f.places[b.units[b.living(.enemy)[0]].at].position
                        let way = b.reach(u)
                        let next = way.cost.keys.filter { way.cost[$0]! <= 12 }.min { (length(f.places[$0].position - goal), $0) < (length(f.places[$1].position - goal), $1) }
                        if let next { b.move(u, to: next) }
                        b.watch(u)
                    }
                    b.endTurn()
                    log += b.takeEvents()
                    let spots = b.units.filter(\.alive).map(\.at)
                    check(Set(spots).count == spots.count, "two units share a tile, seed \(seed)")
                    check(b.units.allSatisfy { $0.health >= 0 && $0.ammo >= 0 && $0.ammo <= $0.kind.clip && $0.actions >= 0 }, "impossible unit, seed \(seed)")
                }
                return (log, b.winner)
            }
            let one = fight()
            check(one.1 != nil, "battle \(seed) never ends")
            if one.1 == .squad { wins += 1 }
            if seed <= 20 { check(fight() == one, "battle \(seed) does not replay the same") }
        }
        print("The squad won \(wins) of 200 automatic battles.")
        check((20...198).contains(wins), "neither side should always win")
    }
}
