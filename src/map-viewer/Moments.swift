// Plays a battle up to a given moment in fixed steps, so a picture of it always comes out the same.
import Foundation

func moment(_ name: String, field: Field, script: Stage.Script, seed: UInt64) -> (Stage, Camera)? {
    let stage = Stage(field: field, script: script, seed: seed), field = stage.battle.field, step: Float = 1 / 60
    func settle(until done: () -> Bool = { false }) -> Bool {
        for _ in 0..<7200 where stage.busy { stage.advance(step); if done() { return true } }
        return false
    }
    func click(_ place: Int) {
        let p = field.places[place].position
        stage.point(from: p + Point(0, 0, 50), along: Point(0, 0, -1), below: p.z + 1)
        stage.click()
    }
    /// Let the simple player fight on until something happens.
    func fight(until done: () -> Bool) -> Bool {
        for _ in 0..<1000 where stage.battle.winner == nil {
            switch decide(stage) {
            case .press(let key): _ = stage.press(key)
            case .click(let place): click(place)
            case .toss(let place): _ = stage.press("5"); click(place)
            case .shoot(let t):
                for _ in stage.battle.units where stage.aimed != t { _ = stage.press("f") }
                _ = stage.press("1")
            }
            if done() || settle(until: done) { return true }
        }
        return false
    }
    /// Look at some soldiers from where most of them are in the open, and by choice from the sunny side and from `front`.
    func view(_ units: [Int], _ front: Float, tilt: Float = 0.3, distance: Float = 600) -> Camera {
        let feet = units.map { stage.shown[$0] }, middle = feet.reduce(Point.zero, +) / Float(feet.count) + Point(0, 0, 62)
        func look(_ k: Int) -> (Camera, Float) {
            let turn = Float(k) * .pi / 36, c = Camera(target: middle, turn: turn, tilt: tilt, distance: distance)
            let side = Point(-sin(turn), cos(turn), 0) * 14  // test both sides of each soldier
            let seen = feet.flatMap { p in [20, 60, 105].flatMap { z in [-1, 1].map { field.clear(c.eye, p + Point(0, 0, z) + side * $0) ? Float(0.5) : 0 } } }.reduce(0, +)
            return (c, seen / Float(feet.count) + 0.5 * cos(turn - Renderer.sunTurn) + 0.5 * cos(turn - front))
        }
        return (0..<72).map(look).max { $0.1 < $1.1 }!.0
    }
    func heading(_ u: Int) -> Float { stage.motion(u).heading }

    switch name {
    case "squad":
        for _ in 0..<30 { stage.advance(step) }
        return (stage, view(stage.battle.living(.squad), heading(0) + .pi))
    case "walk":
        let u = stage.chosen, from = stage.shown[u], way = stage.battle.reach(u)
        guard let far = way.cost.max(by: { ($0.value, $0.key) < ($1.value, $1.key) })?.key else { return nil }
        click(far)
        guard settle(until: { length(stage.shown[u] - from) > 500 }) else { return nil }
        return (stage, view([u], heading(u) + .pi, distance: 420))
    case "enemy":
        let enemies = stage.battle.living(.enemy)
        guard fight(until: { enemies.contains { stage.seen[$0] } }), !enemies.isEmpty else { return nil }
        for _ in 0..<30 { stage.advance(step) }
        let seen = stage.battle.living(.enemy).filter { stage.seen[$0] }
        return seen.isEmpty ? nil : (stage, view(seen, heading(seen[0]) + .pi))
    case "aim":
        let enemies = stage.battle.living(.enemy)
        guard fight(until: { !stage.busy && stage.mine && enemies.contains { stage.battle.targets(stage.chosen).contains($0) } && stage.battle.units[stage.chosen].actions > 0 }) else { return nil }
        if stage.aimed == nil { _ = stage.press("1") }
        for _ in 0..<30 { stage.advance(step) }
        return (stage, view([stage.chosen], heading(stage.chosen), distance: 900))
    case "shot":
        guard fight(until: { stage.tracer != nil && stage.battle.units[stage.shooter].side == .squad }) else { return nil }
        return (stage, view([stage.shooter], heading(stage.shooter) + .pi, tilt: 0.2, distance: 420))
    case "fallen":
        func down() -> Int? { stage.standing.indices.first { !stage.standing[$0] } }
        guard fight(until: { down() != nil }), let u = down() else { return nil }
        for _ in 0..<110 { stage.advance(step) }
        return (stage, view([u], heading(u) + .pi, distance: 420))
    case "broken":
        guard fight(until: { !stage.broken.isEmpty }) else { return nil }
        for _ in 0..<30 { stage.advance(step) }
        return (stage, view([stage.shooter], heading(stage.shooter), tilt: 0.35, distance: 900))
    default: return nil
    }
}
